#include "dsp/delay/DelayModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** DC blocker pole. 0.9995 puts the corner near 4 Hz at 48 kHz, well below anything musical. */
constexpr double dcBlockerPole = 0.9995;

/** Everything that comes back round is limited. The rolled feedback range is stable on its own, but a
    resonant filter and a ping-pong cross can overshoot for a moment. */
constexpr double feedbackCeiling = 1.5;

double onePoleCoefficient (double cutoffHz, double sampleRate) noexcept
{
    const auto safeCutoff = juce::jlimit (1.0, sampleRate * 0.45, cutoffHz);
    return std::exp (-juce::MathConstants<double>::twoPi * safeCutoff / sampleRate);
}
}

void DelayModule::prepare (double newSampleRate, int, int numChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    preparedChannels = juce::jlimit (1, 2, numChannels);

    // Sized for the longest note value at a low tempo; the time is clamped to it (D-68).
    bufferLength = static_cast<int> (std::ceil (bufferSeconds * sampleRate)) + 4;

    for (auto& buffer : buffers)
        buffer.assign (static_cast<size_t> (bufferLength), 0.0f);

    feedback.reset (sampleRate, smoothingSeconds);
    loCutHz.reset (sampleRate, smoothingSeconds);
    hiCutHz.reset (sampleRate, smoothingSeconds);

    feedback.setCurrentAndTargetValue (feedback.getTargetValue());
    loCutHz.setCurrentAndTargetValue (loCutHz.getTargetValue());
    hiCutHz.setCurrentAndTargetValue (hiCutHz.getTargetValue());

    delayTimeInitialised = false;
    reset();
}

void DelayModule::reset()
{
    cellValid = false;

    for (auto& buffer : buffers)
        std::fill (buffer.begin(), buffer.end(), 0.0f);

    for (auto& f : filters)
        f.reset();

    writePosition = 0;
}

void DelayModule::setParams (const ModuleParams& params)
{
    // Indices follow the delay's parameter table in Recipe.h: 1 feedback, 2 lo cut, 3 hi cut, 4 ping pong.
    feedback.setTargetValue (juce::jlimit (0.0, 0.95, params.value (1)));
    loCutHz.setTargetValue (params.value (2));
    hiCutHz.setTargetValue (params.value (3));
    pingPong = params.value (4) >= 0.5;
}

void DelayModule::setNoteLengthInQuarters (double quarters) noexcept
{
    noteLengthInQuarters = quarters > 0.0 ? quarters : 0.5;
}

void DelayModule::updateDelayTime (double bpm, int numSamples) noexcept
{
    const auto safeBpm = juce::jlimit (1.0, 999.0, bpm);
    const auto wanted = noteLengthInQuarters * 60.0 / safeBpm * sampleRate;

    // Clamped to the buffer, so a very low tempo shortens the longest setting rather than reading rubbish.
    targetDelaySamples = juce::jlimit (4.0, static_cast<double> (bufferLength - 4), wanted);

    if (! delayTimeInitialised)
    {
        currentDelaySamples = targetDelaySamples;
        delayTimeInitialised = true;
        return;
    }

    if (juce::approximatelyEqual (currentDelaySamples, targetDelaySamples))
        return;

    const auto blockSeconds = numSamples / sampleRate;
    const auto difference = targetDelaySamples - currentDelaySamples;

    // How long the ramp would take at the permitted rate. Beyond the limit it stops being a tape pull and
    // becomes a wait, so the time is switched instead (D-66).
    const auto relative = std::abs (difference) / juce::jmax (1.0, currentDelaySamples);
    const auto rampSeconds = relative / maximumTimeChangePerSecond;

    if (rampSeconds > maximumRampSeconds)
    {
        currentDelaySamples = targetDelaySamples;
        return;
    }

    const auto allowed = currentDelaySamples * maximumTimeChangePerSecond * blockSeconds;
    currentDelaySamples += juce::jlimit (-allowed, allowed, difference);
}

double DelayModule::readSample (int channel, double delayInSamples) const noexcept
{
    const auto& buffer = buffers[static_cast<size_t> (channel)];

    auto readPosition = static_cast<double> (writePosition) - delayInSamples;

    while (readPosition < 0.0)
        readPosition += bufferLength;

    const auto index = static_cast<int> (readPosition);
    const auto fraction = readPosition - index;

    const auto at = [&] (int offset)
    {
        auto i = index + offset;

        while (i >= bufferLength)
            i -= bufferLength;

        while (i < 0)
            i += bufferLength;

        return static_cast<double> (buffer[static_cast<size_t> (i)]);
    };

    if (interpolation == Interpolation::linear)
    {
        // A linear interpolator is a low pass whose response depends on the fraction, so a moving delay
        // time modulates the tone. Kept only for the mutation probe.
        return at (0) + (at (1) - at (0)) * fraction;
    }

    // Third order Lagrange over four points, centred so the error stays symmetric.
    const auto y0 = at (-1), y1 = at (0), y2 = at (1), y3 = at (2);
    const auto d = fraction;

    const auto c0 = -d * (d - 1.0) * (d - 2.0) / 6.0;
    const auto c1 = (d + 1.0) * (d - 1.0) * (d - 2.0) / 2.0;
    const auto c2 = -(d + 1.0) * d * (d - 2.0) / 2.0;
    const auto c3 = (d + 1.0) * d * (d - 1.0) / 6.0;

    return c0 * y0 + c1 * y1 + c2 * y2 + c3 * y3;
}

void DelayModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0 || bufferLength <= 0)
        return;

    // Coefficients are recomputed on a grid tied to the song position, not once per block. Once per block
    // made the time slew and the two filter coefficients depend on the host's block size, and a render at
    // 100 samples per block then differed from one at 333 (docs/DSP_NOTES.md 3.5). The exp() in the
    // coefficients is why this is a grid rather than per sample.
    for (int segmentStart = 0; segmentStart < numSamples;)
    {
        const auto cell = gridCellAt (clock.sampleIndexAt (segmentStart), coefficientInterval,
                                      numSamples - segmentStart);
        const auto steps = cell.length;

        if (cell.isCellStart || ! cellValid)
        {
            updateDelayTime (clock.bpm, coefficientInterval);

            cellFeedback = feedback.getNextValue();
            cellHighPass = onePoleCoefficient (loCutHz.getNextValue(), sampleRate);
            cellLowPass = onePoleCoefficient (hiCutHz.getNextValue(), sampleRate);

            feedback.skip (coefficientInterval - 1);
            loCutHz.skip (coefficientInterval - 1);
            hiCutHz.skip (coefficientInterval - 1);
            cellValid = true;
        }

        const auto fb = cellFeedback;
        const auto highPassCoefficient = cellHighPass;
        const auto lowPassCoefficient = cellLowPass;

        for (int i = segmentStart; i < segmentStart + steps; ++i)
        {
            double delayed[2] = {};

            for (int channel = 0; channel < numChannels; ++channel)
                delayed[channel] = readSample (channel, currentDelaySamples);

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto& f = filters[static_cast<size_t> (channel)];

                // Ping pong crosses the feedback, so a repeat alternates sides.
                const auto source = (pingPong && numChannels > 1) ? delayed[1 - channel] : delayed[channel];

                auto value = source;

                if (dcBlockerEnabled)
                {
                    const auto blocked = value - f.dcX1 + dcBlockerPole * f.dcY1;
                    f.dcX1 = value;
                    f.dcY1 = blocked;
                    value = blocked;
                }

                if (loCutEnabled)
                {
                    // Lo cut: one pole high pass, built as input minus its own low pass.
                    f.highPassState = value + highPassCoefficient * (f.highPassState - value);
                    value -= f.highPassState;
                }

                // Hi cut: one pole low pass.
                f.lowPassState = value + lowPassCoefficient * (f.lowPassState - value);
                value = f.lowPassState;

                const auto fedBack = juce::jlimit (-feedbackCeiling, feedbackCeiling, value * fb);

                auto* data = wet.getWritePointer (channel);
                const auto input = static_cast<double> (data[i]);

                buffers[static_cast<size_t> (channel)][static_cast<size_t> (writePosition)] =
                    static_cast<float> (input + fedBack);

                data[i] = static_cast<float> (delayed[channel]);
            }

            if (++writePosition >= bufferLength)
                writePosition = 0;
        }

        segmentStart += steps;
    }
}

} // namespace shufflefx
