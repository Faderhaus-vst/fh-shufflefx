// The listening check after SHUFFLE (D-143): the probe, the checker, the statistics over 1000 shuffles per
// mode, and the example files for the ear.

#include <catch2/catch_test_macros.hpp>

#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "dsp/QualityCheck.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <cstdio>
#include <map>

using namespace shufflefx;

namespace
{

const char* modeName (Mode m)
{
    switch (m)
    {
        case Mode::subtle:   return "subtle";
        case Mode::rhythmic: return "rhythmic";
        case Mode::dirty:    return "dirty";
        case Mode::chaos:    return "chaos";
    }

    return "?";
}

int typeOf (const Recipe& r, ModuleId m)
{
    if (m == ModuleId::time)
        return r.slots[0].mode;

    if (m == ModuleId::grain || m == ModuleId::tone || m == ModuleId::lofi || m == ModuleId::motion)
        return r.param (m, colourParam::type);

    return r.param (m, 0) < 64 ? r.param (m, 0) : 0;
}

/** What the walk from a mode's starting seed plays, the way SHUFFLE walks it. */
std::uint32_t startFor (Mode mode) { return seed::withMode (0x1234567u, mode); }

} // namespace

TEST_CASE ("Quality probe is deterministic and has content in every band", "[quality]")
{
    const auto& p = quality::probe();

    REQUIRE (p.size() == static_cast<size_t> (std::lround ((4.0 + quality::probeTailSeconds) * quality::probeSampleRate)));

    double peak = 0.0;
    std::uint64_t hash = 0xCBF29CE484222325ull;

    for (auto v : p)
    {
        peak = std::max (peak, static_cast<double> (std::abs (v)));
        hash ^= static_cast<std::uint32_t> (static_cast<std::int32_t> (std::lround (v * 8388607.0)));
        hash *= 0x100000001B3ull;
    }

    CHECK (peak > 0.3);
    CHECK (peak < 0.9);

    // The tail is silence.
    for (size_t i = static_cast<size_t> (4.0 * quality::probeSampleRate); i < p.size(); ++i)
        REQUIRE (p[i] == 0.0f);

    INFO ("probe hash " << hash);
    CHECK (hash != 0);
}

TEST_CASE ("Quality check passes a neutral chain and fails a broken one", "[quality]")
{
    quality::Checker checker;

    // Only Glue: the dry probe with autogain and limiter, which must pass.
    Recipe neutral;
    neutral.modules[static_cast<int> (ModuleId::glue)].active = true;
    neutral.order[0] = static_cast<std::uint8_t> (ModuleId::glue);
    neutral.orderLength = 1;

    const auto clean = checker.check (neutral);
    INFO ("level " << clean.levelDb << " peak " << clean.peak << " tail " << clean.tailDb
          << " low " << clean.lowDb << " high " << clean.highDb << " harsh " << clean.harshDb);
    CHECK (clean.passed());
    CHECK (std::abs (clean.levelDb) < 1.0);
    CHECK (std::abs (clean.lowDb) < 1.0);
    CHECK (std::abs (clean.highDb) < 1.0);
}

TEST_CASE ("Quality statistics over 1000 shuffles per mode", "[.quality-stats]")
{
    quality::Checker checker;
    quality::Pool pool;

    const auto onlyMode = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_MODE", "-1").getIntValue();

    for (auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
    {
        if (onlyMode >= 0 && static_cast<int> (mode) != onlyMode)
            continue;

        auto value = startFor (mode);
        int passed = 0;
        std::map<int, int> problems;
        std::map<int, std::pair<int, int>> byModuleType;    // key module*64+type -> (seen, failed)
        double worstHigh = 0.0;
        std::map<int, int> levels;    // level of the level failures, 1 dB bins

        const int runs = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_RUNS", "1000").getIntValue();

        for (int run = 0; run < runs; ++run)
        {
            value = seed::nextForShuffle (value);
            const auto recipe = RecipeGenerator::generate (value);
            const auto report = checker.check (recipe);

            if (report.passed())
                ++passed;

            ++problems[static_cast<int> (report.problem)];

            for (int i = 0; i < numEffectModules; ++i)
            {
                const auto m = static_cast<ModuleId> (i);

                if (! recipe.isActive (m))
                    continue;

                auto& entry = byModuleType[i * 64 + typeOf (recipe, m)];
                ++entry.first;

                if (! report.passed())
                    ++entry.second;
            }

            worstHigh = std::min (worstHigh, report.highDb);

            if (report.problem == quality::Problem::levelJump || report.problem == quality::Problem::tooQuiet)
                ++levels[static_cast<int> (std::floor (report.levelDb))];
        }

        // The same number of shuffles the way SHUFFLE takes them: the walk with the check on top.
        int afterCheck = 0, totalChecks = 0, maxChecks = 0;
        {
            variety::History history;
            auto current = startFor (mode);
            const Recipe standing = RecipeGenerator::generate (current);

            for (int run = 0; run < runs; ++run)
            {
                int checks = 0;
                current = quality::pickShuffle (current, history, Overrides {}, standing, pool, &checks);
                totalChecks += checks;
                maxChecks = std::max (maxChecks, checks);

                const auto recheck = checker.check (RecipeGenerator::generate (current));

                if (recheck.passed())
                {
                    ++afterCheck;
                }
                else
                {
                    const auto viaPool = pool[0].check (quality::effectiveFor (current, Overrides {}, standing));
                    const auto again = checker.check (RecipeGenerator::generate (current));
                    const auto same = quality::effectiveFor (current, Overrides {}, standing) == RecipeGenerator::generate (current);
                    std::printf ("   after-check miss %s: %s score %.3f, pool %s %.3f, again %.3f, same recipe %d, renders %d\n",
                                 seed::toString (current).toRawUTF8(), quality::nameOf (recheck.problem), recheck.score,
                                 quality::nameOf (viaPool.problem), viaPool.score, again.score, same ? 1 : 0, checks);
                }
            }
        }

        std::printf ("\n== %s: %d / %d pass without re-roll (%.1f %%), %d / %d after the check (%.1f %%), "
                     "%.2f renders per shuffle, at most %d\n",
                     modeName (mode), passed, runs, passed * 100.0 / runs, afterCheck, runs, afterCheck * 100.0 / runs,
                     totalChecks / static_cast<double> (runs), maxChecks);
        std::fflush (stdout);

        for (const auto& [p, n] : problems)
            std::printf ("   %-12s %4d\n", quality::nameOf (static_cast<quality::Problem> (p)), n);

        std::printf ("   level failures by dB:");

        for (const auto& [db, n] : levels)
            std::printf (" %d:%d", db, n);

        std::printf ("\n   module/type with fail rate >= 25 %% (seen >= 10):\n");

        for (const auto& [key, entry] : byModuleType)
            if (entry.first >= 10 && entry.second * 4 >= entry.first)
                std::printf ("     %-10s type %2d  %4d seen  %5.1f %% fail\n", info (static_cast<ModuleId> (key / 64)).id,
                             key % 64, entry.first, entry.second * 100.0 / entry.first);
    }
}

namespace
{

void writeWav (const juce::File& file, const std::vector<float>& left, const std::vector<float>& right)
{
    file.deleteFile();
    juce::AudioBuffer<float> buffer (2, static_cast<int> (left.size()));
    std::copy (left.begin(), left.end(), buffer.getWritePointer (0));
    std::copy (right.begin(), right.end(), buffer.getWritePointer (1));

    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    REQUIRE (stream != nullptr);

    const auto options = juce::AudioFormatWriterOptions {}
                             .withSampleRate (quality::probeSampleRate)
                             .withNumChannels (2)
                             .withBitsPerSample (24);
    auto writer = format.createWriterFor (stream, options);
    REQUIRE (writer != nullptr);
    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

} // namespace

// Ten shuffles per mode, taken the way SHUFFLE takes them, rendered over the probe for the ear. The folder
// comes from SHUFFLEFX_EXAMPLES_DIR.
TEST_CASE ("Quality by number of reels", "[.quality-reels]")
{
    // D-145: long chains lose more to the check than short ones. What matters is the last column: how often
    // SHUFFLE still ends on a chain that passes, for each number of reels.
    quality::Checker checker;
    quality::Pool pool;
    const auto runs = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_RUNS", "60").getIntValue();

    for (const auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
        for (int reels = RecipeGenerator::minReels; reels <= RecipeGenerator::maxReels; ++reels)
        {
            auto value = startFor (mode);

            while (RecipeGenerator::reelCountOf (value) != reels)
                value = seed::nextForShuffle (value);

            const auto standing = RecipeGenerator::generate (value);
            variety::History history;
            int first = 0, after = 0, renders = 0;
            auto raw = value;

            for (int run = 0; run < runs; ++run)
            {
                do raw = seed::nextForShuffle (raw); while (RecipeGenerator::reelCountOf (raw) != reels);
                first += checker.check (RecipeGenerator::generate (raw)).passed() ? 1 : 0;

                int checks = 0;
                value = quality::pickShuffle (value, history, Overrides {}, standing, pool, &checks);
                renders += checks;
                after += checker.check (RecipeGenerator::generate (value)).passed() ? 1 : 0;
            }

            std::printf ("%-9s %d reels: %3.0f %% pass at once, %3.0f %% after the check, %.1f renders\n", modeName (mode),
                         reels, 100.0 * first / runs, 100.0 * after / runs, static_cast<double> (renders) / runs);
            std::fflush (stdout);
        }
}

TEST_CASE ("Example shuffles as audio files", "[.examples]")
{
    const auto dir = juce::File (juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_EXAMPLES_DIR", {}));
    REQUIRE (dir.getFullPathName().isNotEmpty());
    REQUIRE (dir.createDirectory());

    quality::Checker checker;
    quality::Pool pool;
    const auto& dry = quality::probe();
    writeWav (dir.getChildFile ("00-dry-probe.wav"), dry, dry);

    juce::String listing;

    for (auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
    {
        variety::History history;
        auto current = startFor (mode);
        const Recipe standing = RecipeGenerator::generate (current);

        for (int n = 1; n <= 10; ++n)
        {
            current = quality::pickShuffle (current, history, Overrides {}, standing, pool);
            const auto recipe = RecipeGenerator::generate (current);
            const auto report = checker.check (recipe);

            juce::String chain;

            for (int i = 0; i + 1 < recipe.orderLength; ++i)
                chain << (chain.isEmpty() ? "" : "-") << info (static_cast<ModuleId> (recipe.order[i])).id;

            const auto name = juce::String (modeName (mode)) + "-" + juce::String (n).paddedLeft ('0', 2) + "-" + chain + ".wav";
            writeWav (dir.getChildFile (name), checker.lastLeft(), checker.lastRight());

            listing << name << "\tseed " << seed::toString (current) << "\t" << quality::nameOf (report.problem)
                    << "\tlevel " << juce::String (report.levelDb, 1) << " dB\n";
        }
    }

    dir.getChildFile ("list.txt").replaceWithText (listing);
}

TEST_CASE ("Quality check timing", "[.quality-timing]")
{
    quality::Checker checker;
    auto value = startFor (Mode::chaos);

    for (int i = 0; i < 20; ++i)
    {
        value = seed::nextForShuffle (value);
        const auto recipe = RecipeGenerator::generate (value);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        checker.check (recipe);
        std::printf ("check %d: %.1f ms, prepare %.1f ms\n", i, juce::Time::getMillisecondCounterHiRes() - start,
                     checker.lastPrepareMs);
    }
}

TEST_CASE ("Quality check level diagnosis", "[.quality-levels]")
{
    quality::Checker checker;
    const auto modeNumber = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_MODE", "1").getIntValue();
    auto value = startFor (static_cast<Mode> (modeNumber));
    int shown = 0;

    for (int i = 0; i < 400 && shown < 30; ++i)
    {
        value = seed::nextForShuffle (value);
        const auto recipe = RecipeGenerator::generate (value);
        const auto r = checker.check (recipe);

        if (r.passed())
            continue;

        ++shown;
        juce::String chain;

        for (int k = 0; k + 1 < recipe.orderLength; ++k)
        {
            const auto m = static_cast<ModuleId> (recipe.order[k]);
            chain << info (m).id << ":" << typeOf (recipe, m) << " ";
        }

        std::printf ("%-10s level %5.1f demand %5.1f gain %4.1f tail %6.1f/%5.1f grow %5.1f hi %6.1f  %s\n",
                     quality::nameOf (r.problem), r.levelDb, r.demandDb, r.gainDb, r.tailDb, r.tailDecayDb, r.growthDb,
                     r.highDb, chain.toRawUTF8());
    }
}

TEST_CASE ("The quality check gives the same report for the same recipe, whatever it checked before", "[quality]")
{
    quality::Checker first, second;
    auto value = startFor (Mode::chaos);

    for (int i = 0; i < 6; ++i)
    {
        value = seed::nextForShuffle (value);
        const auto recipe = RecipeGenerator::generate (value);

        const auto a = first.check (recipe);
        const auto b = first.check (recipe);       // the same checker again
        const auto c = second.check (recipe);      // one that checked something else before

        INFO ("seed " << seed::toString (value));
        CHECK (a.score == b.score);
        CHECK (a.levelDb == b.levelDb);
        CHECK (a.levelDb == c.levelDb);
        CHECK (a.tailDb == c.tailDb);

        second.check (RecipeGenerator::generate (seed::nextForShuffle (value + 17)));
    }
}

// How far a shuffle moves the sound, per mode and reel count (D-147). Prints percentiles of `changeDb`.
TEST_CASE ("Quality change per mode and reel count", "[.quality-change]")
{
    quality::Pool pool;
    const int runs = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_RUNS", "24").getIntValue();

    const auto onlyMode = juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_QUALITY_MODE", "-1").getIntValue();

    Recipe neutral;
    neutral.modules[static_cast<int> (ModuleId::glue)].active = true;
    neutral.order[0] = static_cast<std::uint8_t> (ModuleId::glue);
    neutral.orderLength = 1;
    std::printf ("neutral %.2f\n", pool[0].check (neutral).changeDb);

    for (auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
    {
        if (onlyMode >= 0 && static_cast<int> (mode) != onlyMode)
            continue;

        for (int count = RecipeGenerator::minReels; count <= RecipeGenerator::maxReels; ++count)
        {
            auto value = startFor (mode);

            while (RecipeGenerator::reelCountOf (value) != count)
                value = seed::nextForShuffle (value);

            variety::History history;
            std::vector<double> changes;
            int renders = 0, misses = 0;

            for (int run = 0; run < runs; ++run)
            {
                int checks = 0;
                const auto standing = RecipeGenerator::generate (value);
                value = quality::pickShuffle (value, history, Overrides {}, standing, pool, &checks);
                const auto report = pool[0].check (RecipeGenerator::generate (value));
                changes.push_back (report.changeDb);
                misses += report.passed() ? 0 : 1;
                if (! report.passed()) std::printf ("    miss %s %.2f level %.1f\n", quality::nameOf (report.problem), report.score, report.levelDb);
                renders += checks;
            }

            std::sort (changes.begin(), changes.end());
            std::printf ("%-9s %d  p10 %5.1f  median %5.1f  p90 %5.1f   renders %.1f  misses %d\n", modeName (mode), count,
                         changes[changes.size() / 10], changes[changes.size() / 2], changes[changes.size() * 9 / 10],
                         renders / static_cast<double> (runs), misses);
            std::fflush (stdout);
        }
    }
}


namespace
{

/** The strongest a chain of one Distortion or the mildest one, for the change measure. */
Recipe oneDistortion (std::uint16_t drive, std::uint16_t mix)
{
    Recipe r;
    r.mode = Mode::dirty;
    auto& module = r.modules[static_cast<int> (ModuleId::distortion)];
    module.active = true;
    module.params[1] = drive;
    module.params[7] = mix;
    r.modules[static_cast<int> (ModuleId::glue)].active = true;
    r.order[0] = static_cast<std::uint8_t> (ModuleId::distortion);
    r.order[1] = static_cast<std::uint8_t> (ModuleId::glue);
    r.orderLength = 2;
    return r;
}

} // namespace

TEST_CASE ("The change measure rises with the effect and names a chain that does nothing", "[quality][strength]")
{
    quality::Checker checker;

    Recipe neutral;
    neutral.modules[static_cast<int> (ModuleId::glue)].active = true;
    neutral.order[0] = static_cast<std::uint8_t> (ModuleId::glue);
    neutral.orderLength = 1;

    const auto untouched = checker.check (neutral);
    CHECK (untouched.changeDb < 1.0);
    CHECK (untouched.passed());    // no effect in the chain, nothing to be too mild

    const auto mild = checker.check (oneDistortion (0, 0));
    const auto strong = checker.check (oneDistortion (rangedSteps - 1, rangedSteps - 1));
    INFO ("untouched " << untouched.changeDb << " mild " << mild.changeDb << " strong " << strong.changeDb);
    CHECK (mild.changeDb > untouched.changeDb);
    CHECK (strong.changeDb > mild.changeDb + 1.0);
    CHECK (mild.problem == quality::Problem::tooMild);
}

TEST_CASE ("Outside Subtle every drawn effect has a floor", "[strength]")
{
    // Read as values, so a changed range cannot quietly lower them.
    struct Floor { ModuleId module; int index; double atLeast; };
    const Floor floors[] =
    {
        { ModuleId::character, 4, 0.60 }, { ModuleId::distortion, 7, 0.40 }, { ModuleId::modulation, 7, 0.44 },
        { ModuleId::delay, 5, 0.25 },     { ModuleId::reverb, 5, 0.18 },     { ModuleId::pitch, 2, 0.45 },
        { ModuleId::filter, 3, 0.39 },    { ModuleId::space, 3, 0.39 }
    };

    int seen[std::size (floors)] = {};

    for (auto mode : { Mode::rhythmic, Mode::dirty, Mode::chaos })
    {
        auto value = startFor (mode);

        for (int i = 0; i < 3000; ++i)
        {
            value = seed::nextForShuffle (value);

            // Up to four modules: longer chains are mixed drier on purpose.
            if (RecipeGenerator::reelCountOf (value) > 4)
                continue;

            const auto recipe = RecipeGenerator::generate (value);

            for (size_t f = 0; f < std::size (floors); ++f)
                if (recipe.isActive (floors[f].module) && ! (recipe.isActive (ModuleId::delay) && recipe.isActive (ModuleId::reverb)))
                {
                    // The pair damping may take 15 percent of the index off the later of two modules.
                    INFO (seed::toString (value) << " " << info (floors[f].module).id << " " << floors[f].index);
                    CHECK (paramValue (recipe, floors[f].module, floors[f].index) >= floors[f].atLeast);
                    ++seen[f];
                }
        }
    }

    for (auto n : seen)
        CHECK (n > 50);
}

TEST_CASE ("A shuffle changes the sound clearly, in every mode and at any length", "[quality][strength]")
{
    quality::Pool pool;

    for (auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
        for (int count : { 1, 4, 8 })
        {
            auto value = startFor (mode);

            while (RecipeGenerator::reelCountOf (value) != count)
                value = seed::nextForShuffle (value);

            variety::History history;

            for (int run = 0; run < 4; ++run)
            {
                const auto standing = RecipeGenerator::generate (value);
                value = quality::pickShuffle (value, history, Overrides {}, standing, pool);
                const auto report = pool[0].check (RecipeGenerator::generate (value));
                const auto wanted = quality::Limits {}.minChangeDb[static_cast<int> (mode)] * (count == 1 ? 0.75 : 1.0);

                INFO (seed::toString (value) << " " << quality::nameOf (report.problem) << " change " << report.changeDb);
                CHECK (report.changeDb >= wanted);
            }
        }
}

TEST_CASE ("The picked shuffle does not depend on the number of threads", "[quality][strength]")
{
    quality::Pool one (1), three (3), four (4);

    for (auto mode : { Mode::rhythmic, Mode::chaos })
    {
        const auto start = startFor (mode);
        const auto standing = RecipeGenerator::generate (start);
        variety::History a, b, c;

        const auto first = quality::pickShuffle (start, a, Overrides {}, standing, one);
        CHECK (first == quality::pickShuffle (start, b, Overrides {}, standing, three));
        CHECK (first == quality::pickShuffle (start, c, Overrides {}, standing, four));
    }
}

TEST_CASE ("SHUFFLE takes the strongest of the chains that pass", "[quality][strength]")
{
    quality::Pool pool;
    auto value = startFor (Mode::chaos);

    while (RecipeGenerator::reelCountOf (value) != 4)
        value = seed::nextForShuffle (value);

    // What the walk offers on average, faults left out, against what is taken from it.
    double offered = 0.0, taken = 0.0;
    int offers = 0;

    for (auto candidate = value; offers < 24;)
    {
        candidate = seed::nextForShuffle (candidate);

        if (RecipeGenerator::reelCountOf (candidate) != 4)
            continue;

        if (const auto report = pool[0].check (RecipeGenerator::generate (candidate)); report.passed())
        {
            offered += report.changeDb;
            ++offers;
        }
    }

    variety::History history;
    constexpr int runs = 10;

    for (int run = 0; run < runs; ++run)
    {
        value = quality::pickShuffle (value, history, Overrides {}, RecipeGenerator::generate (value), pool);
        taken += pool[0].check (RecipeGenerator::generate (value)).changeDb;
    }

    INFO ("offered " << offered / offers << ", taken " << taken / runs);
    CHECK (taken / runs > offered / offers + 0.7);
}
