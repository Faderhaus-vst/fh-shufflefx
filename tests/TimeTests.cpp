// Slot effects on a two bar ring buffer (docs/DSP_NOTES.md 15, DESIGN.md 5.2 Time, D-15, D-105).
//
// The two things this module promises that nothing else does: it reads real past audio, and it must
// survive a loop jump into a position it has already played while refusing one it has not. Both are
// checked here, and both have a probe that must break them.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "dsp/time/TimeModule.h"

#include <cmath>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr double bpm = 120.0;
constexpr int block = 128;

/** A quarter at 120 bpm is half a second, so a 4/4 bar is two seconds. */
constexpr double quarterSamples = rate * 60.0 / bpm;
constexpr double barSamples = 4.0 * quarterSamples;

TimeModule::Slot repeatSlot (double startBeat = 3.0, double grainQuarters = 0.5)
{
    TimeModule::Slot slot;
    slot.mode = TimeMode::repeat;
    slot.startInQuarters = startBeat - 1.0;
    slot.endInQuarters = 4.0;
    slot.grainInQuarters = grainQuarters;
    slot.every = 1;
    slot.smoothSeconds = 0.002;
    slot.active = true;
    return slot;
}

/** A distinct value per sample, so any read from the wrong place is visible rather than plausible. */
float ramp (std::int64_t index)
{
    return static_cast<float> (std::sin (static_cast<double> (index) * 0.017) * 0.4);
}

/** Renders from `startSample`, so a loop jump is a second call at an earlier position. */
std::vector<float> render (TimeModule& time, std::int64_t startSample, int numSamples)
{
    juce::AudioBuffer<float> buffer (2, block);
    std::vector<float> out;

    ClockInfo clock;
    clock.bpm = bpm;
    clock.isPlaying = true;
    clock.ppqPerSample = bpm / 60.0 / rate;
    clock.timeSigNumerator = 4;
    clock.timeSigDenominator = 4;

    for (int position = 0; position < numSamples; position += block)
    {
        const auto count = juce::jmin (block, numSamples - position);
        buffer.setSize (2, count, false, false, true);

        for (int i = 0; i < count; ++i)
        {
            const auto value = ramp (startSample + position + i);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        clock.sampleIndexAtBlockStart = startSample + position;
        clock.ppqAtBlockStart = static_cast<double> (startSample + position) * clock.ppqPerSample;
        time.process (buffer, clock);

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

void setUp (TimeModule& time, const TimeModule::Slot& slot)
{
    time.prepare (rate, block, 2);
    time.setSlots (&slot, 1);
}

/** How far the output is from the untouched input over a window, relative to the input's own energy. */
double departure (const std::vector<float>& out, std::int64_t startSample, size_t from, size_t to)
{
    double difference = 0.0, energy = 0.0;

    for (auto i = from; i < juce::jmin (to, out.size()); ++i)
    {
        const auto dry = static_cast<double> (ramp (startSample + static_cast<std::int64_t> (i)));
        const auto d = static_cast<double> (out[i]) - dry;
        difference += d * d;
        energy += dry * dry;
    }

    return std::sqrt (difference / juce::jmax (1.0e-20, energy));
}

} // namespace

TEST_CASE ("Outside its slots the module is the input, to the bit", "[time]")
{
    // Everything else rests on this: a module that is not exactly transparent where it does nothing has no
    // neutral position, and every level figure in the project would be standing on it.
    TimeModule time;
    setUp (time, repeatSlot());
    const auto out = render (time, 0, static_cast<int> (2.0 * barSamples));

    // Up to beat 3 of the first bar, which is the first two quarters.
    for (size_t i = 0; i < static_cast<size_t> (2.0 * quarterSamples); ++i)
    {
        INFO ("sample " << i);
        REQUIRE (juce::exactlyEqual (out[i], ramp (static_cast<std::int64_t> (i))));
    }
}

TEST_CASE ("A repeat plays the grain before the slot, not after it", "[time]")
{
    // The gap that was missing from DESIGN entirely (D-105, gap 2). Material from the slot position
    // onwards is the future; what a repeat loops is what just played.
    TimeModule time;
    setUp (time, repeatSlot (3.0, 0.5));
    const auto out = render (time, 0, static_cast<int> (barSamples));

    const auto slotStart = static_cast<std::int64_t> (std::llround (2.0 * quarterSamples));
    const auto grain = static_cast<std::int64_t> (std::llround (0.5 * quarterSamples));

    // Well inside the slot and past the entry fade, the output has to be the grain from before it.
    for (std::int64_t offset = grain + 200; offset < 2 * grain - 200; ++offset)
    {
        const auto expected = ramp (slotStart - grain + (offset % grain));
        INFO ("offset " << offset << " into the slot");
        REQUIRE (std::abs (out[static_cast<size_t> (slotStart + offset)] - expected) < 0.02f);
    }
}

TEST_CASE ("The second pass through a loop repeats what the first could not", "[time][loop]")
{
    // The case the timestamps exist for. Jumping straight to the slot means the grain before it was never
    // played, so the slot has to let the input through. Playing the bar first and then jumping back finds
    // the material of the previous pass, and the slot engages.
    const auto slot = repeatSlot (3.0, 0.5);
    const auto slotStart = static_cast<std::int64_t> (std::llround (2.0 * quarterSamples));
    const auto window = static_cast<int> (1.5 * quarterSamples);

    TimeModule cold;
    setUp (cold, slot);
    const auto first = render (cold, slotStart, window);

    INFO ("a cold jump into the slot must pass the input through");
    CHECK (departure (first, slotStart, 0, first.size()) < 0.01);

    TimeModule warm;
    setUp (warm, slot);
    render (warm, 0, static_cast<int> (barSamples));          // play the bar once
    const auto second = render (warm, slotStart, window);

    INFO ("after the bar has been played once, the slot engages");
    CHECK (departure (second, slotStart, 0, second.size()) > 0.2);
}

TEST_CASE ("Mutation probe: the read pointer at the slot position plays the wrong grain", "[time][mutation]")
{
    // Asked for by name, and the outcome is not the one that was predicted - which is worth writing down.
    //
    // The expectation was silence or foreign material: put the pointer at the slot position instead of one
    // grain before it, and it should ask for audio that does not exist. It does not. By the time the first
    // repetition wraps, the slot's *own* opening has been played and sits in the ring, so the module
    // cheerfully repeats that instead. It sounds different, it is wrong, and it is not silent.
    //
    // So the probe is held against the thing that actually pins gap 2: the sample-exact comparison in "A
    // repeat plays the grain before the slot". With the probe on, that comparison has to fail.
    const auto slot = repeatSlot (3.0, 0.5);
    const auto slotStart = static_cast<std::int64_t> (std::llround (2.0 * quarterSamples));
    const auto grain = static_cast<std::int64_t> (std::llround (0.5 * quarterSamples));

    TimeModule probed;
    setUp (probed, slot);
    probed.setProbe (TimeModule::Probe::atSlotPosition);
    const auto out = render (probed, 0, static_cast<int> (barSamples));

    auto worst = 0.0f;

    for (std::int64_t offset = grain + 200; offset < 2 * grain - 200; ++offset)
    {
        const auto expected = ramp (slotStart - grain + (offset % grain));
        worst = juce::jmax (worst, std::abs (out[static_cast<size_t> (slotStart + offset)] - expected));
    }

    INFO ("largest departure from the grain before the slot: " << worst << " (correct is under 0.02)");
    CHECK (worst > 0.02f);
}

TEST_CASE ("Mutation probe: stamps that always agree hand out material that was never played",
           "[time][mutation][loop]")
{
    // The second probe asked for. With every granule reported as written, a cold jump into the slot reads
    // whatever the ring happens to hold - which is silence here, and therefore audible as the input being
    // replaced by nothing. A test that does not notice this is not testing the timestamps.
    const auto slot = repeatSlot (3.0, 0.5);
    const auto slotStart = static_cast<std::int64_t> (std::llround (2.0 * quarterSamples));
    const auto window = static_cast<int> (1.0 * quarterSamples);

    TimeModule honest;
    setUp (honest, slot);
    const auto refused = render (honest, slotStart, window);

    TimeModule lying;
    setUp (lying, slot);
    lying.setProbe (TimeModule::Probe::stampsAlwaysValid);
    const auto served = render (lying, slotStart, window);

    INFO ("with honest stamps the cold jump departs by " << departure (refused, slotStart, 0, refused.size())
          << ", with lying ones by " << departure (served, slotStart, 0, served.size()));

    CHECK (departure (refused, slotStart, 0, refused.size()) < 0.01);
    CHECK (departure (served, slotStart, 0, served.size()) > 0.2);
}

TEST_CASE ("A tape stop ends in silence, not in a held sample", "[time]")
{
    // D-105, gap 5. A held value is a DC offset: it clicks at the slot end and it moves the autogain.
    TimeModule::Slot slot;
    slot.mode = TimeMode::tapeStop;
    slot.startInQuarters = 2.0;          // beat 3
    slot.endInQuarters = 4.0;
    slot.grainInQuarters = 1.0;
    slot.every = 1;
    slot.speed = 0.5;                    // brake over half the slot
    slot.smoothSeconds = 0.002;
    slot.active = true;

    TimeModule time;
    setUp (time, slot);
    render (time, 0, static_cast<int> (barSamples));         // fill the ring
    const auto out = render (time, static_cast<std::int64_t> (barSamples), static_cast<int> (barSamples));

    // The brake takes half of the two remaining quarters, so it is over one quarter into the slot.
    const auto slotStart = static_cast<size_t> (std::llround (2.0 * quarterSamples));
    const auto afterBrake = slotStart + static_cast<size_t> (std::llround (1.2 * quarterSamples));

    double worst = 0.0;

    for (auto i = afterBrake; i < static_cast<size_t> (std::llround (3.8 * quarterSamples)); ++i)
        worst = juce::jmax (worst, std::abs (static_cast<double> (out[i])));

    INFO ("largest sample after the brake: " << worst);
    CHECK (worst < 1.0e-4);
}

TEST_CASE ("A slot whose position has passed does not play in a bar that started late", "[time][transport]")
{
    // DESIGN 11.3 and docs/DSP_NOTES.md 15.5. It falls out of the design - the slot position comes from the
    // song position and not from a counter - and that is exactly why it needs a test: otherwise it is a
    // claim about a design somebody may later change.
    const auto slot = repeatSlot (3.0, 0.5);

    // Start a quarter after the slot has already been and gone, and play to the end of the bar.
    const auto startLate = static_cast<std::int64_t> (std::llround (3.5 * quarterSamples));
    const auto window = static_cast<int> (0.4 * quarterSamples);

    TimeModule late;
    setUp (late, slot);
    const auto out = render (late, startLate, window);

    INFO ("a bar entered after the slot must not retro-fire it");
    CHECK (departure (out, startLate, 0, out.size()) < 0.01);
}

TEST_CASE ("A stopped transport leaves the signal alone", "[time][transport]")
{
    // The module needs the real song position; on the fallback clock it goes quiet (D-29.2).
    const auto slot = repeatSlot (3.0, 0.5);

    TimeModule time;
    setUp (time, slot);

    juce::AudioBuffer<float> buffer (2, block);
    ClockInfo clock;
    clock.bpm = bpm;
    clock.ppqPerSample = bpm / 60.0 / rate;
    clock.isPlaying = false;
    clock.usingFallback = true;

    const auto slotStart = static_cast<std::int64_t> (std::llround (2.0 * quarterSamples));

    for (int pass = 0; pass < 8; ++pass)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto value = ramp (slotStart + pass * block + i);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        clock.sampleIndexAtBlockStart = slotStart + pass * block;
        clock.ppqAtBlockStart = static_cast<double> (clock.sampleIndexAtBlockStart) * clock.ppqPerSample;
        time.process (buffer, clock);

        for (int i = 0; i < block; ++i)
        {
            INFO ("pass " << pass << " sample " << i);
            REQUIRE (juce::exactlyEqual (buffer.getReadPointer (0)[i],
                                         ramp (slotStart + pass * block + i)));
        }
    }
}
