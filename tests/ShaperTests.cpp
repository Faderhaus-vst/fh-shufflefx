// A shaper on every module (D-127, docs/DSP_NOTES.md 17).
//
// The five claims from 17.9, in the order they matter. The first one is the one that carries the whole
// design: **at depth zero the curve is not merely quiet, it is absent** - because "the shape is always
// there and waits" is only true if waiting costs nothing.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/OverrideRules.h"
#include "core/Seed.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include "dsp/noise/NoiseModule.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void setPositionInSamples (std::int64_t sample)
    {
        const auto seconds = static_cast<double> (sample) / rate;
        position.setBpm (120.0);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * 2.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

    PositionInfo position;
};

std::vector<float> render (const Recipe& recipe, int numSamples = static_cast<int> (rate) * 2)
{
    ShuffleEngine engine;
    engine.prepare (rate, 256, 2);
    engine.setRecipe (recipe);

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, 256);
    std::vector<float> out;

    for (int written = 0; written < numSamples; written += 256)
    {
        for (int i = 0; i < 256; ++i)
        {
            const auto value = testsignal::drumLoop (written + i, rate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        playHead.setPositionInSamples (written);
        engine.process (buffer, &playHead, {});

        for (int i = 0; i < 256; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

/** A recipe with one module and Glue, and that module's shaper set by hand. `depth` is a real value, not
    an index, so it can be zero - the generator's range starts at 0.15 and a user's edit range does not. */
Recipe shaped (ModuleId module, shapes::Shape shape, double depth, int rateIndex = 1, bool seedValues = false)
{
    auto recipe = RecipeGenerator::generate (0x5EED1234u);

    for (int i = 0; i < numEffectModules; ++i)
        recipe.modules[i].active = (static_cast<ModuleId> (i) == module);

    // With `seedValues` the module gets the seed's own values whether or not its chain drew it (D-143 made
    // that depend on the archetype); without, it keeps what the recipe has, all-zero indices if not drawn.
    if (seedValues)
        RecipeGenerator::drawModule (recipe, 0x5EED1234u, module);

    recipe.modules[static_cast<int> (ModuleId::glue)].active = true;
    recipe.orderLength = 0;
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (module);
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);

    const auto base = shaperBaseIndex (module);
    auto& target = recipe.modules[static_cast<int> (module)];

    target.params[base + static_cast<int> (ShaperParam::shape)] = static_cast<std::uint16_t> (shape);
    target.params[base + static_cast<int> (ShaperParam::rate)] = static_cast<std::uint16_t> (rateIndex);
    target.params[base + static_cast<int> (ShaperParam::phase)] = 0;

    // The depth goes in as an edit, which is how a user reaches a value the generator cannot roll.
    target.hasEdit[base + static_cast<int> (ShaperParam::depth)] = true;
    target.edited[base + static_cast<int> (ShaperParam::depth)] = depth;

    return recipe;
}

const ModuleId carriers[] =
{
    ModuleId::character, ModuleId::distortion, ModuleId::noise,
    ModuleId::modulation, ModuleId::delay, ModuleId::reverb, ModuleId::pitch
};

} // namespace

TEST_CASE ("At depth zero the curve is absent, not quiet", "[shaper]")
{
    // **The claim point B rests on.** The fields sit in every panel whether or not the seed rolled a
    // depth, and that is only honest if a shape nobody asked for cannot be heard. Two different shapes at
    // depth zero have to give the same samples - bit for bit, not nearly.
    for (auto module : carriers)
    {
        const auto pulse = render (shaped (module, shapes::Shape::pulse, 0.0));
        const auto sine = render (shaped (module, shapes::Shape::sine, 0.0));

        REQUIRE (pulse.size() == sine.size());

        auto differing = 0;

        for (size_t i = 0; i < pulse.size(); ++i)
            differing += juce::exactlyEqual (pulse[i], sine[i]) ? 0 : 1;

        INFO (info (module).id << ": " << differing << " samples differ between two shapes at depth 0");
        CHECK (differing == 0);
    }
}

TEST_CASE ("At depth above zero the curve is heard", "[shaper]")
{
    // The other half, and the reason the first one is not vacuous: the same comparison at a real depth has
    // to come out different, or the test above would pass on a shaper that never runs at all.
    for (auto module : carriers)
    {
        const auto pulse = render (shaped (module, shapes::Shape::pulse, 0.6));
        const auto sine = render (shaped (module, shapes::Shape::sine, 0.6));

        auto differing = 0;

        for (size_t i = 0; i < pulse.size(); ++i)
            differing += juce::exactlyEqual (pulse[i], sine[i]) ? 0 : 1;

        INFO (info (module).id << ": " << differing << " of " << pulse.size() << " samples differ");
        CHECK (differing > static_cast<int> (pulse.size()) / 20);
    }
}

TEST_CASE ("The curve sits on the beat", "[shaper]")
{
    // A curve that runs but is not locked to the bar is a tremolo, not a shaper. Measured on what the curve
    // itself adds - the render with the curve minus the render without it - relative to the signal at the
    // same place, folded over the cycle. At 120 bpm a 1/8 cycle is 12000 samples: folded there, a synced
    // curve shows its shape. Folded over two thirds of it (8000), every bin sees three phases a third of a
    // cycle apart, and a sine averages out flat. The drum loop repeats every 24000 samples, which both
    // lengths divide, so its own pattern cannot tell them apart - only the curve can.
    //
    // (Until D-142 this compared the envelope's self-correlation one cycle and two thirds of a cycle later.
    // That also measured the drum loop and the delay's echoes, and flipped when the seed's delay values
    // moved with the new chain around them.)
    const auto withCurve = render (shaped (ModuleId::delay, shapes::Shape::sine, 0.8, 1, true), 48000 * 4);
    const auto without = render (shaped (ModuleId::delay, shapes::Shape::sine, 0.0, 1, true), 48000 * 4);
    REQUIRE (withCurve.size() == without.size());

    const auto spreadWhenFoldedAt = [&] (int period)
    {
        constexpr int bins = 16;
        double added[bins] = {}, signal[bins] = {};

        for (size_t i = 48000; i < withCurve.size(); ++i)      // past the first second
        {
            const auto bin = static_cast<int> ((i % static_cast<size_t> (period)) * bins / static_cast<size_t> (period));
            added[bin] += std::abs (static_cast<double> (withCurve[i]) - without[i]);
            signal[bin] += std::abs (static_cast<double> (without[i]));
        }

        double lowest = 1.0e9, highest = 0.0;

        for (int k = 0; k < bins; ++k)
        {
            const auto ratio = added[k] / juce::jmax (1.0e-9, signal[k]);
            lowest = juce::jmin (lowest, ratio);
            highest = juce::jmax (highest, ratio);
        }

        return highest - lowest;
    };

    const auto onCycle = spreadWhenFoldedAt (12000);
    const auto offCycle = spreadWhenFoldedAt (8000);

    INFO ("spread folded over the cycle " << onCycle << ", over two thirds of it " << offCycle);
    // Measured 0.90 against 0.43: the delay's own echoes keep some pattern in the off-cycle fold too.
    CHECK (onCycle > 1.5 * offCycle);
    CHECK (onCycle > 0.5);
}

TEST_CASE ("A recipe has at most two shaper rates", "[shaper][generator]")
{
    // Rule B (D-127), replacing the per-shaper 70/15/15 of D-38. With eleven shapers the old rule produced
    // three and four rates at once; this one is a sentence and a test rather than a distribution.
    auto twoRates = 0, oneRate = 0;

    // Four hundred seeds spread across the space rather than the golden two hundred: the rule is about
    // every recipe, and a file that is regenerated with the rule would be the rule quoting itself.
    for (int i = 0; i < 400; ++i)
    {
        const auto seedValue = static_cast<std::uint32_t> (i) * 2654435761u;
        const auto recipe = RecipeGenerator::generate (seedValue);

        if (recipe.mode == Mode::chaos)     // Chaos lifts the rule, as it always has
            continue;

        std::set<int> rates;

        for (int m = 0; m < numEffectModules; ++m)
        {
            const auto module = static_cast<ModuleId> (m);

            if (! recipe.isActive (module))
                continue;

            const auto own = module == ModuleId::gate || module == ModuleId::space ? 1
                           : module == ModuleId::filter ? 5
                           : shaperParamIndex (module, ShaperParam::rate);

            if (own >= 0)
                rates.insert (recipe.param (module, own));
        }

        INFO ("seed " << seed::toString (seedValue) << " has " << rates.size() << " shaper rates");
        REQUIRE (rates.size() <= 2);

        twoRates += rates.size() == 2 ? 1 : 0;
        oneRate += rates.size() == 1 ? 1 : 0;
    }

    // And not because every recipe collapsed to one rate, which would satisfy the bound and mean the
    // deviation never happens.
    INFO (oneRate << " recipes on one rate, " << twoRates << " on two");
    CHECK (twoRates > 10);
}

TEST_CASE ("A pulse on a mix does not click", "[shaper]")
{
    // The hardest edge the seven can produce: a square wave on a wet path, at full depth. The bound is set
    // against the same recipe without the curve, in the same run - an absolute step size would depend on
    // the test signal and would have to be looked up rather than reasoned about.
    const auto still = render (shaped (ModuleId::delay, shapes::Shape::pulse, 0.0));
    const auto moving = render (shaped (ModuleId::delay, shapes::Shape::pulse, 1.0));

    const auto largestStep = [] (const std::vector<float>& samples)
    {
        auto largest = 0.0f;

        for (size_t i = 1; i < samples.size(); ++i)
            largest = std::max (largest, std::abs (samples[i] - samples[i - 1]));

        return largest;
    };

    const auto quiet = largestStep (still);
    const auto shapedStep = largestStep (moving);

    INFO ("largest step: " << shapedStep << " with the curve, " << quiet << " without");
    REQUIRE (quiet > 0.0f);
    CHECK (shapedStep < quiet * 3.0f);
}

TEST_CASE ("Modulation ignores its curve while it runs free", "[shaper]")
{
    // D-127: a free rate is in hertz and the shaper in note values, so there is no relation to hear - only
    // two periods beating. The fields stay in the panel and do nothing, which DSP_NOTES 13.1 now lists.
    const auto freeRun = [] (shapes::Shape shape)
    {
        auto recipe = shaped (ModuleId::modulation, shape, 0.8);
        recipe.modules[static_cast<int> (ModuleId::modulation)].params[1] = 1;   // Sync = free
        return render (recipe);
    };

    const auto pulse = freeRun (shapes::Shape::pulse);
    const auto sine = freeRun (shapes::Shape::sine);

    auto differing = 0;

    for (size_t i = 0; i < pulse.size(); ++i)
        differing += juce::exactlyEqual (pulse[i], sine[i]) ? 0 : 1;

    INFO (differing << " samples differ between two shapes while the module runs free");
    CHECK (differing == 0);

    // And the same module, synced, does hear them - or the check above would pass on a dead shaper.
    auto syncedRecipe = shaped (ModuleId::modulation, shapes::Shape::pulse, 0.8);
    syncedRecipe.modules[static_cast<int> (ModuleId::modulation)].params[1] = 0;

    auto other = shaped (ModuleId::modulation, shapes::Shape::sine, 0.8);
    other.modules[static_cast<int> (ModuleId::modulation)].params[1] = 0;

    const auto a = render (syncedRecipe), b = render (other);
    auto syncedDiffering = 0;

    for (size_t i = 0; i < a.size(); ++i)
        syncedDiffering += juce::exactlyEqual (a[i], b[i]) ? 0 : 1;

    INFO (syncedDiffering << " samples differ while it is synced");
    CHECK (syncedDiffering > 0);
}

TEST_CASE ("The curve takes away and never adds", "[shaper]")
{
    // **Stated about the value, not about the output.** The first version of this test compared the
    // energy of the whole render and was wrong twice over: less chorus depth lets the taps sum more
    // coherently and comes out *louder*, and less pitch mix moves towards a dry path that no longer
    // partly cancels. Depth is a claim about the parameter, so that is where it is checked.
    for (double depth : { 0.0, 0.25, 0.5, 1.0 })
        for (int step = 0; step <= 20; ++step)
        {
            const auto curve = step / 20.0;
            const auto value = 0.8;
            const auto result = shapes::applyDepth (value, depth, curve);

            INFO ("depth " << depth << ", curve " << curve << " -> " << result);
            CHECK (result <= value + 1.0e-12);
            CHECK (result >= 0.0);
        }

    // At the top of the curve nothing is taken, whatever the depth - that is what makes a rolled value the
    // ceiling rather than the average.
    for (double depth : { 0.0, 0.5, 1.0 })
        CHECK (shapes::applyDepth (0.8, depth, 1.0) == Catch::Approx (0.8));

    // And Noise, where the obvious implementation gets the direction backwards: its Level is negative
    // decibels, so scaling the dB number towards zero makes it *louder*. Driven directly, without the
    // autogain two modules later answering the change.
    NoiseModule noise;
    noise.prepare (rate, 512, 2);

    const auto noiseEnergy = [&noise] (double depth)
    {
        ModuleParams params;
        params.numValues = paramTable (ModuleId::noise).count;
        params.values[0] = 2.0;      // Pink, a continuous source rather than events
        params.values[1] = -24.0;    // Level, the top of its range
        params.values[2] = 0.5;      // Follow
        params.values[3] = 0.0;      // Tone
        params.values[4] = 1.0;      // Density
        params.values[shaperParamIndex (ModuleId::noise, ShaperParam::depth)] = depth;

        noise.reset();
        noise.shaper.configure (shapes::Shape::sine, 1.0, 1.0, 0.0);
        noise.setParams (params);

        ClockInfo clock;
        clock.bpm = 120.0;
        clock.isPlaying = true;
        clock.ppqPerSample = 120.0 / 60.0 / rate;

        juce::AudioBuffer<float> buffer (2, 512);
        double sum = 0.0;

        for (int block = 0; block < 90; ++block)
        {
            buffer.clear();

            for (int i = 0; i < 512; ++i)
            {
                const auto value = 0.3f;     // a steady input, so the envelope coupling is constant
                buffer.getWritePointer (0)[i] = value;
                buffer.getWritePointer (1)[i] = value;
            }

            clock.sampleIndexAtBlockStart = block * 512;
            clock.ppqAtBlockStart = clock.ppqPerSample
                                  * static_cast<double> (clock.sampleIndexAtBlockStart);
            noise.process (buffer, clock);

            for (int i = 0; i < 512; ++i)
            {
                const auto added = static_cast<double> (buffer.getReadPointer (0)[i]) - 0.3;
                sum += added * added;
            }
        }

        return sum;
    };

    const auto still = noiseEnergy (0.0);
    const auto moving = noiseEnergy (0.9);

    INFO ("noise added " << moving << " of energy with the curve and " << still << " without");
    REQUIRE (still > 0.0);
    CHECK (moving < still);
}

TEST_CASE ("The baked smoothing is what rounds the pulse edge", "[shaper]")
{
    // **A correction to the reasoning, found by the mutation probe.** The first version of this claimed
    // that without `shaperSmooth` a pulse on a mix clicks, and tested it on a render - where it passed
    // either way. It passed because the table is 256 entries read across a whole cycle: at 1/8 and 120 bpm
    // one entry spans 47 samples, so the interpolation already turns any edge into a ramp. The smoothing
    // is not what prevents a click.
    //
    // What it does do is widen that edge from one entry to about five, which at 1/16 is the difference
    // between half a millisecond and three. So the claim is made where it is true - on the table - and the
    // bound is set before the measurement: an unsmoothed pulse steps by a full 1.0 between two entries,
    // so anything below 0.5 is unambiguously a rounded edge.
    const auto largestStep = [] (double smooth)
    {
        shapes::ShapeTable table;
        table.bake (shapes::Shape::pulse, 1.0, shaperDuty, shaperSteps, smooth);

        auto largest = 0.0;

        for (int i = 0; i < shapes::tableSize; ++i)
        {
            const auto a = static_cast<double> (table.at (static_cast<double> (i) / shapes::tableSize));
            const auto b = static_cast<double> (table.at (static_cast<double> (i + 1) / shapes::tableSize));

            largest = std::max (largest, std::abs (b - a));
        }

        return largest;
    };

    const auto hard = largestStep (0.0);
    const auto rounded = largestStep (shaperSmooth);

    INFO ("largest step between table entries: " << hard << " unsmoothed, " << rounded << " as baked");
    CHECK (hard > 0.9);
    CHECK (rounded < 0.5);
}
