// Bar clock, fallback clock and swing (docs/DSP_NOTES.md 1).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/Clock.h"

#include <cmath>
#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;

namespace
{

/** A play head a test can drive by hand. */
class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! provides)
            return juce::nullopt;

        return position;
    }

    void set (double ppq, double bpm, bool playing, int numerator = 4, int denominator = 4)
    {
        position.setPpqPosition (ppq);
        position.setBpm (bpm);
        position.setIsPlaying (playing);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { numerator, denominator });
        position.setTimeInSeconds (ppq * 60.0 / bpm);
    }

    PositionInfo position;
    bool provides = true;
};

ClockInfo blockAt (Clock& clock, FakePlayHead& head, double ppq, double bpm, int numSamples, double swing = 0.0)
{
    head.set (ppq, bpm, true);
    return clock.processBlock (&head, numSamples, swing);
}

} // namespace

TEST_CASE ("Swing is the identity at zero and monotonic everywhere", "[clock][swing]")
{
    for (double phase = 0.0; phase <= 1.0; phase += 0.01)
        CHECK_THAT (swungBeatPhase (phase, 0.0), WithinAbs (phase, 1.0e-12));

    for (double swing = 0.0; swing <= 0.18; swing += 0.01)
    {
        double previous = -1.0;

        for (double phase = 0.0; phase <= 1.0; phase += 0.005)
        {
            const auto warped = swungBeatPhase (phase, swing);
            REQUIRE (warped >= previous);        // monotonic
            REQUIRE (warped >= -1.0e-12);
            REQUIRE (warped <= 1.0 + 1.0e-12);
            previous = warped;
        }

        // Endpoints are fixed, so bar boundaries never move.
        CHECK_THAT (swungBeatPhase (0.0, swing), WithinAbs (0.0, 1.0e-12));
        CHECK_THAT (swungBeatPhase (1.0, swing), WithinAbs (1.0, 1.0e-12));
    }
}

TEST_CASE ("Swing moves the offbeat by a third of an eighth", "[clock][swing]")
{
    for (double swing : { 0.05, 0.10, 0.18, 1.0 })
    {
        // The event that used to sit at phase 0.5 now happens at 0.5 + swing/6.
        const auto pivot = 0.5 + swing / 6.0;
        CHECK_THAT (swungBeatPhase (pivot, swing), WithinAbs (0.5, 1.0e-12));
    }

    // Full swing puts it exactly on the triplet.
    CHECK_THAT (swungBeatPhase (2.0 / 3.0, 1.0), WithinAbs (0.5, 1.0e-12));
}

TEST_CASE ("Swing is continuous across the pivot", "[clock][swing]")
{
    constexpr double swing = 0.18;
    const auto pivot = 0.5 + swing / 6.0;
    const auto epsilon = 1.0e-7;

    CHECK_THAT (swungBeatPhase (pivot - epsilon, swing),
                WithinAbs (swungBeatPhase (pivot + epsilon, swing), 1.0e-5));
}

TEST_CASE ("The bar clock latches immediately when playback starts mid bar", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);

    FakePlayHead head;

    // Bar 3, beat 2.5 in 4/4 is ppq 9.5. Nothing has to run up first.
    const auto info = blockAt (clock, head, 9.5, 120.0, 64);

    CHECK_FALSE (info.usingFallback);
    CHECK_THAT (info.ppqAtBlockStart, WithinAbs (9.5, 1.0e-12));
    CHECK_THAT (info.barPhaseAt (0), WithinAbs (1.5 / 4.0, 1.0e-12));

    // And on the very first block, not after a few.
    Clock second;
    second.prepare (48000.0);
    const auto immediate = blockAt (second, head, 9.5, 120.0, 64);
    CHECK_THAT (immediate.barPhaseAt (0), WithinAbs (info.barPhaseAt (0), 1.0e-15));
}

TEST_CASE ("Phase does not depend on the block size", "[clock]")
{
    // Walk the same stretch of song with two block sizes and compare the phase at identical positions.
    // This checks CLAUDE.md's "nothing may depend on the block size"; the separate authority test above is
    // what distinguishes deriving the position from counting it.
    const auto walk = [] (int blockSize)
    {
        Clock clock;
        clock.prepare (48000.0);
        FakePlayHead head;

        std::vector<std::pair<double, double>> samples;
        double ppq = 0.0;
        const auto ppqPerSample = 120.0 / 60.0 / 48000.0;

        for (int block = 0; block < 4096 / blockSize * 8; ++block)
        {
            const auto info = blockAt (clock, head, ppq, 120.0, blockSize);
            samples.emplace_back (info.ppqAtBlockStart, info.barPhaseAt (0));
            ppq += ppqPerSample * blockSize;
        }

        return samples;
    };

    const auto small = walk (64);
    const auto large = walk (4096);

    // Every position the large blocks visited is also visited by the small ones, with the same phase.
    for (const auto& [ppq, phase] : large)
    {
        bool found = false;

        for (const auto& [otherPpq, otherPhase] : small)
            if (std::abs (otherPpq - ppq) < 1.0e-9)
            {
                CHECK_THAT (otherPhase, WithinAbs (phase, 1.0e-12));
                found = true;
                break;
            }

        REQUIRE (found);
    }
}

TEST_CASE ("The host position is the authority, not our own counting", "[clock]")
{
    // This is the design decision from the notes, stated as a test: whatever the clock believes about
    // elapsed time, the position the host reports wins. A clock that integrated its own counter would
    // ignore the correction below and stay wrong for ever.
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    blockAt (clock, head, 0.0, 120.0, 512);

    // The host now reports a position that no local integration would have produced - what happens after
    // a tempo automation edit, or when a host corrects its own rounding.
    const auto corrected = blockAt (clock, head, 3.0, 120.0, 512);

    CHECK_THAT (corrected.ppqAtBlockStart, WithinAbs (3.0, 1.0e-12));
    CHECK_THAT (corrected.barPhaseAt (0), WithinAbs (3.0 / 4.0, 1.0e-12));
}

TEST_CASE ("A tempo ramp inside a bar does not accumulate drift", "[clock]")
{
    // FL can automate the tempo per tick, so the true position is the integral of a changing tempo while
    // each block only sees one value. Feeding the exact integral makes a per-block accumulator drift: it
    // uses the tempo at the block start for the whole block and falls behind a rising ramp.
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    constexpr int numBlocks = 200;
    constexpr int blockSamples = 4096;
    constexpr double sampleRate = 48000.0;
    constexpr double startBpm = 120.0, endBpm = 300.0;
    const auto blockSeconds = blockSamples / sampleRate;

    double truePpq = 0.0;

    for (int block = 0; block < numBlocks; ++block)
    {
        const auto bpmAtStart = startBpm + (endBpm - startBpm) * block / numBlocks;
        const auto bpmAtEnd = startBpm + (endBpm - startBpm) * (block + 1) / numBlocks;

        const auto info = blockAt (clock, head, truePpq, bpmAtStart, blockSamples);

        const auto barLength = info.barLengthInQuarters();
        const auto expected = std::fmod (truePpq, barLength) / barLength;

        // **Compared on the circle, not on the line.** A bar phase is cyclic: 1 - 1e-13 and 0 are the same
        // position, and a straight subtraction calls them a whole bar apart. The test sat on that knife
        // edge - one of the two hundred blocks lands exactly on a bar line - and passed only as long as
        // the arithmetic happened to land on the positive side of it. It says now what it means.
        const auto delta = std::abs (info.barPhaseAt (0) - expected);
        const auto circular = juce::jmin (delta, 1.0 - delta);

        INFO ("block " << block << ": " << info.barPhaseAt (0) << " against " << expected);
        REQUIRE_THAT (circular, WithinAbs (0.0, 1.0e-12));

        // Exact integral over the block for a linear ramp: the average tempo.
        truePpq += (bpmAtStart + bpmAtEnd) * 0.5 / 60.0 * blockSeconds;
    }

    // The ramp really did diverge from what a block-start accumulator would have counted, otherwise the
    // test above would prove nothing.
    double accumulated = 0.0;

    for (int block = 0; block < numBlocks; ++block)
        accumulated += (startBpm + (endBpm - startBpm) * block / numBlocks) / 60.0 * blockSeconds;

    INFO ("true " << truePpq << " vs accumulated " << accumulated);
    REQUIRE (std::abs (truePpq - accumulated) > 0.1);
}

TEST_CASE ("A loop jump is followed in the same block", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    blockAt (clock, head, 31.5, 120.0, 256);
    const auto afterJump = blockAt (clock, head, 0.0, 120.0, 256);

    CHECK_THAT (afterJump.barPhaseAt (0), WithinAbs (0.0, 1.0e-12));
    CHECK_FALSE (afterJump.usingFallback);
}

TEST_CASE ("Cycle phase follows the note length", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    const auto info = blockAt (clock, head, 2.0, 120.0, 64);

    CHECK_THAT (info.cyclePhaseAt (0, 1.0), WithinAbs (0.0, 1.0e-12));    // 1/4 cycle, on the beat
    CHECK_THAT (info.cyclePhaseAt (0, 4.0), WithinAbs (0.5, 1.0e-12));    // 1/1 cycle, halfway through
    CHECK_THAT (info.cyclePhaseAt (0, 0.5), WithinAbs (0.0, 1.0e-12));    // 1/8 cycle

    // A phase offset shifts by whole cycles.
    CHECK_THAT (info.cyclePhaseAt (0, 4.0, 0.25), WithinAbs (0.75, 1.0e-12));
}

TEST_CASE ("Bar length follows the time signature", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    head.set (0.0, 120.0, true, 6, 8);
    const auto info = clock.processBlock (&head, 64, 0.0);

    CHECK_THAT (info.barLengthInQuarters(), WithinAbs (3.0, 1.0e-12));
}

TEST_CASE ("The fallback clock runs when the transport is stopped", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    // Learn the tempo while playing, then stop.
    blockAt (clock, head, 0.0, 140.0, 512);

    head.set (0.0, 140.0, false);
    const auto first = clock.processBlock (&head, 512, 0.0);
    const auto second = clock.processBlock (&head, 512, 0.0);

    CHECK (first.usingFallback);
    CHECK (second.usingFallback);
    CHECK_THAT (first.bpm, WithinAbs (140.0, 1.0e-12));

    // It advances at the learned tempo.
    const auto expectedStep = 140.0 / 60.0 / 48000.0 * 512;
    CHECK_THAT (second.ppqAtBlockStart - first.ppqAtBlockStart, WithinAbs (expectedStep, 1.0e-9));

    clock.reset();
    head.set (0.0, 140.0, false);
    CHECK_THAT (clock.processBlock (&head, 512, 0.0).ppqAtBlockStart, WithinAbs (0.0, 1.0e-12));
}

TEST_CASE ("The clock survives a host that provides nothing", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);

    SECTION ("no play head at all")
    {
        const auto info = clock.processBlock (nullptr, 256, 0.0);
        CHECK (info.usingFallback);
        CHECK (std::isfinite (info.ppqAtBlockStart));
        CHECK (std::isfinite (info.barPhaseAt (0)));
    }

    SECTION ("play head that returns nothing")
    {
        FakePlayHead head;
        head.provides = false;
        const auto info = clock.processBlock (&head, 256, 0.0);
        CHECK (info.usingFallback);
        CHECK_THAT (info.bpm, WithinAbs (120.0, 1.0e-12));
    }
}

TEST_CASE ("Nonsense from the host cannot produce NaN", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    for (auto bpm : { 0.0, -120.0, 1.0e9 })
        for (auto numerator : { 0, -4, 4 })
        {
            head.set (4.0, bpm, true, numerator, 0);
            const auto info = clock.processBlock (&head, 256, 0.5);

            INFO ("bpm " << bpm << " numerator " << numerator);
            REQUIRE (std::isfinite (info.bpm));
            REQUIRE (info.bpm > 0.0);
            REQUIRE (std::isfinite (info.barLengthInQuarters()));
            REQUIRE (info.barLengthInQuarters() > 0.0);
            REQUIRE (std::isfinite (info.barPhaseAt (0)));
            REQUIRE (std::isfinite (info.cyclePhaseAt (0, 0.0)));    // zero cycle must not divide by zero
        }
}

TEST_CASE ("Negative song positions give a positive phase", "[clock]")
{
    // Hosts report negative ppq during a count-in.
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    const auto info = blockAt (clock, head, -1.5, 120.0, 64);

    CHECK (info.barPhaseAt (0) >= 0.0);
    CHECK (info.barPhaseAt (0) < 1.0);
    CHECK_THAT (info.barPhaseAt (0), WithinAbs (2.5 / 4.0, 1.0e-12));
}

TEST_CASE ("The sample index advances by exactly the block size", "[clock]")
{
    Clock clock;
    clock.prepare (48000.0);
    FakePlayHead head;

    head.set (0.0, 120.0, false);
    const auto first = clock.processBlock (&head, 512, 0.0);
    const auto second = clock.processBlock (&head, 512, 0.0);

    CHECK (second.sampleIndexAtBlockStart - first.sampleIndexAtBlockStart == 512);
    CHECK (first.sampleIndexAt (100) - first.sampleIndexAtBlockStart == 100);
}
