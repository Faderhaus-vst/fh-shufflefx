// What eight more shapers would cost (D-127).
//
// DESIGN asks for a shaper on every module: eleven curves evaluated per sample instead of three. That is a
// number, and a number gets measured before it gets built rather than argued about afterwards.
//
// **Measured against the chain in the same run** (CLAUDE.md, D-101). An absolute percentage of a core is
// session relative and says nothing a week later; what survives is "the extra curves cost this much of
// what the plugin already costs", because both halves move together.

#include <catch2/catch_test_macros.hpp>

#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include "dsp/Shapes.h"

#include <algorithm>
#include <chrono>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr int block = 64;              // the worst case a host is likely to ask for
constexpr double seconds = 5.0;
constexpr int repeats = 5;             // every figure is the fastest run, never a single one

/** The evaluation a shaper does per sample: where in the cycle we are, and what the curve says there.
    Both objects are the shipped ones - `Clock`'s phase function and the baked table - because a benchmark
    that reimplements them measures the reimplementation (CLAUDE.md 1.3). */
double shaperCostSeconds (int shapers)
{
    shapes::ShapeTable tables[11];

    for (int i = 0; i < 11; ++i)
        tables[static_cast<size_t> (i)].bake (static_cast<shapes::Shape> (i % 8), 1.2, 0.5, 4, 0.02);

    ClockInfo clock;
    clock.bpm = 120.0;
    clock.isPlaying = true;
    clock.ppqPerSample = clock.bpm / 60.0 / rate;

    const auto total = static_cast<int> (seconds * rate);
    auto best = std::numeric_limits<double>::max();

    for (int round = 0; round < repeats; ++round)
    {
        const auto start = std::chrono::steady_clock::now();
        double sink = 0.0;

        for (int i = 0; i < total; ++i)
            for (int s = 0; s < shapers; ++s)
            {
                // A cycle length per shaper, so the phase arithmetic is not shared between them by luck.
                const auto cycle = 1.0 + 0.5 * s;
                sink += tables[static_cast<size_t> (s)].at (clock.cyclePhaseAt (i, cycle, 0.1 * s));
            }

        const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();

        // Keep the sum alive so the loop cannot be optimised away.
        if (sink < -1.0)
            FAIL ("unreachable");

        best = std::min (best, elapsed);
    }

    return best;
}

/** The whole chain, every module active, with the seven shapers either doing their work or standing at
    depth zero. **This is the measurement that counts**: it includes applying the value, not only looking
    it up - a multiplication on a mix, a `decibelsToGain` on a drive - and it runs through `ShuffleEngine`,
    which is what the plugin runs. */
double chainCostSeconds (bool shapersAtWork)
{
    auto full = RecipeGenerator::generate (0x12345678u);

    for (int i = 0; i < numEffectModules; ++i)
        full.modules[i].active = true;

    full.orderLength = 0;

    for (int i = 0; i < numModules; ++i)
        full.order[full.orderLength++] = static_cast<std::uint8_t> (i);

    if (! shapersAtWork)
        for (int i = 0; i < numModules; ++i)
        {
            const auto depthAt = shaperParamIndex (static_cast<ModuleId> (i), ShaperParam::depth);

            if (depthAt >= 0)
            {
                full.modules[i].hasEdit[depthAt] = true;
                full.modules[i].edited[depthAt] = 0.0;
            }
        }

    auto best = std::numeric_limits<double>::max();

    for (int round = 0; round < repeats; ++round)
    {
        ShuffleEngine engine;
        engine.prepare (rate, block, 2);
        engine.setRecipe (full);

        juce::AudioBuffer<float> buffer (2, block);
        const auto blocks = static_cast<int> (seconds * rate) / block;

        const auto start = std::chrono::steady_clock::now();

        for (int b = 0; b < blocks; ++b)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < block; ++i)
                    buffer.getWritePointer (channel)[i] =
                        static_cast<float> (std::sin ((b * block + i) * 0.01 + channel) * 0.3);

            engine.process (buffer, nullptr, {});
        }

        best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
    }

    return best;
}

} // namespace

TEST_CASE ("What the shapers cost against the chain that already runs", "[cost][shapers][.]")
{
    // **Both halves in the same run** (D-101), each the fastest of five. An absolute percentage of a core
    // is session relative and says nothing a week later; what survives is the ratio.
    const auto lookupThree = shaperCostSeconds (3);
    const auto lookupEleven = shaperCostSeconds (11);
    const auto idle = chainCostSeconds (false);
    const auto working = chainCostSeconds (true);

    UNSCOPED_INFO ("five seconds of audio at " << rate << " Hz, block " << block << ", best of "
                   << repeats << " rounds");
    UNSCOPED_INFO ("  chain with the depths at zero:  " << idle << " s  ("
                   << 100.0 * idle / seconds << " % of a core)");
    UNSCOPED_INFO ("  chain with the shapers working: " << working << " s  ("
                   << 100.0 * working / seconds << " % of a core)");
    UNSCOPED_INFO ("  **applying included, the shapers add " << 100.0 * (working - idle) / idle
                   << " % of the chain**");
    UNSCOPED_INFO ("  for comparison, evaluation only: 3 shapers " << lookupThree << " s, 11 shapers "
                   << lookupEleven << " s, so eight more lookups are "
                   << 100.0 * (lookupEleven - lookupThree) / idle << " % of the chain");

    SUCCEED();
}
