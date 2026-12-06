#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace shufflefx
{

/** What the master display and the level meters show (DESIGN.md 12.1, 15a): the input and the output of the
    plugin as a short history of signed peaks, and the output peak per channel.

    **It never gives anything back to the audio.** It reads two buffers and writes atomics, like the Analyzer
    (D-103); the render path does not know it exists.

    The input is read before the chain and the output after it, block by block, and both passes advance the
    same chunk counter from the same starting point - so point `k` of the input history and point `k` of the
    output history cover the same samples. No allocation: the state is a counter and two accumulators. */
class ScopeTap
{
public:
    static constexpr int numPoints = 128;
    static constexpr int chunkSamples = 256;

    void reset() noexcept
    {
        counter = 0;
        writeIndex = 0;
        inAccumulator = outAccumulator = 0.0f;

        for (auto& p : inPoints)  p.store (0.0f, std::memory_order_relaxed);
        for (auto& p : outPoints) p.store (0.0f, std::memory_order_relaxed);

        written.store (0, std::memory_order_relaxed);
        peaks[0].store (0.0f, std::memory_order_relaxed);
        peaks[1].store (0.0f, std::memory_order_relaxed);
    }

    /** Audio thread, before the chain. */
    void readInput (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept
    {
        auto localCounter = counter;
        auto localIndex = writeIndex;
        auto accumulator = inAccumulator;

        scan (buffer, numSamples, localCounter, localIndex, accumulator, inPoints);
        inAccumulator = accumulator;
    }

    /** Audio thread, after the chain. Commits the chunk position and the meter peaks. */
    void readOutput (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept
    {
        scan (buffer, numSamples, counter, writeIndex, outAccumulator, outPoints);
        written.store (writeIndex, std::memory_order_release);

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto source = juce::jmin (ch, buffer.getNumChannels() - 1);

            if (source < 0)
                continue;

            const auto level = buffer.getMagnitude (source, 0, numSamples);
            auto& slot = peaks[static_cast<size_t> (ch)];

            if (level > slot.load (std::memory_order_relaxed))
                slot.store (level, std::memory_order_relaxed);
        }
    }

    /** Message thread. `count` most recent points, oldest first. */
    template <typename Visit>
    void history (int count, Visit&& visit) const
    {
        const auto end = written.load (std::memory_order_acquire);

        for (int i = 0; i < count; ++i)
        {
            const auto index = static_cast<size_t> (((end - count + i) % numPoints + numPoints) % numPoints);
            visit (i, inPoints[index].load (std::memory_order_relaxed), outPoints[index].load (std::memory_order_relaxed));
        }
    }

    /** Message thread. The output peak of a channel since the last call. */
    float takePeak (int channel) noexcept
    {
        return peaks[static_cast<size_t> (juce::jlimit (0, 1, channel))].exchange (0.0f, std::memory_order_relaxed);
    }

private:
    using Points = std::array<std::atomic<float>, numPoints>;

    static void scan (const juce::AudioBuffer<float>& buffer, int numSamples, int& chunkCounter, int& index,
                      float& accumulator, Points& points) noexcept
    {
        const auto channels = juce::jmin (2, buffer.getNumChannels());

        for (int i = 0; i < numSamples; ++i)
        {
            auto sample = 0.0f;

            for (int ch = 0; ch < channels; ++ch)
                sample += buffer.getSample (ch, i);

            if (channels > 0)
                sample /= static_cast<float> (channels);

            if (std::abs (sample) > std::abs (accumulator))
                accumulator = sample;

            if (++chunkCounter >= chunkSamples)
            {
                points[static_cast<size_t> (index)].store (accumulator, std::memory_order_relaxed);
                index = (index + 1) % numPoints;
                chunkCounter = 0;
                accumulator = 0.0f;
            }
        }
    }

    int counter = 0, writeIndex = 0;
    float inAccumulator = 0.0f, outAccumulator = 0.0f;

    Points inPoints {}, outPoints {};
    std::atomic<int> written { 0 };
    std::array<std::atomic<float>, 2> peaks {};
};

} // namespace shufflefx
