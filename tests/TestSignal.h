#pragma once

#include <juce_core/juce_core.h>

#include <cmath>

/** The frozen measurement signal.

    Every level measurement that is meant to be compared over time uses this and nothing else. It is a
    deterministic generator rather than a file so it works at any sample rate and cannot go missing, and a
    checksum test pins it: change a constant here and that test fails, which is the point. If the autogain
    statistics move between two runs, the reason must be the chain, never the signal.

    Noise would be the wrong material. Its crest factor barely moves, so a level follower has nothing to
    chase and the pumping an autogain has to avoid never appears (docs/DSP_NOTES.md 4.4). */
namespace shufflefx::testsignal
{

/** Kicks on every beat at 120 BPM, snare-like bursts on two and four, a sustained pad underneath. */
/** The loop before the clip. Both public variants are built from this, so they differ in exactly one
    thing and nothing else can drift between them. */
inline double drumLoopRaw (int index, double sampleRate) noexcept
{
    const auto t = index / sampleRate;
    const auto beat = std::fmod (t * 2.0, 1.0);          // 120 BPM
    const auto bar = std::fmod (t * 0.5, 1.0);

    const auto kick = std::sin (juce::MathConstants<double>::twoPi * 55.0 * t) * std::exp (-beat * 28.0) * 0.8;

    const auto snareOn = (bar > 0.25 && bar < 0.27) || (bar > 0.75 && bar < 0.77);
    const auto snare = snareOn ? ((index % 3 == 0) ? 0.55 : -0.5) * std::exp (-std::fmod (bar, 0.25) * 90.0)
                               : 0.0;

    const auto pad = std::sin (juce::MathConstants<double>::twoPi * 220.0 * t) * 0.12;

    return kick + snare + pad;
}

/** The frozen measurement signal, clipped to full scale. This is the stress case: a clipped peak is a
    corner, and corners are the worst input a linear phase filter can be given (D-91). */
inline float drumLoop (int index, double sampleRate = 48000.0) noexcept
{
    return static_cast<float> (juce::jlimit (-1.0, 1.0, drumLoopRaw (index, sampleRate)));
}

/** The same loop with about 3 dB of headroom and **no clip**, which is what a mixer channel usually looks
    like. Identical in every other respect, so a difference between the two measurements can only come from
    the clipping (D-95). The factor puts the peak near 0.7, which is -3.1 dBFS. */
inline float drumLoopWithHeadroom (int index, double sampleRate = 48000.0) noexcept
{
    return static_cast<float> (drumLoopRaw (index, sampleRate) * 0.48);
}

/** A quarter-note gate. Used where a wet path has to differ rhythmically from the dry one, which is the
    only situation in which an autogain has anything to chase. */
inline double quarterGate (int index, double sampleRate = 48000.0) noexcept
{
    const auto phase = std::fmod (index / sampleRate * 2.0, 1.0);
    return 0.25 + 0.75 * (1.0 - phase);
}

/** Checksum over the first two seconds at 48 kHz, so a change to the generator is caught. */
inline std::uint64_t checksum (int numSamples = 96000, double sampleRate = 48000.0) noexcept
{
    std::uint64_t hash = 0xCBF29CE484222325ull;

    for (int i = 0; i < numSamples; ++i)
    {
        // Quantise to 24 bits before hashing, so the value does not depend on the last float bit.
        const auto quantised = static_cast<std::int32_t> (std::lround (drumLoop (i, sampleRate) * 8388607.0));

        hash ^= static_cast<std::uint64_t> (static_cast<std::uint32_t> (quantised));
        hash *= 0x100000001B3ull;
    }

    return hash;
}

} // namespace shufflefx::testsignal
