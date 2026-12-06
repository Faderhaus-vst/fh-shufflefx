#include "dsp/modulation/ModulationModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** Longest delay any variant asks for, plus room for the interpolator to look around. */
constexpr double maxDelaySeconds = 0.030;

/** One pole at about 20 Hz, to stop a DC offset climbing the flanger's feedback path (D-67). */
constexpr double dcBlockerPole = 0.9975;
}

void ModulationModule::prepare (double newSampleRate, int, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    lineLength = static_cast<int> (std::ceil (maxDelaySeconds * sampleRate)) + 8;

    for (auto& channel : state)
        channel.line.assign (static_cast<size_t> (lineLength), 0.0f);

    freeRateHz.reset (sampleRate, smoothingSeconds);
    depth.reset (sampleRate, smoothingSeconds);
    feedback.reset (sampleRate, smoothingSeconds);
    spread.reset (sampleRate, smoothingSeconds);

    freeRateHz.setCurrentAndTargetValue (freeRateHz.getTargetValue());
    depth.setCurrentAndTargetValue (depth.getTargetValue());
    feedback.setCurrentAndTargetValue (feedback.getTargetValue());
    spread.setCurrentAndTargetValue (spread.getTargetValue());

    reset();
}

void ModulationModule::reset()
{
    for (auto& channel : state)
    {
        std::fill (channel.line.begin(), channel.line.end(), 0.0f);
        channel.writePosition = 0;
        channel.allpasses = {};
        channel.feedbackState = 0.0;
        channel.dcX1 = channel.dcY1 = 0.0;
    }
}

void ModulationModule::setParams (const ModuleParams& params)
{
    // Indices follow the modulation table in Recipe.h: 0 Type, 1 Sync, 3 Rate free, 4 Depth, 5 Feedback,
    // 6 Spread, 8 Voices, 9 Stages.
    type = static_cast<Type> (juce::jlimit (0, 2, static_cast<int> (params.value (0))));
    synced = params.value (1) < 0.5;

    freeRateHz.setTargetValue (juce::jlimit (0.01, 20.0, params.value (3)));
    depth.setTargetValue (juce::jlimit (0.0, 1.0, params.value (4)));
    shaper.depth = juce::jlimit (0.0, 1.0,
                                 params.value (shaperParamIndex (ModuleId::modulation, ShaperParam::depth)));
    feedback.setTargetValue (juce::jlimit (0.0, 0.95, params.value (5)));
    spread.setTargetValue (juce::jlimit (0.0, 1.0, params.value (6)));

    voices = params.value (8) < 0.5 ? 2 : 3;
    stages = 4 + 2 * juce::jlimit (0, 2, static_cast<int> (params.value (9)));
}

void ModulationModule::setSyncedCycleInQuarters (double quarters) noexcept
{
    syncedCycleInQuarters = quarters > 0.0 ? quarters : 4.0;
}

double ModulationModule::lfoAt (int channel, std::int64_t sampleIndex, double ppq) const noexcept
{
    // Synced from the song position, free from the absolute sample index. Both are functions of where we
    // are, not of how often this has been called, which is what makes a render reproducible.
    const auto phase = synced ? ppq / juce::jmax (1.0e-9, syncedCycleInQuarters)
                              : static_cast<double> (sampleIndex) / sampleRate * freeRateHz.getCurrentValue();

    // Spread pushes the right channel up to half a cycle away from the left.
    const auto offset = channel == 1 ? 0.5 * spread.getCurrentValue() : 0.0;

    return 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * (phase + offset));
}

double ModulationModule::readDelayed (int channel, double delayInSamples) const noexcept
{
    const auto& s = state[static_cast<size_t> (channel)];
    auto position = static_cast<double> (s.writePosition) - delayInSamples;

    while (position < 0.0)
        position += lineLength;

    const auto index = static_cast<int> (position);
    const auto fraction = position - index;

    const auto at = [&] (int offset)
    {
        auto i = index + offset;

        while (i >= lineLength) i -= lineLength;
        while (i < 0) i += lineLength;

        return static_cast<double> (s.line[static_cast<size_t> (i)]);
    };

    if (interpolation == Interpolation::linear)
        return at (0) + fraction * (at (1) - at (0));       // MUTATION path

    // Cubic over four points. The movement is slow, so third order is plenty; linear is not, and the
    // difference shows as sidebands rather than as anything one would call a wrong value.
    const auto y0 = at (-1), y1 = at (0), y2 = at (1), y3 = at (2);
    const auto a = y3 - y2 - y0 + y1;
    const auto b = y0 - y1 - a;
    const auto c = y2 - y0;

    return ((a * fraction + b) * fraction + c) * fraction + y1;
}

void ModulationModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), static_cast<int> (state.size()));

    if (numSamples <= 0 || numChannels <= 0 || lineLength <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        // **The curve only applies while the module is synced** (D-127). A free rate runs in hertz and the
        // shaper in note values: there is no relation between them, so the result would be two unrelated
        // periods beating against each other - an accident rather than a rhythm. At `Sync = free` the
        // fields are in the panel and do nothing, which is the state DSP_NOTES 13.1 now lists.
        const auto depthValue = depth.getNextValue() * (synced ? shaper.multiplierAt (clock, i) : 1.0);
        const auto feedbackValue = feedback.getNextValue();
        spread.skip (1);
        freeRateHz.skip (1);

        const auto ppq = clock.swungPpqAt (i);
        const auto sampleIndex = clock.sampleIndexAt (i);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& s = state[static_cast<size_t> (channel)];
            auto* data = wet.getWritePointer (channel);
            const auto input = static_cast<double> (data[i]);
            const auto lfo = lfoAt (channel, sampleIndex, ppq);

            double output = input;

            if (type == Type::phaser)
            {
                // Allpasses in series, corner swept between 200 Hz and 2 kHz. No delay line at all: the
                // notches appear when this meets the dry signal in the chain's mix.
                const auto cornerHz = 200.0 * std::pow (10.0, lfo * depthValue);
                const auto tanHalf = std::tan (juce::MathConstants<double>::pi * cornerHz / sampleRate);
                const auto coefficient = (1.0 - tanHalf) / (1.0 + tanHalf);

                auto value = input + feedbackValue * s.feedbackState;

                for (int stage = 0; stage < stages; ++stage)
                    value = s.allpasses[static_cast<size_t> (stage)].process (value, coefficient);

                s.feedbackState = juce::jlimit (-4.0, 4.0, value);
                output = value;
            }
            else if (type == Type::flanger)
            {
                // 0.5 to 8 ms, with feedback. The DC blocker sits inside the loop, or an offset climbs it.
                const auto delayMs = 0.5 + 7.5 * lfo * depthValue;
                const auto delayed = readDelayed (channel, delayMs * 0.001 * sampleRate);

                auto fed = delayed;
                const auto blocked = fed - s.dcX1 + dcBlockerPole * s.dcY1;
                s.dcX1 = fed;
                s.dcY1 = blocked;
                fed = juce::jlimit (-4.0, 4.0, blocked * feedbackValue);

                s.line[static_cast<size_t> (s.writePosition)] = static_cast<float> (input + fed);
                output = delayed;
            }
            else
            {
                // Chorus: two or three taps between 5 and 25 ms, each on its own part of the cycle, no
                // feedback (F-1). Divided by the *square root* of the count, not the count (D-87): the
                // taps are in phase at the bottom and not at the top, so they are partly uncorrelated, and
                // 1/n takes about 3 dB off a sum that only loses 1/sqrt(n) of its power.
                s.line[static_cast<size_t> (s.writePosition)] = static_cast<float> (input);

                double sum = 0.0;

                for (int voice = 0; voice < voices; ++voice)
                {
                    const auto voicePhase = lfo + static_cast<double> (voice) / voices;
                    const auto shaped = 0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * voicePhase);
                    const auto delayMs = 5.0 + 20.0 * shaped * depthValue;

                    sum += readDelayed (channel, delayMs * 0.001 * sampleRate);
                }

                output = sum / std::sqrt (static_cast<double> (voices));
            }

            if (type != Type::phaser)
                if (++s.writePosition >= lineLength)
                    s.writePosition = 0;

            data[i] = static_cast<float> (output);
        }
    }
}

} // namespace shufflefx
