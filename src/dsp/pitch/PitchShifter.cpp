#include "dsp/pitch/PitchShifter.h"

#include <cmath>

namespace shufflefx
{

double PitchShifter::rateFor (double semitones, double cents) noexcept
{
    return std::pow (2.0, (semitones + cents / 100.0) / 12.0);
}

void PitchShifter::prepare (double sampleRate, int numChannels)
{
    preparedChannels = juce::jmax (1, numChannels);

    // In samples here, in seconds everywhere else: the grain is a time and must survive a sample rate
    // change (CLAUDE.md, Determinismus).
    grainLength = juce::jmax (2, static_cast<int> (std::round (grain * sampleRate)));

    // Three grains: one of head start, one of travel, and one of margin for the interpolator's four-point
    // window at either end.
    bufferLength = grainLength * 3;

    buffers.assign (static_cast<size_t> (preparedChannels),
                    std::vector<float> (static_cast<size_t> (bufferLength), 0.0f));

    // 20 ms, the same smoothing every other module uses. The **rate** is smoothed, never the position:
    // moving the pointer itself would be a jump in the signal rather than in the pitch.
    rateSmoothing = 1.0 - std::exp (-1.0 / (0.020 * sampleRate));

    reset();
}

void PitchShifter::reset()
{
    for (auto& buffer : buffers)
        std::fill (buffer.begin(), buffer.end(), 0.0f);

    writePosition = 0;
    rate = targetRate;

    grainPhase = 0.0;
}

void PitchShifter::setShift (double semitones, double cents) noexcept
{
    // Not held away from zero any more. The clamp existed because a rate of exactly 1.0 would leave both
    // pointers standing while the window ran - a tremolo. It cannot arise: `sweepRate()` returns zero at a
    // rate of one, so the window stands still too, and the generator cannot draw zero cents anyway (the
    // quantised range has an even number of steps around its centre). Detune is therefore drawn
    // independently of the interval, which is what makes "zero semitones, twelve cents" a recipe (D-121).
    targetRate = rateFor (semitones, cents);
}

void PitchShifter::setFromParams (const ModuleParams& params) noexcept
{
    // Indices follow `pitchParams` in Recipe.h: 0 Semitones as an option index, 1 Detune, 2 Mix. The chain
    // does the blending, so Mix is read there and not here.
    const auto option = juce::jlimit (0, numSemitones - 1, static_cast<int> (std::round (params.value (0))));

    setShift (static_cast<double> (option - 7), params.value (1));
}

double PitchShifter::readAt (int channel, double position) const noexcept
{
    const auto& buffer = buffers[static_cast<size_t> (channel)];

    auto base = static_cast<int> (std::floor (position));
    const auto fraction = position - base;

    const auto at = [&buffer, base, this] (int offset)
    {
        auto i = base + offset;

        while (i >= bufferLength) i -= bufferLength;
        while (i < 0)             i += bufferLength;

        return static_cast<double> (buffer[static_cast<size_t> (i)]);
    };

    // Third order Lagrange over four points, the same as the delay. The pointer here stands between
    // samples permanently - the rate is irrational - so a linear interpolator's tone loss would run round
    // with the grain phase instead of staying put.
    const auto y0 = at (-1), y1 = at (0), y2 = at (1), y3 = at (2);
    const auto d = fraction;

    const auto c0 = -d * (d - 1.0) * (d - 2.0) / 6.0;
    const auto c1 = (d + 1.0) * (d - 1.0) * (d - 2.0) / 2.0;
    const auto c2 = -(d + 1.0) * d * (d - 2.0) / 2.0;
    const auto c3 = (d + 1.0) * d * (d - 1.0) / 6.0;

    return c0 * y0 + c1 * y1 + c2 * y2 + c3 * y3;
}

double PitchShifter::overlapFor (double currentRate) const noexcept
{
    juce::ignoreUnused (currentRate);

    // No threshold: the measurement asked at which interval the wide overlap starts to win and the answer
    // was "at none of them" (D-121). One scheme everywhere, which also means no switch to click at.
    return forcedOverlap > 0.0 ? forcedOverlap : narrowOverlap;
}

double PitchShifter::sweepRate() const noexcept
{
    // **The crossfade rate is proportional to the amount of shift, not fixed.** A tap is reset once it has
    // drifted one grain away from the writer, and it drifts at |1 - rate| per sample - so a fifth resets
    // every two grains and twenty-five cents every sixty-nine of them.
    //
    // A fixed grain period was the first version and it does not shift at all for small intervals: at 25
    // cents the tap moves 42 samples over a 60 ms grain, less than one period of 440 Hz, and the reset puts
    // it back. The result is a vibrato at the grain rate around the original pitch. Measured: 440.0 Hz out
    // for 446.4 asked.
    const auto drift = std::abs (1.0 - rate);

    return drift < 1.0e-6 ? 0.0 : drift / grainLength;
}

double PitchShifter::lagAt (double phase) const noexcept
{
    // Upward shifts catch up with the writer, downward shifts fall behind. One grain of head start, one
    // grain of travel, so the lag stays inside [0, 2 grains] whichever way it goes.
    return rate > 1.0 ? grainLength * (1.0 - phase)
                      : grainLength * (1.0 + phase);
}

double PitchShifter::getCurrentDelaySamples() const noexcept
{
    return juce::jmax (2.0, lagAt (grainPhase));
}

void PitchShifter::process (juce::AudioBuffer<float>& wet)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0 || bufferLength <= 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        rate += (targetRate - rate) * rateSmoothing;

        const auto overlap = overlapFor (rate);
        const auto handover = 1.0 - overlap;

        // One tap sounds for most of the sweep; the second exists only while the first is handing over. At
        // a wide overlap that is half the time and the pair is the classic two-tap shifter; at a narrow one
        // the hand-over is brief and there is nothing to comb in between.
        const auto incoming = grainPhase > handover;

        const auto lagA = juce::jmax (2.0, lagAt (grainPhase));
        const auto lagB = juce::jmax (2.0, lagAt (incoming ? grainPhase - handover : 0.0));

        double gainA = 1.0, gainB = 0.0;

        if (incoming)
        {
            const auto t = (grainPhase - handover) / overlap;

            if (fade == Fade::equalPower)
            {
                // Equal power: the two taps read different parts of the buffer and are uncorrelated, and a
                // linear fade between them is 3 dB down in the middle (DSP_NOTES 16.3).
                gainA = std::cos (t * juce::MathConstants<double>::halfPi);
                gainB = std::sin (t * juce::MathConstants<double>::halfPi);
            }
            else
            {
                gainA = 1.0 - t;
                gainB = t;
            }
        }

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto* data = wet.getWritePointer (channel);

            buffers[static_cast<size_t> (channel)][static_cast<size_t> (writePosition)] = data[i];

            const auto a = readAt (channel, writePosition - lagA);
            const auto b = readAt (channel, writePosition - lagB);

            data[i] = static_cast<float> (gainA * a + gainB * b);
        }

        if (++writePosition >= bufferLength)
            writePosition = 0;

        grainPhase += sweepRate();

        // Wrapped by the hand-over, not by a whole sweep: at the wrap the incoming tap becomes the
        // sounding one, and its phase is exactly the outgoing tap's minus the hand-over point.
        while (grainPhase >= 1.0)
            grainPhase -= handover;
    }
}

} // namespace shufflefx
