#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace shufflefx

{

/** Three band levels per channel for the waveform walls (docs/DSP_NOTES.md 14, DESIGN.md 15a, D-28, D-103).

    It is not a meter: what it produces is looked at, not judged, and nothing in the plugin depends on it.
    That is why it may be as approximate as it is - three state variable filters and an envelope follower,
    no FFT.

    **It never gives anything back to the audio.** It reads the buffer and writes six atomics; the render
    path does not know it exists. `setEnabled(false)` is there so a test can prove that rather than assume
    it - the two renders have to be identical to the bit. */
class Analyzer
{
public:
    static constexpr int numBands = 3;

    /** Geometric centres of the three bands from D-28: 40-200, 200-2500 and 2500-12000 Hz. */
    static constexpr double bandCentresHz[numBands] = { 89.44, 707.11, 5477.23 };
    static constexpr double bandQ = 0.7;

    /** D-28. Fast enough that a hit reads as movement, slow enough that the wall does not flicker. */
    static constexpr double attackSeconds = 0.005;
    static constexpr double releaseSeconds = 0.080;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Audio thread. Reads `buffer` and writes the six values; touches nothing else. */
    void process (const juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    void setEnabled (bool shouldRun) noexcept { enabled = shouldRun; }

    /** Message thread. The six values carry no promise of belonging to the same block - they can stand up
        to about 10 ms apart, which no eye resolves (D-103). An indicator that puts the bands into a ratio
        would need a shared snapshot and is the point at which this stops being enough. */
    float getBandLevel (int channel, int band) const noexcept
    {
        return levels[static_cast<size_t> (juce::jlimit (0, 1, channel))]
                     [static_cast<size_t> (juce::jlimit (0, numBands - 1, band))]
                   .load (std::memory_order_relaxed);
    }

private:
    /** One state variable filter in TPT form (Zavalishin). Only the bandpass output is taken. */
    struct BandFilter
    {
        double ic1 = 0.0, ic2 = 0.0;

        void reset() noexcept { ic1 = ic2 = 0.0; }

        double process (double x, double a1, double a2, double a3) noexcept
        {
            const auto v3 = x - ic2;
            const auto v1 = a1 * ic1 + a2 * v3;
            const auto v2 = ic2 + a2 * ic1 + a3 * v3;

            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;

            return v1;
        }
    };

    struct Coefficients
    {
        double a1 = 0.0, a2 = 0.0, a3 = 0.0;
    };

    std::array<Coefficients, numBands> coefficients {};
    std::array<std::array<BandFilter, numBands>, 2> filters {};
    std::array<std::array<double, numBands>, 2> followers {};
    std::array<std::array<std::atomic<float>, numBands>, 2> levels {};

    double attackCoefficient = 0.0;
    double releaseCoefficient = 0.0;
    bool enabled = true;
};

} // namespace shufflefx
