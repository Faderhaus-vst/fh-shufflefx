#include "dsp/Analyzer.h"

#include <cmath>

namespace shufflefx
{

namespace
{
/** Below this the follower is set to zero rather than allowed to trail off.

    Two reasons, and the second is the one that matters: three filters ringing down at silence are three
    sources of denormals, and a wall that stands visibly above the floor with the transport stopped looks
    broken. */
constexpr double silenceThreshold = 1.0e-9;
}

void Analyzer::prepare (double sampleRate) noexcept
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 44100.0;

    for (int band = 0; band < numBands; ++band)
    {
        const auto g = std::tan (juce::MathConstants<double>::pi * bandCentresHz[band] / rate);
        const auto k = 1.0 / bandQ;

        auto& c = coefficients[static_cast<size_t> (band)];
        c.a1 = 1.0 / (1.0 + g * (g + k));
        c.a2 = g * c.a1;
        c.a3 = g * c.a2;
    }

    attackCoefficient = std::exp (-1.0 / (attackSeconds * rate));
    releaseCoefficient = std::exp (-1.0 / (releaseSeconds * rate));

    reset();
}

void Analyzer::reset() noexcept
{
    for (auto& channel : filters)
        for (auto& filter : channel)
            filter.reset();

    for (auto& channel : followers)
        channel.fill (0.0);

    for (auto& channel : levels)
        for (auto& level : channel)
            level.store (0.0f, std::memory_order_relaxed);
}

void Analyzer::process (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    if (! enabled || numSamples <= 0)
        return;

    const auto numChannels = juce::jmin (buffer.getNumChannels(), 2);

    for (int channel = 0; channel < numChannels; ++channel)
    {
        const auto* data = buffer.getReadPointer (channel);
        auto& channelFilters = filters[static_cast<size_t> (channel)];
        auto& channelFollowers = followers[static_cast<size_t> (channel)];

        for (int band = 0; band < numBands; ++band)
        {
            const auto& c = coefficients[static_cast<size_t> (band)];
            auto& filter = channelFilters[static_cast<size_t> (band)];
            auto& follower = channelFollowers[static_cast<size_t> (band)];

            for (int i = 0; i < numSamples; ++i)
            {
                const auto rectified = std::abs (filter.process (static_cast<double> (data[i]),
                                                                 c.a1, c.a2, c.a3));
                const auto coefficient = rectified > follower ? attackCoefficient : releaseCoefficient;
                follower = rectified + coefficient * (follower - rectified);
            }

            if (follower < silenceThreshold)
                follower = 0.0;

            // Once per block, not once per sample: the GUI reads it at frame rate, and writing 512 times
            // for one value that gets read every twentieth block is work nobody collects (D-103).
            levels[static_cast<size_t> (channel)][static_cast<size_t> (band)]
                .store (static_cast<float> (follower), std::memory_order_relaxed);
        }
    }
}

} // namespace shufflefx
