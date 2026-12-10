#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <vector>

/** Small building blocks of the colour layer (DSP_NOTES 18). Header-only, allocation only in `prepare`. */
namespace shufflefx::colourdsp
{

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double twoPi = 2.0 * pi;

/** Zero-delay-feedback state variable filter (TPT, Zavalishin / Simper), all three outputs per call. The
    same structure the PB Formant Filter uses; here in double and with the outputs exposed. */
struct Svf
{
    double g = 0.0, k = 1.4142, a1 = 1.0, a2 = 0.0, a3 = 0.0;
    double ic1 = 0.0, ic2 = 0.0;
    double lp = 0.0, bp = 0.0, hp = 0.0;

    void set (double hz, double q, double sampleRate) noexcept
    {
        hz = juce::jlimit (5.0, 0.45 * sampleRate, hz);
        g = std::tan (pi * hz / sampleRate);
        k = 1.0 / juce::jmax (0.05, q);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() noexcept { ic1 = ic2 = lp = bp = hp = 0.0; }

    void process (double x) noexcept
    {
        const auto v3 = x - ic2;
        const auto v1 = a1 * ic1 + a2 * v3;
        const auto v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }

    /** Band-pass with unity gain at the centre. */
    double bandUnity() const noexcept { return k * bp; }
};

/** One-pole low-pass, coefficient from a cutoff. */
struct OnePole
{
    double z = 0.0, c = 1.0;

    void set (double hz, double sampleRate) noexcept
    {
        c = 1.0 - std::exp (-twoPi * juce::jlimit (1.0, 0.49 * sampleRate, hz) / sampleRate);
    }

    double lowpass (double x) noexcept { z += c * (x - z); return z; }
    double highpass (double x) noexcept { return x - lowpass (x); }
    void reset() noexcept { z = 0.0; }
};

/** Attack/release envelope follower on the absolute value. */
struct Follower
{
    double env = 0.0, attack = 0.0, release = 0.0;

    void set (double attackMs, double releaseMs, double sampleRate) noexcept
    {
        attack = 1.0 - std::exp (-1.0 / (juce::jmax (0.05, attackMs) * 0.001 * sampleRate));
        release = 1.0 - std::exp (-1.0 / (juce::jmax (0.05, releaseMs) * 0.001 * sampleRate));
    }

    double process (double x) noexcept
    {
        const auto a = std::abs (x);
        env += (a > env ? attack : release) * (a - env);
        return env;
    }

    void reset() noexcept { env = 0.0; }
};

/** A power-of-two stereo ring buffer with fractional reads. */
struct Ring
{
    std::vector<float> data[2];
    int mask = 0, write = 0;

    void prepare (int minimumLength)
    {
        int size = 1;

        while (size < minimumLength)
            size <<= 1;

        for (auto& d : data)
            d.assign (static_cast<size_t> (size), 0.0f);

        mask = size - 1;
        write = 0;
    }

    void reset() noexcept
    {
        for (auto& d : data)
            std::fill (d.begin(), d.end(), 0.0f);

        write = 0;
    }

    int length() const noexcept { return mask + 1; }

    void push (float l, float r) noexcept
    {
        data[0][static_cast<size_t> (write)] = l;
        data[1][static_cast<size_t> (write)] = r;
        write = (write + 1) & mask;
    }

    /** `delay` samples behind the most recently pushed sample (0 = that sample). */
    float read (int channel, double delay) const noexcept
    {
        delay = juce::jlimit (0.0, static_cast<double> (mask - 2), delay);
        const auto whole = static_cast<int> (delay);
        const auto frac = static_cast<float> (delay - whole);
        const auto& d = data[channel & 1];
        const auto i0 = (write - 1 - whole) & mask;
        const auto i1 = (i0 - 1) & mask;
        return d[static_cast<size_t> (i0)] + frac * (d[static_cast<size_t> (i1)] - d[static_cast<size_t> (i0)]);
    }
};

/** Mono delay line for combs and reverb lines. */
struct Line
{
    std::vector<float> data;
    int mask = 0, write = 0;

    void prepare (int minimumLength)
    {
        int size = 1;

        while (size < minimumLength)
            size <<= 1;

        data.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;
        write = 0;
    }

    void reset() noexcept { std::fill (data.begin(), data.end(), 0.0f); write = 0; }

    void push (float x) noexcept { data[static_cast<size_t> (write)] = x; write = (write + 1) & mask; }

    float read (double delay) const noexcept
    {
        delay = juce::jlimit (1.0, static_cast<double> (mask - 2), delay);
        const auto whole = static_cast<int> (delay);
        const auto frac = static_cast<float> (delay - whole);
        const auto i0 = (write - whole) & mask;
        const auto i1 = (i0 - 1) & mask;
        return data[static_cast<size_t> (i0)] + frac * (data[static_cast<size_t> (i1)] - data[static_cast<size_t> (i0)]);
    }
};

/** Two-tap delay-line pitch shifter for a single stream, per sample (the same principle as
    `PitchShifter`, which works per block and cannot sit inside a feedback loop). */
struct GrainShifter
{
    Line line;
    double phase = 0.0;      ///< 0..1 through the grain
    double grain = 2048.0;   ///< samples

    void prepare (double sampleRate, double grainSeconds)
    {
        grain = juce::jmax (64.0, grainSeconds * sampleRate);
        line.prepare (static_cast<int> (grain * 2.0 + 8.0));
        phase = 0.0;
    }

    void reset() noexcept { line.reset(); phase = 0.0; }

    float process (float x, double ratio) noexcept
    {
        line.push (x);
        // Delay runs from grain down to 0 for ratio > 1 (reads catch up), so the tap moves at `ratio`.
        phase += (1.0 - ratio) / grain;
        phase -= std::floor (phase);
        const auto p2 = phase + 0.5 - std::floor (phase + 0.5);
        const auto w1 = std::sin (pi * phase), w2 = std::sin (pi * p2);
        return static_cast<float> (w1 * line.read (1.0 + phase * grain) + w2 * line.read (1.0 + p2 * grain));
    }
};

/** Soft safety ceiling: transparent below 0.9, approaches 1.0 above. */
inline float softCeiling (float x) noexcept
{
    const auto a = std::abs (x);

    if (a <= 0.9f)
        return x;

    const auto y = 0.9f + 0.1f * std::tanh ((a - 0.9f) * 10.0f);
    return x < 0.0f ? -y : y;
}

/** A uniform value in [0, 1) from a 64-bit hash. */
inline double unitFromHash (std::uint64_t h) noexcept
{
    return static_cast<double> (h >> 11) * (1.0 / 9007199254740992.0);
}

} // namespace shufflefx::colourdsp
