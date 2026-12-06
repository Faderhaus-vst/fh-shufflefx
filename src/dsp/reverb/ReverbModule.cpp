#include "dsp/reverb/ReverbModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;
constexpr double referenceRate = 44100.0;
constexpr double maximumPredelaySeconds = 0.1;

/** Schroeder-Moorer lengths at 44.1 kHz. They are mutually prime on purpose: that is what spreads the
    reflections instead of stacking them into a comb (docs/DSP_NOTES.md 5.4). */
constexpr int combLengths[] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
// Six rather than the usual four. The crest factor after 80 ms sat 0.7 percent above the calibrated
// limit with four; the extra pair of allpasses smears the first part of the tail, which is where the
// worst window was (D-71). The two added lengths are mutually prime with the rest.
constexpr int allpassLengths[] = { 556, 441, 341, 225, 191, 131 };

/** Offset for the right channel, so the two sides are not the same room. */
constexpr int stereoOffset = 23;


}

void ReverbModule::Comb::prepare (int capacity)
{
    buffer.assign (static_cast<size_t> (juce::jmax (4, capacity)), 0.0);
    length = static_cast<int> (buffer.size());
    position = 0;
    filterState = 0.0;
}

void ReverbModule::Comb::setLength (int newLength) noexcept
{
    // The buffer is allocated for the longest type; a shorter one simply wraps earlier. No allocation, so
    // this is allowed where a recipe is applied - which is the audio thread.
    length = juce::jlimit (4, static_cast<int> (buffer.size()), newLength);

    if (position >= length)
        position = 0;
}

void ReverbModule::Comb::reset() noexcept
{
    std::fill (buffer.begin(), buffer.end(), 0.0);
    position = 0;
    filterState = 0.0;
}

double ReverbModule::Comb::process (double input, double feedback, double dampingCoefficient) noexcept
{
    const auto output = buffer[static_cast<size_t> (position)];

    // One pole low pass inside the loop: each pass round loses more of the top, which is what makes a
    // tail sound like a room rather than a pipe.
    filterState = output * (1.0 - dampingCoefficient) + filterState * dampingCoefficient;
    buffer[static_cast<size_t> (position)] = input + filterState * feedback;

    if (++position >= length)
        position = 0;

    return output;
}

void ReverbModule::Allpass::prepare (int length)
{
    buffer.assign (static_cast<size_t> (juce::jmax (4, length)), 0.0);
    position = 0;
}

void ReverbModule::Allpass::reset() noexcept
{
    std::fill (buffer.begin(), buffer.end(), 0.0);
    position = 0;
}

double ReverbModule::Allpass::process (double input, double gain) noexcept
{
    const auto delayed = buffer[static_cast<size_t> (position)];
    const auto output = -input + delayed;

    buffer[static_cast<size_t> (position)] = input + delayed * gain;

    if (++position >= static_cast<int> (buffer.size()))
        position = 0;

    return output;
}

void ReverbModule::rebuildDelays()
{
    const auto scale = sampleRate / referenceRate;

    for (int channel = 0; channel < 2; ++channel)
    {
        const auto offset = channel == 1 ? stereoOffset : 0;

        for (int i = 0; i < numCombs; ++i)
        {
            // With mutually prime lengths off, every length becomes a multiple of the same base: the
            // degenerate case these numbers exist to avoid.
            // Allocated for the longest type. Which part of it is used is decided by applyProfile, and
            // that must not allocate: a type changes on a shuffle, on the audio thread.
            const auto base = coprimeDelays ? combLengths[i] + offset : 512 * (i + 1);
            combs[static_cast<size_t> (channel)][static_cast<size_t> (i)]
                .prepare (static_cast<int> (std::lround (base * scale * 1.6 * maximumCombScale)) + 4);
        }

        for (int i = 0; i < numAllpasses; ++i)
        {
            const auto base = coprimeDelays ? allpassLengths[i] + offset : 256;
            allpasses[static_cast<size_t> (channel)][static_cast<size_t> (i)]
                .prepare (static_cast<int> (std::lround (base * scale)));
        }
    }
}

void ReverbModule::buildLengthTable()
{
    const auto scale = sampleRate / referenceRate;

    const auto greatestCommonDivisor = [] (int a, int b)
    {
        while (b != 0)
        {
            const auto t = b;
            b = a % b;
            a = t;
        }

        return a;
    };

    for (int typeIndex = 0; typeIndex < 3; ++typeIndex)
    {
        const auto combScale = profileFor (static_cast<Type> (typeIndex)).combScale;

        for (int channel = 0; channel < 2; ++channel)
        {
            const auto offset = channel == 1 ? stereoOffset : 0;
            auto& lengths = combLengthTable[static_cast<size_t> (typeIndex)][static_cast<size_t> (channel)];

            for (int i = 0; i < numCombs; ++i)
            {
                const auto base = coprimeDelays ? combLengths[i] + offset : 512 * (i + 1);
                auto length = static_cast<int> (std::lround (base * scale * 1.6 * combScale)) + 4;

                // Nudged up until it shares no factor with any length already chosen for this channel.
                // Skipped when the probe has asked for common multiples on purpose - that degenerate case
                // is the thing the mutual primality exists to avoid, and the probe has to be able to reach it.
                if (coprimeDelays)
                    for (int guard = 0; guard < 64; ++guard)
                    {
                        auto clashes = false;

                        for (int j = 0; j < i && ! clashes; ++j)
                            clashes = greatestCommonDivisor (length, lengths[static_cast<size_t> (j)]) > 1;

                        if (! clashes)
                            break;

                        ++length;
                    }

                lengths[static_cast<size_t> (i)] = length;
            }
        }
    }
}

void ReverbModule::applyProfile() noexcept
{
    const auto typeIndex = static_cast<size_t> (juce::jlimit (0, 2, static_cast<int> (type)));

    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < numCombs; ++i)
            combs[static_cast<size_t> (channel)][static_cast<size_t> (i)]
                .setLength (combLengthTable[typeIndex][static_cast<size_t> (channel)][static_cast<size_t> (i)]);
}

void ReverbModule::setCoprimeDelaysEnabled (bool enabled) noexcept
{
    coprimeDelays = enabled;
    rebuildDelays();
    buildLengthTable();
    applyProfile();
}

void ReverbModule::prepare (double newSampleRate, int, int numChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    preparedChannels = juce::jlimit (1, 2, numChannels);

    rebuildDelays();
    buildLengthTable();
    applyProfile();

    predelayBuffer.assign (static_cast<size_t> (maximumPredelaySeconds * sampleRate) + 4, 0.0);

    size.reset (sampleRate, smoothingSeconds);
    decaySeconds.reset (sampleRate, smoothingSeconds);
    damping.reset (sampleRate, smoothingSeconds);

    size.setCurrentAndTargetValue (size.getTargetValue());
    decaySeconds.setCurrentAndTargetValue (decaySeconds.getTargetValue());
    damping.setCurrentAndTargetValue (damping.getTargetValue());

    reset();
}

void ReverbModule::reset()
{
    cellValid = false;

    for (auto& channel : combs)
        for (auto& comb : channel)
            comb.reset();

    for (auto& channel : allpasses)
        for (auto& allpass : channel)
            allpass.reset();

    std::fill (predelayBuffer.begin(), predelayBuffer.end(), 0.0);
    predelayPosition = 0;
}

void ReverbModule::setParams (const ModuleParams& params)
{
    // Index 0 is the type, and until D-99 nobody read it: `paramRange` derived the decay and predelay
    // ranges from it and the module never saw it, so Room, Plate and Hall were the same reverb.
    const auto newType = static_cast<Type> (juce::jlimit (0, 2, static_cast<int> (params.value (0))));

    if (newType != type)
    {
        type = newType;
        profile = profileFor (type);
        applyProfile();
    }

    size.setTargetValue (juce::jlimit (0.2, 1.0, params.value (1)));
    decaySeconds.setTargetValue (juce::jlimit (0.2, 8.0, params.value (2)));
    damping.setTargetValue (juce::jlimit (0.0, 1.0, params.value (3)));

    predelaySamples = juce::jlimit (1, static_cast<int> (maximumPredelaySeconds * sampleRate) - 1,
                                    static_cast<int> (std::lround (params.value (4) * 0.001 * sampleRate)));
}

void ReverbModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto predelayLength = static_cast<int> (predelayBuffer.size());

    // Recomputed on a grid tied to the song position rather than once per block. Once per block meant that
    // while the smoothed values were moving - the first 20 ms after every shuffle - the result depended on
    // the host's block size, which the render determinism test caught (docs/DSP_NOTES.md 5.5). The pow()
    // below is why this is a grid and not per sample.
    for (int segmentStart = 0; segmentStart < numSamples;)
    {
        const auto cell = gridCellAt (clock.sampleIndexAt (segmentStart), coefficientInterval,
                                      numSamples - segmentStart);
        const auto steps = cell.length;

        if (cell.isCellStart || ! cellValid)
        {
            sizeScale = 0.5 + 1.0 * size.getCurrentValue();

            // The comb feedback that gives the wanted decay. RT60 for a comb of length D and feedback f is
            // -3D / (fs * log10 f), so f follows from the length and the time.
            const auto rt60 = juce::jmax (0.1, decaySeconds.getCurrentValue());
            // The mean of the base comb lengths, times everything that is applied to them: the 1.6 that
            // rebuildDelays uses and the type's scale. The 1.6 was missing here, and that is a real defect
            // rather than a detail - the formula described lines 1.6 times shorter than the ones that
            // actually run, so the feedback came out too high and every reverb decayed about 1.6 times
            // longer than its setting. The tolerance of plus sixty percent hid it until the type profiles
            // moved it the rest of the way (D-99).
            //
            // `sizeScale` stays in even though the lengths do not depend on it: Size works today as a
            // multiplier on the decay time, not as a change of geometry. That is a separate finding.
            const auto averageLength = 1378.0 * 1.6 * sizeScale * profile.combScale
                                     * sampleRate / referenceRate;
            combFeedback = juce::jlimit (0.05, 0.985,
                                         std::pow (10.0, -3.0 * averageLength / (sampleRate * rt60)));

            dampingAmount = juce::jlimit (0.0, 0.95,
                                          damping.getCurrentValue() * 0.7 * profile.dampingScale);

            size.skip (coefficientInterval);
            decaySeconds.skip (coefficientInterval);
            damping.skip (coefficientInterval);
            cellValid = true;
        }

        for (int i = segmentStart; i < segmentStart + steps; ++i)
        {
            double input = 0.0;

            for (int channel = 0; channel < numChannels; ++channel)
                input += static_cast<double> (wet.getReadPointer (channel)[i]);

            input /= numChannels;

            predelayBuffer[static_cast<size_t> (predelayPosition)] = input;

            auto readIndex = predelayPosition - predelaySamples;

            if (readIndex < 0)
                readIndex += predelayLength;

            // Each comb settles at a gain of 1/(1-f), and eight of them sum, so the bank settles at 8/(1-f).
            // Scaling the input by (1-f)/8 puts the steady state at unity. Dividing only by (1-f) and not by
            // the comb count left a gain of 7.2, which is how a sustained full scale input reached a level of
            // 12 (D-72). The limiter in Glue would have caught it, but a module has no business handing that
            // on, and the same mistake would have hit the plate attempts.
            const auto inputScale = (1.0 - combFeedback) / numCombs;
            const auto delayed = predelayBuffer[static_cast<size_t> (readIndex)] * inputScale;

            if (++predelayPosition >= predelayLength)
                predelayPosition = 0;

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto& channelCombs = combs[static_cast<size_t> (channel)];
                auto& channelAllpasses = allpasses[static_cast<size_t> (channel)];

                // Eight combs in parallel build the density, six allpasses in series smear what is left.
                double value = 0.0;

                for (auto& comb : channelCombs)
                    value += comb.process (delayed, combFeedback, dampingAmount);

                for (auto& allpass : channelAllpasses)
                    value = allpass.process (value, profile.allpassGain);

                wet.getWritePointer (channel)[i] = static_cast<float> (value);
            }
        }

        segmentStart += steps;
    }
}

} // namespace shufflefx
