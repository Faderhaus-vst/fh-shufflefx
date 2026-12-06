#include "dsp/glue/GlueModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;
constexpr double limiterReleaseSeconds = 0.05;

double onePoleCoefficient (double seconds, double sampleRate) noexcept
{
    if (seconds <= 0.0)
        return 0.0;

    return std::exp (-1.0 / (seconds * sampleRate));
}
}

void GlueModule::Biquad::setHighShelf (double frequency, double q, double gainDb, double rate) noexcept
{
    const auto a = std::pow (10.0, gainDb / 40.0);
    const auto w0 = juce::MathConstants<double>::twoPi * frequency / rate;
    const auto cosW0 = std::cos (w0);
    const auto alpha = std::sin (w0) / (2.0 * q);
    const auto sqrtA = std::sqrt (a);

    const auto a0 = (a + 1.0) - (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha;

    b0 = a * ((a + 1.0) + (a - 1.0) * cosW0 + 2.0 * sqrtA * alpha) / a0;
    b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosW0) / a0;
    b2 = a * ((a + 1.0) + (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
    a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosW0) / a0;
    a2 = ((a + 1.0) - (a - 1.0) * cosW0 - 2.0 * sqrtA * alpha) / a0;
}

void GlueModule::Biquad::setHighPass (double frequency, double q, double rate) noexcept
{
    const auto w0 = juce::MathConstants<double>::twoPi * frequency / rate;
    const auto cosW0 = std::cos (w0);
    const auto alpha = std::sin (w0) / (2.0 * q);

    const auto a0 = 1.0 + alpha;

    b0 = (1.0 + cosW0) / 2.0 / a0;
    b1 = -(1.0 + cosW0) / a0;
    b2 = (1.0 + cosW0) / 2.0 / a0;
    a1 = -2.0 * cosW0 / a0;
    a2 = (1.0 - alpha) / a0;
}

void GlueModule::KWeighting::prepare (double rate) noexcept
{
    // ITU-R BS.1770 analogue prototypes, designed at the actual sample rate rather than using the
    // published 48 kHz coefficients, so 44.1 and 96 kHz are right too.
    shelf.setHighShelf (1681.97, 0.7071752, 3.99984, rate);
    highPass.setHighPass (38.13547, 0.5003271, rate);
    reset();
}

void GlueModule::prepare (double newSampleRate, int maxBlockSize, int numChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    preparedChannels = juce::jlimit (1, 2, numChannels);
    preparedBlockSize = juce::jmax (1, maxBlockSize);

    dryMeanSquareAt.assign (static_cast<size_t> (preparedBlockSize), 0.0);

    lookaheadSamples = juce::jmax (1, static_cast<int> (std::round (lookaheadMs * 0.001 * sampleRate)));

    for (auto& line : lookahead)
        line.assign (static_cast<size_t> (lookaheadSamples) + 1, 0.0f);

    gainHistory.assign (static_cast<size_t> (lookaheadSamples) + 1, 1.0);
    dequeIndices.assign (static_cast<size_t> (lookaheadSamples) + 2, 0);
    dequeValues.assign (static_cast<size_t> (lookaheadSamples) + 2, 1.0);

    rmsCoefficient = onePoleCoefficient (rmsWindowSeconds, sampleRate);
    limiterRelease = onePoleCoefficient (limiterReleaseSeconds, sampleRate);

    boostCoefficient = onePoleCoefficient (boostSmoothingSeconds, sampleRate);
    cutCoefficient = onePoleCoefficient (cutSmoothingSeconds, sampleRate);
    maximumBoostGain = juce::Decibels::decibelsToGain (maximumBoostDb);
    maximumCutGain = juce::Decibels::decibelsToGain (maximumCutDb);
    ceilingLinear = juce::Decibels::decibelsToGain (ceilingDb);

    for (auto& weighting : dryWeighting)
        weighting.prepare (sampleRate);

    for (auto& weighting : wetWeighting)
        weighting.prepare (sampleRate);

    width.reset (sampleRate, smoothingSeconds);
    width.setCurrentAndTargetValue (width.getTargetValue());

    reset();
}

void GlueModule::reset()
{
    for (auto& line : lookahead)
        std::fill (line.begin(), line.end(), 0.0f);

    std::fill (gainHistory.begin(), gainHistory.end(), 1.0);
    std::fill (dequeIndices.begin(), dequeIndices.end(), 0);
    std::fill (dequeValues.begin(), dequeValues.end(), 1.0);

    for (auto& weighting : dryWeighting)
        weighting.reset();

    for (auto& weighting : wetWeighting)
        weighting.reset();

    dryMeanSquare = wetMeanSquare = 0.0;
    autogainGain = 1.0;
    requiredGain = 1.0;
    instantDemand = 1.0;
    lookaheadWrite = 0;
    dequeHead = dequeCount = 0;
    sampleCounter = 0;
    limiterGain = 1.0;
    limiterReductionAverage = 1.0;
    safetyClampCount = 0;
    maxOvershoot = 0.0;
}

void GlueModule::setParams (const ModuleParams&)
{
    // Glue has no rolled parameter: width is a performance control and the rest is fixed (D-08).
}

void GlueModule::setWidthPercent (double percent) noexcept
{
    width.setTargetValue (juce::jlimit (0.0, 2.0, percent / 100.0));
}

void GlueModule::setDryReference (const juce::AudioBuffer<float>& dry, int numSamples)
{
    // Only the running mean square is kept, so nothing has to be copied.
    const auto channels = juce::jmin (dry.getNumChannels(), preparedChannels);

    if (channels <= 0 || numSamples <= 0)
        return;

    const auto counted = juce::jmin (numSamples, preparedBlockSize);

    for (int i = 0; i < counted; ++i)
    {
        double sum = 0.0;

        for (int channel = 0; channel < channels; ++channel)
        {
            auto value = static_cast<double> (dry.getReadPointer (channel)[i]);

            // K weighted before the mean square: a low pass takes a lot of energy out but far less
            // loudness, because the ear weights the bottom end down (D-70).
            if (kWeighting)
                value = dryWeighting[static_cast<size_t> (channel)].process (value);

            sum += value * value;
        }

        dryMeanSquare = sum / channels + rmsCoefficient * (dryMeanSquare - sum / channels);

        // Kept per sample so the autogain can compare like with like, whatever the block size (D-77).
        dryMeanSquareAt[static_cast<size_t> (i)] = dryMeanSquare;
    }
}

void GlueModule::widthSample (float* const* data, int i, int numChannels) noexcept
{
    // Advanced even in mono, so the smoothed value tracks time rather than the number of channels.
    const auto w = static_cast<float> (width.getNextValue());

    if (numChannels < 2)
        return;

    const auto mid = (data[0][i] + data[1][i]) * 0.5f;
    const auto side = (data[0][i] - data[1][i]) * 0.5f * w;

    data[0][i] = mid + side;
    data[1][i] = mid - side;
}

void GlueModule::autogainSample (float* const* data, int i, int numChannels) noexcept
{
    double sum = 0.0;

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto value = static_cast<double> (data[channel][i]);

        if (kWeighting)
            value = wetWeighting[static_cast<size_t> (channel)].process (value);

        sum += value * value;
    }

    const auto instant = sum / numChannels;
    wetMeanSquare = instant + rmsCoefficient * (wetMeanSquare - instant);

    // Below this there is nothing to match and the ratio would be noise.
    constexpr double floorMeanSquare = 1.0e-9;

    // The dry value belonging to *this* sample, not the one the whole block left behind (D-77).
    const auto dryHere = i < static_cast<int> (dryMeanSquareAt.size())
                           ? dryMeanSquareAt[static_cast<size_t> (i)]
                           : dryMeanSquare;

    auto wanted = 1.0;

    if (wetMeanSquare > floorMeanSquare && dryHere > floorMeanSquare)
        wanted = std::sqrt (dryHere / wetMeanSquare);

    // What the limiter has been taking, folded into the target: aiming at a level the limiter removes part
    // of again is how the output ends up below the dry it was matched to (D-88). Floored, because a
    // division by a gain that has collapsed would ask for a boost nobody wants.
    if (limiterCompensation)
        wanted /= juce::jmax (0.1, limiterReductionAverage);

    // What the chain would need, kept before the clamp. Bounded well outside the clamp rather than at it,
    // so "more than the ceiling allows" is a statement about the demand and not about the ceiling (D-108).
    const auto demand = juce::jlimit (juce::Decibels::decibelsToGain (-24.0),
                                      juce::Decibels::decibelsToGain (24.0), wanted);

    instantDemand = demand;

    if (autogainSmoothing)
    {
        const auto demandCoefficient = demand > requiredGain ? boostCoefficient : cutCoefficient;
        requiredGain = demand + demandCoefficient * (requiredGain - demand);
    }
    else
    {
        requiredGain = demand;
    }

    wanted = juce::jlimit (maximumCutGain, maximumBoostGain, wanted);

    if (autogainSmoothing)
    {
        // Slow when raising the level, quicker when lowering it: a gate lowers the mean square on purpose,
        // and chasing that upwards fast is exactly the pumping to avoid (D-18).
        const auto coefficient = wanted > autogainGain ? boostCoefficient : cutCoefficient;
        autogainGain = wanted + coefficient * (autogainGain - wanted);
    }
    else
    {
        autogainGain = wanted;
    }

    for (int channel = 0; channel < numChannels; ++channel)
        data[channel][i] = static_cast<float> (data[channel][i] * autogainGain);
}

void GlueModule::limiterSample (float* const* data, int i, int numChannels) noexcept
{
    const auto lineLength = static_cast<int> (lookahead[0].size());
    const auto historyLength = static_cast<int> (gainHistory.size());

    // Required gain for this sample, before the lookahead.
    double peak = 0.0;

    for (int channel = 0; channel < numChannels; ++channel)
        peak = juce::jmax (peak, std::abs (static_cast<double> (data[channel][i])));

    const auto required = peak > ceilingLinear ? ceilingLinear / peak : 1.0;

    gainHistory[static_cast<size_t> (sampleCounter % historyLength)] = required;

    // The monotonic deque, maintained whichever method is selected, so switching does not need a warm-up.
    const auto capacity = static_cast<int> (dequeIndices.size());

    // Anything at the back that is no smaller than the new value can never be the minimum again.
    while (dequeCount > 0)
    {
        const auto back = (dequeHead + dequeCount - 1) % capacity;

        if (dequeValues[static_cast<size_t> (back)] < required)
            break;

        --dequeCount;
    }

    const auto insertAt = (dequeHead + dequeCount) % capacity;
    dequeIndices[static_cast<size_t> (insertAt)] = sampleCounter;
    dequeValues[static_cast<size_t> (insertAt)] = required;
    ++dequeCount;

    // And anything at the front that has left the window is gone.
    while (dequeCount > 1 && dequeIndices[static_cast<size_t> (dequeHead)] <= sampleCounter - historyLength)
    {
        dequeHead = (dequeHead + 1) % capacity;
        --dequeCount;
    }

    // Push the delayed sample in and take the one that is `lookaheadSamples` old out.
    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto& line = lookahead[static_cast<size_t> (channel)];
        const auto readIndex = (lookaheadWrite + 1) % lineLength;
        const auto delayed = line[static_cast<size_t> (readIndex)];
        line[static_cast<size_t> (lookaheadWrite)] = data[channel][i];
        data[channel][i] = delayed;
    }

    lookaheadWrite = (lookaheadWrite + 1) % lineLength;

    // The smallest required gain anywhere in the lookahead window: the limiter has to be down to it by the
    // time that sample arrives.
    double windowMinimum = dequeValues[static_cast<size_t> (dequeHead)];

    if (windowMethod == WindowMinimum::linearScan)
    {
        windowMinimum = 1.0;

        for (int n = 0; n < historyLength; ++n)
            windowMinimum = juce::jmin (windowMinimum, gainHistory[static_cast<size_t> (n)]);
    }

    // Down immediately, up on a release. Going down within the window is what the lookahead buys.
    limiterGain = windowMinimum < limiterGain
                    ? windowMinimum
                    : windowMinimum + limiterRelease * (limiterGain - windowMinimum);

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto value = static_cast<double> (data[channel][i]) * limiterGain;

        // Safety net. It should never engage; if it does, the control signal overshot.
        if (std::abs (value) > ceilingLinear)
        {
            maxOvershoot = juce::jmax (maxOvershoot, std::abs (value) / ceilingLinear - 1.0);
            value = value > 0.0 ? ceilingLinear : -ceilingLinear;
            ++safetyClampCount;
        }

        data[channel][i] = static_cast<float> (value);
    }

    // Reported to the autogain over the same window as the loudness measure, so what it reads is an average
    // and not a per-sample control signal (D-88).
    limiterReductionAverage = limiterGain + rmsCoefficient * (limiterReductionAverage - limiterGain);

    ++sampleCounter;
}

void GlueModule::process (juce::AudioBuffer<float>& wet, const ClockInfo&)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0)
        return;

    // Width, then autogain, then limiter (D-69) - per sample, not as three passes over the block. The
    // autogain reads what the limiter reported, and three passes would hand it the value from the end of
    // the previous block, which makes the output depend on where the block boundary sits.
    auto* const* data = wet.getArrayOfWritePointers();

    for (int i = 0; i < numSamples; ++i)
    {
        widthSample (data, i, numChannels);
        autogainSample (data, i, numChannels);

        if (limiterEnabled)
            limiterSample (data, i, numChannels);
    }
}

} // namespace shufflefx
