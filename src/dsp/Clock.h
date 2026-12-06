#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>

/** The single time base every synced module reads (docs/DSP_NOTES.md 1).

    Everything is derived from the host's `ppqPosition`, never from a running sample counter. That one
    choice is what makes starting mid-bar latch immediately, keeps a tempo change from accumulating drift,
    and makes a loop jump land in the same block. */
namespace shufflefx
{

/** What one block knows about musical time. A plain value, handed to every module (DESIGN.md 5.1). */
struct ClockInfo
{
    double bpm = 120.0;
    int timeSigNumerator = 4;
    int timeSigDenominator = 4;

    bool isPlaying = false;
    bool usingFallback = false;      ///< transport stopped, running on the internal clock (D-29.2)

    double ppqAtBlockStart = 0.0;    ///< quarter notes since song start
    double ppqPerSample = 0.0;       ///< bpm / 60 / sampleRate

    /** Sample position since song start, computed once per block and only incremented inside it. Noise
        reads it; deriving it per sample from ppq would jump at block boundaries (D-16). */
    std::int64_t sampleIndexAtBlockStart = 0;

    double swing = 0.0;              ///< 0 to 0.18, see DESIGN.md 4.3

    /** Length of one bar in quarter notes. 4/4 gives 4, 6/8 gives 3. */
    double barLengthInQuarters() const noexcept
    {
        const auto numerator = juce::jmax (1, timeSigNumerator);
        const auto denominator = juce::jmax (1, timeSigDenominator);
        return 4.0 * numerator / denominator;
    }

    /** Quarter notes at a sample in this block.

        **Derived from the absolute sample index, not from the block start plus an offset** (D-128). The
        two are the same number in arithmetic and not in floating point: `f(blockStart) + d · i` rounds
        differently depending on how the host cut the blocks, so the same moment in the song came out a
        last bit apart at 64 samples and at 4096. One shaper survives that; eleven of them, some feeding
        delay lines and feedback paths, do not - the difference grows until it is a whole sample.

        `ppqOrigin` carries where the song's quarter-note zero sits and is snapped by the clock, so this is
        one multiplication on an exact integer and a constant. Same moment, same number, whatever the block
        size - which is what CLAUDE.md asks for and what D-105 already demanded for switching points. */
    double ppqAt (int sample) const noexcept
    {
        // Where quarter-note zero sits, snapped. The raw difference is where the last-bit noise lives:
        // two hosts cutting the same second into 64s and into 4096s hand over ppq values that differ
        // around the sixteenth digit, and the origin inherits it. The snap swallows that and nothing else.
        //
        // **A picoquarter, fixed.** Two bounds meet here and both are real. It has to be coarser than the
        // last-bit noise at the positions a render actually visits - a few quarters, so about 1e-15 - and
        // finer than the drift a tempo ramp is allowed to show, which the clock tests pin at 1e-12 of a
        // bar. 1e-12 quarters sits three orders above the first and four below the second.
        //
        // A grid that grew with the position was tried and is wrong in both directions: at bar four it is
        // needlessly coarse, and by bar three thousand - where a tempo ramp puts the origin - it costs
        // more precision than the ramp test allows. Bit-equality across block sizes **under a moving
        // tempo** is not claimed and not tested: the host hands the two runs different numbers there, so
        // there is nothing for a snap to align.
        //
        // Derived here rather than stored next to `ppqAtBlockStart`, because two fields that have to
        // agree are two fields that one day will not - every hand-built `ClockInfo` in the tests sets the
        // block start and would have left the origin at zero.
        constexpr double grid = 1.0e-12;
        const auto origin = ppqAtBlockStart - ppqPerSample * static_cast<double> (sampleIndexAtBlockStart);

        return std::round (origin / grid) * grid + ppqPerSample * static_cast<double> (sampleIndexAt (sample));
    }

    std::int64_t sampleIndexAt (int sample) const noexcept
    {
        return sampleIndexAtBlockStart + sample;
    }

    /** Position in quarter notes with the swing warp applied. Everything phase-related goes through this,
        so a 1/16 shaper swings consistently with a 1/4 one. */
    double swungPpqAt (int sample) const noexcept;

    /** Phase within the bar, 0 to 1. */
    double barPhaseAt (int sample) const noexcept;

    /** Phase within a cycle of `cycleInQuarters`, 0 to 1, with an optional offset in cycles. */
    double cyclePhaseAt (int sample, double cycleInQuarters, double phaseOffset = 0.0) const noexcept;
};

/** One cell of a coefficient grid that is tied to the song position rather than to the block.

    Every module that updates coefficients or advances a smoothed value in steps rather than per sample
    uses this. Two things have to hold for a render to come out the same whatever the host's block size:

    - cell boundaries sit at absolute multiples of `interval`, not at block starts, and
    - a cell that a block boundary cuts in half still behaves as one cell. That is what `isCellStart` is
      for: coefficients are recomputed and smoothed values advanced only there, so the second half of a
      split cell continues with the values the first half was using.

    Without the second rule a render at 100 samples per block still differs from one at 333, because the
    two split different cells (CLAUDE.md, "Nichts darf von der Blockgröße abhängen"). */
struct GridCell
{
    int length = 1;         ///< samples to process before the next call
    int offset = 0;         ///< position of this piece inside its cell, 0 to interval - 1
    bool isCellStart = false;
};

inline GridCell gridCellAt (std::int64_t absoluteSampleIndex, int interval, int remaining) noexcept
{
    const auto safeInterval = juce::jmax (1, interval);
    const auto offset = static_cast<int> (absoluteSampleIndex % safeInterval);

    return { juce::jmin (remaining, safeInterval - offset), offset, offset == 0 };
}

/** Warps the phase inside one beat so that the eighth-note offbeat lands later (D-14).

    This is the inverse warp on purpose: to make the event at phase 0.5 sound later, the clock must report
    phase 0.5 at the later time position. Continuous, strictly increasing, and the identity at swing 0. */
double swungBeatPhase (double phase, double swing) noexcept;

/** Owns the little state the clock needs: the fallback position and the last values a host gave us. */
class Clock
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Reads the play head once and returns what this block should use. Safe to call with a null play
        head, with a stopped transport, and with a host that omits any of the optional fields. */
    ClockInfo processBlock (juce::AudioPlayHead* playHead, int numSamples, double swing) noexcept;

private:
    double sampleRate = 44100.0;
    double fallbackPpq = 0.0;
    std::int64_t fallbackSampleIndex = 0;
    double lastKnownBpm = 120.0;
    int lastNumerator = 4;
    int lastDenominator = 4;
};

} // namespace shufflefx
