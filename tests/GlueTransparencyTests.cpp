// Glue on its own must be transparent (docs/DSP_NOTES.md 4).
//
// This exists because a measurement once pointed at Glue as the source of a level loss and it was not.
// The number that settles that question - what Glue does to a signal it has no reason to touch - was never
// pinned, so it is pinned here.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;

namespace
{
constexpr double rate = 48000.0;
constexpr int block = 512;

double levelDb (const std::vector<float>& out, int fromSample)
{
    double wet = 0.0, dry = 0.0;

    for (size_t i = static_cast<size_t> (fromSample); i < out.size(); ++i)
    {
        const auto d = static_cast<double> (testsignal::drumLoop (static_cast<int> (i), rate));
        wet += static_cast<double> (out[i]) * out[i];
        dry += d * d;
    }

    return 10.0 * std::log10 (juce::jmax (1.0e-20, wet) / juce::jmax (1.0e-20, dry));
}
}

TEST_CASE ("A chain with nothing active is transparent apart from the oversampler", "[glue][statistics]")
{
    // Everything registered, nothing active: the signal passes through Glue and nothing else. If this ever
    // drifts, every level measurement in the project is standing on a shifted baseline - which is exactly
    // what had to be ruled out before D-70 and D-73 could be trusted.
    constexpr int seconds = 20;
    constexpr int total = seconds * static_cast<int> (rate);
    constexpr int measureFrom = 15 * static_cast<int> (rate);

    auto empty = RecipeGenerator::generate (0x12345678u);

    for (int i = 0; i < numModules; ++i)
        empty.modules[i].active = false;

    empty.orderLength = 0;

    ShuffleEngine engine;
    engine.prepare (rate, block, 2);
    engine.setRecipe (empty);

    juce::AudioBuffer<float> buffer (2, block);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (total));

    for (int position = 0; position < total; position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto value = testsignal::drumLoop (position + i, rate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        engine.process (buffer, nullptr, {});

        for (int i = 0; i < block; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    const auto level = levelDb (out, measureFrom);
    const auto correction = engine.getGlue().getAutogainDb();

    INFO ("level " << level << " dB, autogain " << correction << " dB, clamps "
          << engine.getGlue().getSafetyClampCount());

    // The autogain has nothing to correct, so it must not correct anything. This is the assertion the
    // test was written for, and it still holds exactly.
    CHECK_THAT (correction, WithinAbs (0.0, 0.1));

    // The level does not, any more, and the reason is worth a sentence rather than a looser number.
    // Distortion's oversampler runs even when the recipe leaves the module out, because the reported
    // latency must not move with the seed (D-17, D-44), and the chain loses 0.8 dB because of it.
    //
    // What that 0.8 dB is has **not** been established. The first explanation - the FIR overshoots, the
    // signal is at full scale, the limiter takes it back - predicted that headroom around the filters
    // would remove it. Headroom was implemented and removed it not at all: -0.787761 dB with and without,
    // identical to six figures, which also rules out anything that scales with level. D-91 records the
    // failed explanation rather than a fixed number, because a wrong cause in the notes is worse than an
    // open one.
    CHECK_THAT (level, WithinAbs (-0.79, 0.1));
}

namespace
{

/** Runs Glue alone on a wet that is quieter than the dry but carries sparse full-scale clicks.

    That combination is what actually makes the limiter work, and getting there took a wrong turn worth
    recording: simply driving the input harder does nothing, because the autogain normalises the wet against
    the dry first and a louder input raises both. What reaches the limiter is decided by the *crest factor*
    of the wet, not by its level. So the wet is attenuated - which is what makes the autogain boost - and the
    clicks are not, so after the boost they stand over the ceiling.

    Glue is the shipping object, not a rebuild of it (CLAUDE.md 1.3). */
struct GlueRun
{
    double outputVsDryDb = 0.0;
    double autogainDb = 0.0;
    double limiterDb = 0.0;
    double peakAutogainDb = -60.0;
};

GlueRun runGlue (double boostDb, bool compensation, int seconds = 8)
{
    GlueModule glue;
    glue.prepare (rate, block, 2);
    glue.setLimiterCompensationEnabled (compensation);
    glue.setWidthPercent (100.0);

    const auto attenuation = juce::Decibels::decibelsToGain (-boostDb);
    const auto total = seconds * static_cast<int> (rate);
    const auto measureFrom = (seconds - 3) * static_cast<int> (rate);

    juce::AudioBuffer<float> wet (2, block), dry (2, block);
    ClockInfo clock;
    clock.bpm = 120.0;
    clock.isPlaying = true;

    GlueRun result;
    double wetEnergy = 0.0, dryEnergy = 0.0;

    for (int position = 0; position < total; position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto index = position + i;
            const auto source = static_cast<double> (testsignal::drumLoopWithHeadroom (index, rate));

            // One click every 50 ms, two samples long. Two samples of 0.81 in every 2400 raise the mean
            // square by about three percent, so the loudness measure barely notices them - but after the
            // autogain has boosted the rest up to the dry they stand well over the ceiling.
            //
            // Twice as many was tried and is worse, which is worth knowing: at that rate the clicks carry
            // enough energy to raise the wet's loudness above the dry's, the autogain cuts instead of
            // boosting, and the clicks never reach the ceiling at all. The limiter is driven by crest
            // factor, and crest factor is lost by adding energy.
            const auto inClick = (index % 2400) < 2;
            const auto click = inClick ? (index % 2 == 0 ? 0.90 : -0.90) : 0.0;

            dry.getWritePointer (0)[i] = static_cast<float> (source);
            dry.getWritePointer (1)[i] = static_cast<float> (source);
            wet.getWritePointer (0)[i] = static_cast<float> (source * attenuation + click);
            wet.getWritePointer (1)[i] = static_cast<float> (source * attenuation + click);
        }

        glue.setDryReference (dry, block);
        glue.process (wet, clock);

        result.peakAutogainDb = juce::jmax (result.peakAutogainDb, glue.getAutogainDb());

        if (position >= measureFrom)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto w = static_cast<double> (wet.getReadPointer (0)[i]);
                const auto d = static_cast<double> (dry.getReadPointer (0)[i]);
                wetEnergy += w * w;
                dryEnergy += d * d;
            }
        }
    }

    result.outputVsDryDb = 10.0 * std::log10 (juce::jmax (1.0e-20, wetEnergy) / juce::jmax (1.0e-20, dryEnergy));
    result.autogainDb = glue.getAutogainDb();
    result.limiterDb = glue.getLimiterReductionDb();
    return result;
}

} // namespace

TEST_CASE ("The limiter reports what it takes, and the autogain reads it", "[glue][limiter][autogain]")
{
    // D-88, option 4. The autogain runs before the limiter, so it aims at a level the limiter then removes
    // part of again. The fix is one more piece of information, not a control loop: the limiter reports how
    // much it has been taking, averaged over the same 400 ms as the loudness measure, and the autogain
    // raises its target by that much.
    const auto without = runGlue (6.0, false);
    const auto with = runGlue (6.0, true);

    INFO ("limiter reduction " << without.limiterDb << " dB, autogain " << without.autogainDb
          << " -> " << with.autogainDb << " dB");

    // The limiter has to be working, or the rest proves nothing.
    REQUIRE (without.limiterDb < -0.05);

    // The claim itself: the autogain's target rises by what the limiter reports. Held as a band around
    // that quantity rather than as an absolute tolerance, because what is being asserted is that the two
    // are the *same* quantity - not that either has a particular size. How deep the limiter goes depends
    // on the test signal; that the autogain follows it does not.
    //
    // Compared against the reduction reported *with* the compensation running, not against the one without
    // it, and the difference between the two is the whole nature of this thing: boosting more makes the
    // limiter take more, so the two settle at a fixed point above where they started. Here 0.075 dB of
    // reduction without becomes 0.16 dB with. It converges - that is what the next test is about - but it
    // is a loop, not an open correction, and comparing against the uncompensated figure would hide that.
    const auto raised = with.autogainDb - without.autogainDb;
    const auto reported = -with.limiterDb;

    INFO ("autogain raised by " << raised << " dB, limiter reported " << reported << " dB");
    CHECK (raised > reported * 0.5);
    CHECK (raised < reported * 2.0);

    // And with nothing to limit it reports nothing: a report that is always on would be a constant offset
    // rather than a correction.
    const auto quiet = runGlue (0.0, true, 4);

    INFO ("without clicks over the ceiling: limiter reduction " << quiet.limiterDb << " dB");
    CHECK (quiet.limiterDb > -0.01);
}

TEST_CASE ("The compensation does not turn the autogain into a maximiser", "[glue][limiter][autogain]")
{
    // The hazard in option 4, named before it was built: raising the target because the limiter is taking
    // something makes the limiter take more, which raises the target again. What keeps that from running
    // away is that the reported quantity is a 400 ms average rather than a per-sample control signal - so
    // this is the test that says choosing option 4 over option 3 actually holds (D-88).
    // Boosts below the autogain's own +6 dB ceiling: above it the gain is pinned whatever the limiter
    // reports, and a runaway could not show itself.
    for (double boostDb : { 2.0, 4.0, 6.0 })
    {
        const auto without = runGlue (boostDb, false);
        const auto with = runGlue (boostDb, true);

        INFO ("boost " << boostDb << " dB: autogain " << without.autogainDb << " -> " << with.autogainDb
              << " dB, peak " << with.peakAutogainDb << " dB, limiter " << without.limiterDb
              << " -> " << with.limiterDb << " dB, output against dry " << without.outputVsDryDb
              << " -> " << with.outputVsDryDb << " dB");

        // Not pinned at the boost ceiling.
        CHECK (with.peakAutogainDb < GlueModule::maximumBoostDb - 0.01);

        // And the limiter is not being driven harder. Half a dB of margin: the compensation does raise the
        // target a little, and that is the point; what is forbidden is the runaway.
        CHECK (with.limiterDb > without.limiterDb - 0.5);
    }
}

TEST_CASE ("The deque and the linear scan find the same window minimum", "[glue][limiter]")
{
    // The limiter's sliding minimum over the lookahead window. The scan is the definition; the deque is
    // the optimisation, and the two have to be the same function - bit for bit, because a limiter gain
    // that differs in the last bit is still a different signal.
    //
    // `minimumDeque` sat in the header from the start and was never built; the scan over all 49 entries ran
    // at every sample instead. It cost little while the three stages ran as passes over the block and
    // became worth building when D-88 made them interleave.
    const auto render = [] (GlueModule::WindowMinimum method)
    {
        GlueModule glue;
        glue.prepare (rate, block, 2);
        glue.setWindowMinimumMethod (method);
        glue.setWidthPercent (100.0);

        juce::AudioBuffer<float> wet (2, block), dry (2, block);
        ClockInfo clock;
        clock.bpm = 120.0;
        clock.isPlaying = true;

        std::vector<float> out;

        for (int position = 0; position < 4 * static_cast<int> (rate); position += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto index = position + i;
                const auto source = static_cast<double> (testsignal::drumLoopWithHeadroom (index, rate));

                // Clicks again, so the limiter is actually working: a window minimum that is one at every
                // sample is the same one whichever way it is found.
                const auto click = (index % 2400) < 2 ? (index % 2 == 0 ? 0.90 : -0.90) : 0.0;

                dry.getWritePointer (0)[i] = static_cast<float> (source);
                dry.getWritePointer (1)[i] = static_cast<float> (source);
                wet.getWritePointer (0)[i] = static_cast<float> (source * 0.5 + click);
                wet.getWritePointer (1)[i] = static_cast<float> (source * 0.5 + click);
            }

            glue.setDryReference (dry, block);
            glue.process (wet, clock);

            for (int i = 0; i < block; ++i)
                out.push_back (wet.getReadPointer (0)[i]);
        }

        return out;
    };

    const auto viaDeque = render (GlueModule::WindowMinimum::deque);
    const auto viaScan = render (GlueModule::WindowMinimum::linearScan);

    REQUIRE (viaDeque.size() == viaScan.size());

    // There has to be limiting in here, or two untouched signals would match trivially.
    double peak = 0.0;

    for (auto sample : viaScan)
        peak = juce::jmax (peak, std::abs (static_cast<double> (sample)));

    INFO ("peak " << peak << ", ceiling " << juce::Decibels::decibelsToGain (GlueModule::ceilingDb));
    REQUIRE (peak > 0.9);

    for (size_t i = 0; i < viaDeque.size(); ++i)
    {
        INFO ("sample " << i);
        REQUIRE (juce::exactlyEqual (viaDeque[i], viaScan[i]));
    }
}

TEST_CASE ("The compensation survives Time in the path", "[glue][limiter][autogain][time]")
{
    // D-88 said the limiter compensation was kept because a module that removes material drives the
    // ceiling - recipes with a gate reach it in 41 percent of cases against 5 percent without. Time is the
    // harder case of the two: a stutter does not merely cut a transient out, it plays it again and again,
    // so the crest factor rises instead of the loudness falling.
    //
    // What must hold is the same as for Glue alone: the autogain must not pin at its boost ceiling, and the
    // limiter must not be working harder with the compensation than without it.
    const auto renderWithTime = [] (bool compensation)
    {
        auto recipe = RecipeGenerator::generate (0x71E05701u);

        for (int i = 0; i < numEffectModules; ++i)
            recipe.modules[i].active = (static_cast<ModuleId> (i) == ModuleId::time);

        recipe.modules[static_cast<int> (ModuleId::glue)].active = true;
        recipe.orderLength = 0;
        recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::time);
        recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);

        // A stutter on beat 3, shortening hard: the densest repetition of transients the module can make.
        recipe.slotCount = 1;
        recipe.slots[0] = { static_cast<std::uint8_t> (TimeMode::stutter), 0, 2, 0, 1023, 100 };

        ShuffleEngine engine;
        engine.prepare (rate, block, 2);
        engine.getGlue().setLimiterCompensationEnabled (compensation);
        engine.setRecipe (recipe);

        juce::AudioBuffer<float> buffer (2, block);

        struct Result { double autogainDb; double limiterDb; double peakAutogainDb; } result { 0.0, 0.0, -60.0 };

        // Twelve seconds, so six bars at 120 bpm pass and the slot fires in every one of them.
        for (int position = 0; position < static_cast<int> (12.0 * rate); position += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto value = testsignal::drumLoop (position + i, rate);
                buffer.getWritePointer (0)[i] = value;
                buffer.getWritePointer (1)[i] = value;
            }

            engine.process (buffer, nullptr, {});
            result.peakAutogainDb = juce::jmax (result.peakAutogainDb, engine.getGlue().getAutogainDb());
        }

        result.autogainDb = engine.getGlue().getAutogainDb();
        result.limiterDb = engine.getGlue().getLimiterReductionDb();
        return result;
    };

    const auto without = renderWithTime (false);
    const auto with = renderWithTime (true);

    INFO ("with Time: autogain " << without.autogainDb << " -> " << with.autogainDb
          << " dB, peak " << with.peakAutogainDb << " dB, limiter " << without.limiterDb
          << " -> " << with.limiterDb << " dB");

    CHECK (with.peakAutogainDb < GlueModule::maximumBoostDb - 0.01);
    CHECK (with.limiterDb > without.limiterDb - 0.5);
}
