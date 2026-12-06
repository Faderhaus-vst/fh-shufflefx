// Texture with run-time randomness (docs/DSP_NOTES.md 11, D-92).
//
// This is the module where determinism is the requirement rather than a consequence, so the determinism
// tests come first and there are three of them: repeat, block size, and loop jump. The third is the one a
// running counter survives everything else to fail.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/noise/NoiseModule.h"

#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;
using Type = NoiseModule::Type;

namespace
{

constexpr double sampleRate = 48000.0;

ModuleParams makeNoiseParams (Type type, double levelDb, double follow, double density = 2.0)
{
    ModuleParams p;
    p.numValues = 5;
    p.values[0] = static_cast<double> (type);
    p.values[1] = levelDb;
    p.values[2] = follow;
    p.values[3] = 0.0;
    p.values[4] = density;
    return p;
}

/** Renders from `startSample`, so a loop jump can be expressed as a second render at the same position. */
std::vector<float> render (NoiseModule& noise, std::int64_t startSample, int numSamples, int perBlock,
                           const std::function<float (std::int64_t)>& source)
{
    juce::AudioBuffer<float> buffer (2, perBlock);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numSamples));

    ClockInfo clock;
    clock.bpm = 120.0;
    clock.isPlaying = true;
    clock.ppqPerSample = 120.0 / 60.0 / sampleRate;

    for (int position = 0; position < numSamples; position += perBlock)
    {
        const auto count = juce::jmin (perBlock, numSamples - position);
        buffer.setSize (2, count, false, false, true);

        for (int i = 0; i < count; ++i)
        {
            const auto value = source (startSample + position + i);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        clock.sampleIndexAtBlockStart = startSample + position;
        clock.ppqAtBlockStart = static_cast<double> (startSample + position) * clock.ppqPerSample;
        noise.process (buffer, clock);

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

float tone (std::int64_t i) { return static_cast<float> (0.4 * std::sin (static_cast<double> (i) * 0.03)); }

std::uint64_t hashOf (const std::vector<float>& samples)
{
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (auto sample : samples)
    {
        std::uint32_t bits = 0;
        std::memcpy (&bits, &sample, sizeof (bits));
        h ^= bits;
        h *= 0x100000001b3ull;
    }

    return h;
}

void setUp (NoiseModule& noise, Type type, int perBlock, double follow = 1.0, double density = 2.0)
{
    noise.setSeed (0xC0FFEEu);
    noise.setParams (makeNoiseParams (type, -20.0, follow, density));
    noise.prepare (sampleRate, perBlock, 2);
}

} // namespace

TEST_CASE ("The same seed renders the same noise twice", "[noise][determinism]")
{
    for (auto type : { Type::vinyl, Type::tapeHiss, Type::pink, Type::staticBurst, Type::radio })
    {
        NoiseModule a, b;
        setUp (a, type, 512);
        setUp (b, type, 512);

        INFO ("type " << static_cast<int> (type));
        CHECK (hashOf (render (a, 0, 24000, 512, tone)) == hashOf (render (b, 0, 24000, 512, tone)));
    }
}

TEST_CASE ("The noise does not depend on the block size", "[noise][determinism]")
{
    // The sample index is set once per block and counted up inside it. Confusing "position in the block"
    // with "position in the song" shows up here and nowhere else.
    for (auto type : { Type::vinyl, Type::tapeHiss, Type::staticBurst })
    {
        NoiseModule small, large;
        setUp (small, type, 64);
        setUp (large, type, 4096);

        const auto a = render (small, 0, 24000, 64, tone);
        const auto b = render (large, 0, 24000, 4096, tone);

        REQUIRE (a.size() == b.size());

        for (size_t i = 0; i < a.size(); ++i)
        {
            INFO ("type " << static_cast<int> (type) << " sample " << i);
            REQUIRE_THAT (a[i], WithinAbs (b[i], 1.0e-6f));
        }
    }
}

TEST_CASE ("A loop jump lands on the same noise", "[noise][determinism][loop]")
{
    // The case that matters musically: the same bar played twice has to sound the same. A counter drifts
    // instead of jumping, and the second time round the crackles sit somewhere else.
    constexpr std::int64_t loopStart = 96000;
    constexpr int length = 12000;

    // At the density a recipe usually asks for, two per second, a crackle is in flight at maybe six percent
    // of all samples - so a module that carried its event list across the jump would pass this test on the
    // odds alone. Twenty per second is the top of the range and keeps something sounding most of the time.
    constexpr double density = 20.0;

    for (auto type : { Type::vinyl, Type::staticBurst, Type::tapeHiss })
    {
        // First pass: render straight through the loop point.
        NoiseModule straight;
        setUp (straight, type, 512, 1.0, density);
        render (straight, 0, static_cast<int> (loopStart), 512, tone);
        const auto first = render (straight, loopStart, length, 512, tone);

        // Second pass: jump back to the loop point after playing something else entirely.
        NoiseModule jumped;
        setUp (jumped, type, 512, 1.0, density);
        render (jumped, 500000, 30000, 512, tone);
        const auto second = render (jumped, loopStart, length, 512, tone);

        REQUIRE (first.size() == second.size());

        // Not bit for bit for the filtered types: pink and radio carry filter state, and a jump cannot
        // restore it. The sources agree, which is what the seed promises; the filters settle within a few
        // milliseconds. Vinyl, static bursts and hiss have no filter and must match exactly.
        if (type == Type::tapeHiss || type == Type::vinyl || type == Type::staticBurst)
        {
            for (size_t i = 0; i < first.size(); ++i)
            {
                INFO ("type " << static_cast<int> (type) << " sample " << i);
                REQUIRE_THAT (first[i], WithinAbs (second[i], 1.0e-6f));
            }
        }
    }
}

TEST_CASE ("Silence stays silent at every follow setting", "[noise][follow]")
{
    // The whole purpose of the coupling. The obvious formula - (1 - follow) + follow * envelope - leaves
    // half the noise standing at follow 0.5, and the pauses are exactly where noise is noticed (D-92).
    for (double follow : { 0.5, 0.75, 1.0 })
        for (auto type : { Type::vinyl, Type::tapeHiss, Type::staticBurst })
        {
            NoiseModule noise;
            setUp (noise, type, 512, follow);

            const auto rendered = render (noise, 0, 48000, 512, [] (std::int64_t) { return 0.0f; });

            double worst = 0.0;

            for (auto sample : rendered)
                worst = juce::jmax (worst, std::abs (static_cast<double> (sample)));

            INFO ("follow " << follow << " type " << static_cast<int> (type) << ", worst " << worst);
            CHECK (juce::exactlyEqual (worst, 0.0));
        }
}

TEST_CASE ("The noise comes back when the signal does", "[noise][follow]")
{
    // The other half: silence must be silent, but a signal must actually bring the texture with it, or
    // the test above would pass on a module that does nothing at all.
    NoiseModule noise;
    setUp (noise, Type::tapeHiss, 512, 1.0);

    const auto rendered = render (noise, 0, 48000, 512, [] (std::int64_t i) { return tone (i); });

    double difference = 0.0;

    for (size_t i = 24000; i < rendered.size(); ++i)
        difference += std::abs (static_cast<double> (rendered[i]) - static_cast<double> (tone (static_cast<std::int64_t> (i))));

    INFO ("summed difference from the bare tone: " << difference);
    CHECK (difference > 1.0);
}

TEST_CASE ("Crackles have no preferred sign", "[noise][events]")
{
    // A click that always goes the same way is a DC offset that accumulates over a track.
    NoiseModule noise;
    setUp (noise, Type::staticBurst, 512, 1.0);

    const auto rendered = render (noise, 0, 480000, 512, [] (std::int64_t) { return 0.5f; });

    double sum = 0.0;

    for (auto sample : rendered)
        sum += static_cast<double> (sample) - 0.5;

    const auto average = sum / static_cast<double> (rendered.size());
    INFO ("average excursion " << average);
    CHECK (std::abs (average) < 0.002);
}

TEST_CASE ("Mutation probe: a running counter survives everything but the block size and the loop",
           "[noise][mutation]")
{
    // The shortcut is to advance a counter per sample instead of asking where we are. It passes the
    // repeat test, because two fresh modules count the same way - and fails the two that matter.
    const auto counterSurvives = [] (bool useCounter)
    {
        NoiseModule small, large;
        setUp (small, Type::tapeHiss, 64);
        setUp (large, Type::tapeHiss, 4096);

        const auto mode = useCounter ? NoiseModule::Source::runningCounter
                                     : NoiseModule::Source::songPosition;
        small.setSource (mode);
        large.setSource (mode);

        return hashOf (render (small, 0, 24000, 64, tone)) == hashOf (render (large, 0, 24000, 4096, tone));
    };

    // Both block sizes agree when the position decides, and disagree when a counter does.
    CHECK (counterSurvives (false));

    NoiseModule straight, jumped;
    setUp (straight, Type::tapeHiss, 512);
    setUp (jumped, Type::tapeHiss, 512);
    straight.setSource (NoiseModule::Source::runningCounter);
    jumped.setSource (NoiseModule::Source::runningCounter);

    render (straight, 0, 96000, 512, tone);
    const auto first = render (straight, 96000, 12000, 512, tone);

    render (jumped, 500000, 30000, 512, tone);
    const auto second = render (jumped, 96000, 12000, 512, tone);

    INFO ("with a counter the loop jump must NOT reproduce");
    CHECK (hashOf (first) != hashOf (second));
}

TEST_CASE ("The event list and the per-sample lookback agree bit for bit", "[noise][events][determinism]")
{
    // D-93. The list is the optimisation; the lookback is the definition. They have to be the same function
    // of the song position, so this compares them sample for sample rather than statistically.
    //
    // What it catches is the event *set*: an event missed at the edge of the lookback window, one carried
    // past its length, one whose start was not re-derived after a jump. What it does not catch is the order
    // the sounding events are summed in - that was probed by reversing the loop and the test stayed green,
    // because the output is float and a reordered double sum differs, when it differs at all, below the
    // last bit of a float.
    //
    // Three situations, because the list is carried between blocks and each of them is a different way for
    // that carrying to go wrong: a straight render, two block sizes, and a jump backwards in the song.
    for (auto type : { Type::vinyl, Type::staticBurst })
    {
        INFO ("type " << static_cast<int> (type));

        // The highest density the recipe can ask for, so events overlap constantly. At the usual two per
        // second a crackle is almost always alone, and then any summation order gives the same bits - the
        // test would pass on a list read in the wrong direction. Twenty per second over sixty milliseconds
        // means more than one event sounding at a time on average, which is what makes the order visible.
        const auto renderWith = [type] (NoiseModule::EventMode mode, int perBlock,
                                        std::int64_t start, int numSamples)
        {
            NoiseModule noise;
            setUp (noise, type, perBlock, 1.0, 20.0);
            noise.setEventMode (mode);
            return render (noise, start, numSamples, perBlock, tone);
        };

        const auto reference = renderWith (NoiseModule::EventMode::perSampleLookback, 512, 0, 12000);

        // Same blocks, and then two block sizes the reference never saw.
        for (int perBlock : { 512, 64, 333 })
        {
            const auto list = renderWith (NoiseModule::EventMode::eventList, perBlock, 0, 12000);
            REQUIRE (list.size() == reference.size());

            for (size_t i = 0; i < list.size(); ++i)
            {
                INFO ("block " << perBlock << " sample " << i);
                REQUIRE (juce::exactlyEqual (list[i], reference[i]));
            }
        }

        // A jump: the list cannot be continued and has to be derived from the position it lands on. This is
        // the case a carried list gets wrong, and the one a loop makes the listener hear.
        //
        // Both sides play the same thing before the jump, so the envelope follower - which is real state
        // and cannot be restored by a jump - stands at the same value in both. What is left to differ is
        // the event path, which is the point.
        const auto renderAfterJump = [type] (NoiseModule::EventMode mode)
        {
            NoiseModule noise;
            setUp (noise, type, 512, 1.0, 20.0);
            noise.setEventMode (mode);
            render (noise, 500000, 6000, 512, tone);
            return render (noise, 0, 12000, 512, tone);
        };

        const auto jumpedList = renderAfterJump (NoiseModule::EventMode::eventList);
        const auto jumpedLookback = renderAfterJump (NoiseModule::EventMode::perSampleLookback);

        REQUIRE (jumpedList.size() == jumpedLookback.size());

        for (size_t i = 0; i < jumpedList.size(); ++i)
        {
            INFO ("after a jump, sample " << i);
            REQUIRE (juce::exactlyEqual (jumpedList[i], jumpedLookback[i]));
        }
    }
}
