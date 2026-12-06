#include "dsp/character/CharacterModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;
constexpr double tiltCentreHz = 1000.0;

/** Sample and hold factor for the mild downsample variant. Mild by design: this is Character, not the
    Bitcrush in Distortion. */
constexpr int downsampleFactor = 4;

/** Wow is the slow drift of a tape transport, flutter the fast one. Both are derived from the absolute
    sample index, never from a running phase, so a render repeats (CLAUDE.md, Determinismus). */
constexpr double wowHz = 0.6;
constexpr double flutterHz = 7.0;

/** Largest excursion of the read point at Age 1, well inside the nominal delay so the read never crosses
    the write. */
constexpr double maxWowSeconds = 0.0012;

double softClipCurve (double x) noexcept
{
    const auto clamped = juce::jlimit (-1.0, 1.0, x);
    return clamped - clamped * clamped * clamped / 3.0;
}
}

double CharacterModule::shape (Type type, double x, double driveGain) noexcept
{
    const auto g = juce::jmax (1.0, driveGain);

    switch (type)
    {
        case Type::tube:
        {
            // Asymmetric, so the even harmonics appear - the second above all, which is what separates a
            // valve from tape. The offset term takes the DC that the asymmetry produces; filtering it out
            // afterwards would take the asymmetry with it.
            constexpr double bias = 0.3;
            const auto offset = std::tanh (bias);
            const auto raw = [&] (double v) { return std::tanh (g * v + bias) - offset; };

            // Normalised by whichever end travels further, not by the positive one: an asymmetric curve
            // reaches further on one side, and normalising on the short side pushes the other past full
            // scale. One end lands exactly on 1, the other falls short - which is the asymmetry, visible.
            const auto span = juce::jmax (std::abs (raw (1.0)), std::abs (raw (-1.0)));

            return raw (x) / juce::jmax (1.0e-9, span);
        }

        case Type::softClip:
            return softClipCurve (g * x) / juce::jmax (1.0e-9, softClipCurve (g));

        case Type::downsample:
            // The curve itself is linear; the character comes from holding, which needs state and happens
            // in process(). Here it is the identity so the endpoint tests treat all four alike.
            return juce::jlimit (-1.0, 1.0, x);

        case Type::tape:
        default:
            return std::tanh (g * x) / juce::jmax (1.0e-9, std::tanh (g));
    }
}

void CharacterModule::Tilt::set (Kind kind, double gainDb, double rate) noexcept
{
    bypass = std::abs (gainDb) < 1.0e-12;

    if (bypass)
    {
        b0 = 1.0; b1 = b2 = a1 = a2 = 0.0;
        return;
    }

    // Audio EQ cookbook shelves. Both kinds are needed: calling the low shelf twice with opposite gains
    // cancels exactly, which is what the first version did - the tilt measured flat at every setting.
    const auto a = std::pow (10.0, gainDb / 40.0);
    const auto w0 = juce::MathConstants<double>::twoPi * tiltCentreHz / rate;
    const auto cosW0 = std::cos (w0);
    const auto alpha = std::sin (w0) / (2.0 * 0.7071067811865476);
    const auto sqrtA = std::sqrt (a);

    if (kind == Kind::low)
    {
        const auto a0 = (a + 1.0) + (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha;

        b0 = a * ((a + 1.0) - (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha) / a0;
        b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cosW0) / a0;
        b2 = a * ((a + 1.0) - (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
        a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cosW0) / a0;
        a2 = ((a + 1.0) + (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
    }
    else
    {
        const auto a0 = (a + 1.0) - (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha;

        b0 = a * ((a + 1.0) + (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha) / a0;
        b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosW0) / a0;
        b2 = a * ((a + 1.0) + (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
        a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosW0) / a0;
        a2 = ((a + 1.0) - (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
    }
}

double CharacterModule::Tilt::process (double x) noexcept
{
    if (bypass)
        return x;

    const auto y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
}

void CharacterModule::AntiAlias::prepare (double rate) noexcept
{
    // Butterworth, two sections, corner at 3.5 kHz. The Q values are the standard fourth order pair.
    //
    // 3.5 kHz rather than something nearer the effective Nyquist of 6 kHz, and the number comes from the
    // criterion rather than from taste: the hold is a zero order hold, and its sinc weighting lifts a
    // 3 kHz alias about 9 dB above what is left of the 9 kHz tone that produced it. A 5 kHz corner leaves
    // the worst case at a tenth of full scale. Swept across 7, 9 and 11 kHz, 3.5 kHz is the first corner
    // that keeps every alias under five percent (D-84).
    constexpr double cornerHz = 3500.0;
    const double qs[] = { 0.5411961001461969, 1.3065629648763766 };

    for (size_t i = 0; i < sections.size(); ++i)
    {
        const auto w0 = juce::MathConstants<double>::twoPi * cornerHz / rate;
        const auto cosW0 = std::cos (w0);
        const auto alpha = std::sin (w0) / (2.0 * qs[i]);
        const auto a0 = 1.0 + alpha;

        auto& s = sections[i];
        s.b0 = (1.0 - cosW0) / 2.0 / a0;
        s.b1 = (1.0 - cosW0) / a0;
        s.b2 = s.b0;
        s.a1 = -2.0 * cosW0 / a0;
        s.a2 = (1.0 - alpha) / a0;
    }

    reset();
}

double CharacterModule::AntiAlias::process (double x) noexcept
{
    for (auto& s : sections)
    {
        const auto y = s.b0 * x + s.b1 * s.x1 + s.b2 * s.x2 - s.a1 * s.y1 - s.a2 * s.y2;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
        x = y;
    }

    return x;
}

void CharacterModule::prepare (double newSampleRate, int, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    nominalDelaySamples = static_cast<int> (std::lround (nominalDelaySeconds * sampleRate));
    tapeLineLength = nominalDelaySamples + static_cast<int> (std::ceil (maxWowSeconds * sampleRate)) + 8;

    for (auto& channel : state)
        channel.tapeLine.assign (static_cast<size_t> (tapeLineLength), 0.0f);

    driveDb.reset (sampleRate, smoothingSeconds);
    toneDb.reset (sampleRate, smoothingSeconds);
    age.reset (sampleRate, smoothingSeconds);

    driveDb.setCurrentAndTargetValue (driveDb.getTargetValue());
    toneDb.setCurrentAndTargetValue (toneDb.getTargetValue());
    age.setCurrentAndTargetValue (age.getTargetValue());

    for (auto& channel : state)
        channel.antiAlias.prepare (sampleRate);

    appliedToneDb = 1.0e9;
    appliedAge = -1.0;
    updateCoefficients (toneDb.getCurrentValue(), age.getCurrentValue());

    reset();
}

void CharacterModule::reset()
{
    for (auto& channel : state)
    {
        channel.lowShelf.reset();
        channel.highShelf.reset();
        channel.ageState = 0.0;
        channel.holdValue = 0.0;
        channel.antiAlias.reset();
        channel.holdCounter = 0;
        std::fill (channel.tapeLine.begin(), channel.tapeLine.end(), 0.0f);
        channel.writePosition = 0;
    }
}

void CharacterModule::setParams (const ModuleParams& params)
{
    // Indices follow the character table in Recipe.h: 0 Type, 1 Drive, 2 Tone, 3 Age.
    type = static_cast<Type> (juce::jlimit (0, 3, static_cast<int> (params.value (0))));
    driveDb.setTargetValue (juce::jlimit (0.0, 24.0, params.value (1)));
    toneDb.setTargetValue (juce::jlimit (-12.0, 12.0, params.value (2)));
    age.setTargetValue (juce::jlimit (0.0, 1.0, params.value (3)));
}

void CharacterModule::updateCoefficients (double tone, double ageValue) noexcept
{
    if (! juce::approximatelyEqual (tone, appliedToneDb))
    {
        for (auto& channel : state)
        {
            channel.lowShelf.set (Tilt::Kind::low, -tone, sampleRate);   // down at the bottom when tone is up
            channel.highShelf.set (Tilt::Kind::high, tone, sampleRate);
        }

        appliedToneDb = tone;
    }

    juce::ignoreUnused (ageValue);
}

double CharacterModule::readTape (int channel, double delayInSamples) const noexcept
{
    const auto& s = state[static_cast<size_t> (channel)];
    auto position = static_cast<double> (s.writePosition) - delayInSamples;

    while (position < 0.0)
        position += tapeLineLength;

    const auto index = static_cast<int> (position);
    const auto fraction = position - index;

    const auto at = [&] (int offset)
    {
        auto i = index + offset;

        while (i >= tapeLineLength) i -= tapeLineLength;
        while (i < 0) i += tapeLineLength;

        return static_cast<double> (s.tapeLine[static_cast<size_t> (i)]);
    };

    // Cubic: the read point moves slowly, but it moves, and linear interpolation on a moving read point is
    // audible as a dullness that comes and goes with the wow.
    const auto y0 = at (-1), y1 = at (0), y2 = at (1), y3 = at (2);
    const auto a = y3 - y2 - y0 + y1;
    const auto b = y0 - y1 - a;
    const auto c = y2 - y0;

    return ((a * fraction + b) * fraction + c) * fraction + y1;
}

void CharacterModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), static_cast<int> (state.size()));

    if (numSamples <= 0 || numChannels <= 0)
        return;

    updateCoefficients (toneDb.getTargetValue(), age.getTargetValue());

    for (int i = 0; i < numSamples; ++i)
    {
        const auto driveGain = juce::Decibels::decibelsToGain (driveDb.getNextValue());
        const auto ageValue = age.getNextValue();
        toneDb.skip (1);

        // High frequency loss: the corner falls from 20 kHz to about 4 kHz across the age range. One pole
        // is enough - tape does not roll off steeply, it just stops being bright.
        const auto cornerHz = 20000.0 * std::pow (4000.0 / 20000.0, juce::jlimit (0.0, 1.0, ageValue));
        const auto ageCoefficient = std::exp (-juce::MathConstants<double>::twoPi * cornerHz / sampleRate);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& s = state[static_cast<size_t> (channel)];
            auto* data = wet.getWritePointer (channel);
            auto value = static_cast<double> (data[i]);

            if (type == Type::downsample)
            {
                // D-46: filter before decimating, then hold. A one pole is not enough - holding every
                // fourth sample puts the effective Nyquist at 6 kHz, and 6 dB per octave leaves a 9 kHz
                // tone almost untouched to fold back down to 3 kHz. Four poles at 5 kHz do the job.
                value = s.antiAlias.process (value);

                if (s.holdCounter == 0)
                    s.holdValue = value;

                value = s.holdValue;

                if (++s.holdCounter >= downsampleFactor)
                    s.holdCounter = 0;
            }
            else
            {
                if (renormalise)
                {
                    value = shape (type, value, driveGain);
                }
                else
                {
                    // MUTATION path: the same curve without the renormalisation, so the probe compares
                    // like with like. Always using tanh here would have measured a different curve.
                    switch (type)
                    {
                        case Type::tube:     value = std::tanh (driveGain * value + 0.3) - std::tanh (0.3); break;
                        case Type::softClip: value = softClipCurve (driveGain * value); break;
                        case Type::tape:
                        case Type::downsample:
                        default:             value = std::tanh (driveGain * value); break;
                    }
                }
            }

            if (ageValue > 0.0)
            {
                s.ageState = value + ageCoefficient * (s.ageState - value);
                value = s.ageState;
            }

            value = s.lowShelf.process (value);
            value = s.highShelf.process (value);

            // The tape line runs for every type and every Age, so the reported latency does not move with
            // the seed (D-85). At Age zero the read point sits exactly on the nominal delay and the line
            // is a plain delay, which the chain compensates.
            s.tapeLine[static_cast<size_t> (s.writePosition)] = static_cast<float> (value);

            const auto seconds = static_cast<double> (clock.sampleIndexAt (i)) / sampleRate;
            const auto wow = std::sin (juce::MathConstants<double>::twoPi * wowHz * seconds);
            const auto flutter = std::sin (juce::MathConstants<double>::twoPi * flutterHz * seconds);
            const auto excursion = (type == Type::tape ? ageValue : 0.0)
                                 * maxWowSeconds * sampleRate * (0.75 * wow + 0.25 * flutter);

            value = readTape (channel, static_cast<double> (nominalDelaySamples) + excursion);

            if (++s.writePosition >= tapeLineLength)
                s.writePosition = 0;

            data[i] = static_cast<float> (value);
        }
    }
}

} // namespace shufflefx
