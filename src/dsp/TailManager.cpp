#include "dsp/TailManager.h"

#include <cmath>

namespace shufflefx
{

void TailManager::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 44100.0;

    length = juce::jmax (1, static_cast<int> (std::lround (crossfadeSeconds * rate)));
    tail.setSize (juce::jmax (1, numChannels), juce::jmax (1, maxBlockSize), false, true, false);

    reset();
}

void TailManager::reset() noexcept
{
    position = length;
    tail.clear();
}

void TailManager::start() noexcept
{
    position = 0;
}

bool TailManager::mix (juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    if (! isFading())
        return false;

    const auto numChannels = juce::jmin (buffer.getNumChannels(), tail.getNumChannels());
    constexpr auto halfPi = juce::MathConstants<double>::halfPi;

    for (int i = 0; i < numSamples; ++i)
    {
        // Clamped rather than stopped: the block that finishes the fade still has samples after it, and
        // they must come from the incoming chain alone.
        const auto phase = juce::jmin (1.0, static_cast<double> (position) / length);

        const auto incoming = law == Law::equalPower ? std::sin (phase * halfPi) : phase;
        const auto outgoing = law == Law::equalPower ? std::cos (phase * halfPi) : 1.0 - phase;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto* out = buffer.getWritePointer (channel);
            out[i] = static_cast<float> (out[i] * incoming + tail.getReadPointer (channel)[i] * outgoing);
        }

        if (position < length)
            ++position;
    }

    return ! isFading();
}

} // namespace shufflefx
