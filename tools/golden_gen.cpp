/*  Writes the golden reference files that pin the integer contract of the seed engine.

    The point of these files is cross-compiler verification: they are produced once, committed, and then
    checked on every platform. If MSVC and clang ever disagree about a hash, a PRNG draw or a seed string,
    the mismatch shows up here as a handful of numbers rather than as a wrong-sounding recipe
    (docs/DECISIONS.md D-09, D-30).

    Usage:  ShuffleFX_golden hashes        <output.json>
            ShuffleFX_golden distributions <output.json>
            ShuffleFX_golden recipes       <output.json>

    The two files are separate on purpose: adding distribution cases must not disturb a hash file that is
    already out being verified on another platform.

    The JSON records inputs and outputs together, so the test recomputes from the recorded inputs and never
    needs to know the case table below.
*/

#include <juce_core/juce_core.h>

#include "core/Hash.h"
#include "core/Distributions.h"
#include "core/RecipeGenerator.h"
#include "core/Prng.h"
#include "core/Seed.h"

using namespace shufflefx;

namespace
{

// ---------------------------------------------------------------------------------------------------------
// Fixed inputs. No randomness anywhere, not even here (CLAUDE.md, Determinismus).
// ---------------------------------------------------------------------------------------------------------

const std::uint32_t seedValues[] =
{
    0x00000000u, 0x00000001u, 0x0000FFFFu, 0x12345678u, 0x7FFFFFFFu,
    0x80000000u, 0x9E3779B9u, 0xDEADBEEFu, 0xFFFFFFFEu, 0xFFFFFFFFu
};

// The eleven module ids from DESIGN.md 5, plus an empty string and a long one as edge cases.
const char* const moduleIds[] =
{
    "time", "gate", "filter", "character", "distortion",
    "noise", "space", "modulation", "delay", "reverb",
    "glue", "", "a-very-long-module-id-that-nobody-would-use"
};

const std::uint32_t purposes[] =
{
    0x00000000u, 0x00000001u, 0x0000002Au, 0x0001E240u, 0x004E015Eu, 0xFFFFFFFFu
};

// Bounds for the bounded PRNG draw. 0x7FFFFFFF exercises the rejection path that a biased implementation
// would get wrong.
const std::uint32_t bounds[] = { 2u, 3u, 7u, 100u, 1000u, 0x7FFFFFFFu };

constexpr int numHashCases = 50;
constexpr int prngDrawsPerCase = 6;

// ---------------------------------------------------------------------------------------------------------
// Minimal JSON writing. Hand-rolled so the file format cannot drift with a library update, and so every
// value is a fixed-width hex string rather than a number a parser might round.
// ---------------------------------------------------------------------------------------------------------

juce::String hex64 (std::uint64_t v)
{
    return juce::String::toHexString (static_cast<juce::int64> (v)).paddedLeft ('0', 16).toUpperCase();
}

juce::String hex32 (std::uint32_t v)
{
    return juce::String::toHexString (static_cast<int> (v)).paddedLeft ('0', 8).toUpperCase();
}

juce::String quoted (const juce::String& s)
{
    return "\"" + s.replace ("\\", "\\\\").replace ("\"", "\\\"") + "\"";
}

juce::String buildHashGolden()
{
    juce::StringArray lines;

    lines.add ("{");
    lines.add ("  \"format\": 1,");
    lines.add ("  \"what\": \"Integer contract of splitmix64, fnv1a64, subSeed, PCG32 and the seed string codec.\",");
    lines.add ("  \"regenerate\": \"ShuffleFX_golden hashes tests/golden/hashes_v1.json\",");
    lines.add ("  \"note\": \"All 64-bit values are 16 hex digits, all 32-bit values 8 hex digits, uppercase.\",");

    // Bounds used for every case's bounded draws.
    juce::StringArray boundStrings;
    for (auto b : bounds)
        boundStrings.add (quoted (hex32 (b)));
    lines.add ("  \"prngBoundedBounds\": [" + boundStrings.joinIntoString (", ") + "],");

    lines.add ("  \"hashCases\": [");

    for (int i = 0; i < numHashCases; ++i)
    {
        const auto seedValue = seedValues[i % juce::numElementsInArray (seedValues)];
        const auto* moduleId = moduleIds[(i / 2) % juce::numElementsInArray (moduleIds)];
        const auto purpose   = purposes[(i / 3) % juce::numElementsInArray (purposes)];

        const auto sm  = splitmix64 (seedValue);
        const auto fnv = fnv1a64 (moduleId);
        const auto smp = splitmix64 (purpose);
        const auto sub = subSeed (seedValue, moduleId, purpose);

        Pcg32 raw { sub };
        juce::StringArray draws;
        for (int d = 0; d < prngDrawsPerCase; ++d)
            draws.add (quoted (hex32 (raw.nextUInt32())));

        // A fresh generator per bound, so one bound's rejections cannot shift another's result.
        juce::StringArray bounded;
        for (auto b : bounds)
        {
            Pcg32 p { sub };
            bounded.add (juce::String (static_cast<int> (p.nextBelow (b))));
        }

        juce::String entry;
        entry << "    { \"seed\": " << quoted (hex32 (seedValue))
              << ", \"moduleId\": " << quoted (juce::String (juce::CharPointer_UTF8 (moduleId)))
              << ", \"purpose\": " << quoted (hex32 (purpose))
              << ",\n      \"splitmix64OfSeed\": " << quoted (hex64 (sm))
              << ", \"fnv1a64OfModuleId\": " << quoted (hex64 (fnv))
              << ", \"splitmix64OfPurpose\": " << quoted (hex64 (smp))
              << ",\n      \"subSeed\": " << quoted (hex64 (sub))
              << ", \"prng\": [" << draws.joinIntoString (", ") << "]"
              << ", \"prngBounded\": [" << bounded.joinIntoString (", ") << "] }";

        if (i < numHashCases - 1)
            entry << ",";

        lines.add (entry);
    }

    lines.add ("  ],");

    // Seed string codec: same integer path, and the place a locale or char-signedness bug would surface.
    lines.add ("  \"seedStrings\": [");

    juce::StringArray seedEntries;

    for (auto value : seedValues)
        for (int mode = 0; mode < 4; ++mode)
        {
            const auto v = seed::withMode (value, static_cast<Mode> (mode));

            juce::String entry;
            entry << "    { \"value\": " << quoted (hex32 (v))
                  << ", \"text\": " << quoted (seed::toString (v))
                  << ", \"mode\": " << mode
                  << ", \"checksum\": " << static_cast<int> (seed::checksumOf (v)) << " }";

            seedEntries.add (entry);
        }

    lines.add (seedEntries.joinIntoString (",\n"));
    lines.add ("  ]");
    lines.add ("}");

    return lines.joinIntoString ("\n") + "\n";
}

juce::String buildDistributionGolden()
{
    using dist::Shape;

    const struct { Shape shape; const char* name; } shapes[] =
    {
        { Shape::uniform,    "uniform"    },
        { Shape::centred,    "centred"    },
        { Shape::lowBiased,  "lowBiased"  },
        { Shape::highBiased, "highBiased" }
    };

    const std::uint32_t stepCounts[] = { 2u, 3u, 8u, 100u, 4096u };
    const std::uint32_t caseSeeds[]  = { 0x00000000u, 0x0BADC0DEu, 0x5EED5EEDu };

    juce::StringArray lines;

    lines.add ("{");
    lines.add ("  \"format\": 1,");
    lines.add ("  \"what\": \"Quantised integer draws: shapes, weighted choice and weighted ordering.\",");
    lines.add ("  \"regenerate\": \"ShuffleFX_golden distributions tests/golden/distributions_v1.json\",");

    // Individual draws: catches any disagreement in the draw itself.
    lines.add ("  \"drawCases\": [");
    juce::StringArray drawEntries;

    for (const auto& s : shapes)
        for (auto steps : stepCounts)
            for (auto caseSeed : caseSeeds)
            {
                Pcg32 rng { caseSeed };
                juce::StringArray draws;

                for (int i = 0; i < 12; ++i)
                    draws.add (juce::String (static_cast<int> (dist::drawIndex (rng, steps, s.shape))));

                juce::String entry;
                entry << "    { \"seed\": " << quoted (hex32 (caseSeed))
                      << ", \"shape\": " << quoted (s.name)
                      << ", \"steps\": " << static_cast<int> (steps)
                      << ", \"draws\": [" << draws.joinIntoString (", ") << "] }";
                drawEntries.add (entry);
            }

    lines.add (drawEntries.joinIntoString (",\n"));
    lines.add ("  ],");

    // Histograms: catches a shape that is subtly the wrong way round, which single draws would not show.
    lines.add ("  \"histogramCases\": [");
    juce::StringArray histogramEntries;

    for (const auto& s : shapes)
        for (auto steps : { 2u, 8u })
        {
            constexpr int draws = 20000;
            Pcg32 rng { 0x15701u };

            juce::Array<int> counts;
            counts.insertMultiple (0, 0, static_cast<int> (steps));

            for (int i = 0; i < draws; ++i)
                counts.getReference (static_cast<int> (dist::drawIndex (rng, steps, s.shape))) += 1;

            juce::StringArray countStrings;
            for (auto c : counts)
                countStrings.add (juce::String (c));

            juce::String entry;
            entry << "    { \"seed\": " << quoted (hex32 (0x15701u))
                  << ", \"shape\": " << quoted (s.name)
                  << ", \"steps\": " << static_cast<int> (steps)
                  << ", \"draws\": " << draws
                  << ", \"counts\": [" << countStrings.joinIntoString (", ") << "] }";
            histogramEntries.add (entry);
        }

    lines.add (histogramEntries.joinIntoString (",\n"));
    lines.add ("  ],");

    // Weighted choice and ordering, including a zero weight that must never be reachable.
    lines.add ("  \"weightedCases\": [");
    juce::StringArray weightedEntries;

    const std::uint32_t weightSets[][10] =
    {
        { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
        { 30, 30, 12, 12, 5, 5, 3, 3, 0, 0 },
        { 4, 8, 30, 10, 0, 6, 26, 14, 18, 26 },      // Subtle module weights from D-05
        { 100, 1, 0, 0, 0, 0, 0, 0, 0, 0 }
    };

    for (const auto& weights : weightSets)
    {
        Pcg32 choiceRng { 0xC0FFEEu };
        juce::StringArray choices;

        for (int i = 0; i < 16; ++i)
            choices.add (juce::String (static_cast<int> (dist::weightedChoice (choiceRng, weights, 10))));

        Pcg32 orderRng { 0xC0FFEEu };
        std::uint32_t scratch[10] = {};
        std::uint32_t order[10] = {};
        const auto written = dist::weightedOrder (orderRng, weights, 10, scratch, order);

        juce::StringArray orderStrings, weightStrings;

        for (std::uint32_t i = 0; i < written; ++i)
            orderStrings.add (juce::String (static_cast<int> (order[i])));

        for (auto w : weights)
            weightStrings.add (juce::String (static_cast<int> (w)));

        juce::String entry;
        entry << "    { \"seed\": " << quoted (hex32 (0xC0FFEEu))
              << ", \"weights\": [" << weightStrings.joinIntoString (", ") << "],\n"
              << "      \"choices\": [" << choices.joinIntoString (", ") << "]"
              << ", \"order\": [" << orderStrings.joinIntoString (", ") << "] }";
        weightedEntries.add (entry);
    }

    lines.add (weightedEntries.joinIntoString (",\n"));
    lines.add ("  ]");
    lines.add ("}");

    return lines.joinIntoString ("\n") + "\n";
}

/** The 200 fixed seeds of the recipe golden file: 50 per mode, spread over the seed space by a hash of the
    index so that neighbouring entries are unrelated. No randomness, and stable for ever. */
std::uint32_t goldenSeed (int index)
{
    const auto mode = static_cast<Mode> (index % 4);
    const auto spread = splitmix64 (static_cast<std::uint64_t> (index) * 0x9E3779B9ull + 0x5EEDu);
    return seed::withMode (static_cast<std::uint32_t> (spread & 0xFFFFFFFFu), mode);
}

juce::String buildRecipeGolden()
{
    constexpr int numGoldenSeeds = 200;

    juce::StringArray lines;

    lines.add ("{");
    lines.add ("  \"format\": 1,");
    lines.add ("  \"generatorVersion\": " + juce::String (currentGeneratorVersion) + ",");
    lines.add ("  \"what\": \"200 fixed seeds and the recipes this generator version produces for them.\",");
    lines.add ("  \"regenerate\": \"ShuffleFX_golden recipes tests/golden/recipes_v1.json\",");
    lines.add ("  \"note\": \"A change here means every existing seed may sound different. Bump the generator version.\",");
    lines.add ("  \"recipes\": [");

    juce::StringArray entries;

    for (int i = 0; i < numGoldenSeeds; ++i)
    {
        const auto seedValue = goldenSeed (i);
        const auto recipe = RecipeGenerator::generate (seedValue);

        juce::String entry;
        entry << "    { \"seed\": " << quoted (hex32 (seedValue))
              << ", \"text\": " << quoted (seed::toString (seedValue))
              << ", \"mode\": " << static_cast<int> (recipe.mode)
              << ", \"swing\": " << static_cast<int> (recipe.swing)
              << ", \"budgetUsed\": " << static_cast<int> (recipe.budgetUsed)
              << ", \"flags\": [" << (recipe.distPreFilter ? 1 : 0) << ", " << (recipe.delayPreReverb ? 1 : 0)
              << ", " << (recipe.contrastSkipped ? 1 : 0) << ", " << (recipe.delayMixExtended ? 1 : 0) << "],\n";

        entry << "      \"slots\": [";

        for (int s = 0; s < recipe.slotCount; ++s)
        {
            const auto& slot = recipe.slots[s];
            entry << (s > 0 ? ", " : "") << "[" << static_cast<int> (slot.mode) << ", "
                  << static_cast<int> (slot.position) << ", " << static_cast<int> (slot.length) << ", "
                  << static_cast<int> (slot.every) << ", " << static_cast<int> (slot.speed) << ", "
                  << static_cast<int> (slot.smooth) << "]";
        }

        entry << "],\n      \"order\": [";

        for (int o = 0; o < recipe.orderLength; ++o)
            entry << (o > 0 ? ", " : "") << quoted (info (static_cast<ModuleId> (recipe.order[o])).id);

        entry << "],\n      \"params\": {";

        bool first = true;

        for (int m = 0; m < numModules; ++m)
        {
            if (! recipe.modules[m].active)
                continue;

            const auto table = paramTable (static_cast<ModuleId> (m));

            if (table.count == 0)
                continue;

            entry << (first ? "" : ", ") << quoted (info (static_cast<ModuleId> (m)).id) << ": [";
            first = false;

            for (int prm = 0; prm < table.count; ++prm)
                entry << (prm > 0 ? ", " : "") << static_cast<int> (recipe.modules[m].params[prm]);

            entry << "]";
        }

        entry << "} }";

        if (i < numGoldenSeeds - 1)
            entry << ",";

        entries.add (entry);
    }

    lines.add (entries.joinIntoString ("\n"));
    lines.add ("  ]");
    lines.add ("}");

    return lines.joinIntoString ("\n") + "\n";
}

} // namespace

int main (int argc, char* argv[])
{
    const juce::StringArray args (argv + 1, argc - 1);

    if (args.size() != 2 || (args[0] != "hashes" && args[0] != "distributions" && args[0] != "recipes"))
    {
        std::fprintf (stderr, "usage: ShuffleFX_golden <hashes|distributions|recipes> <output.json>\n");
        return 1;
    }

    const auto content = args[0] == "hashes"        ? buildHashGolden()
                       : args[0] == "distributions" ? buildDistributionGolden()
                                                    : buildRecipeGolden();

    const juce::File output (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));

    if (! output.getParentDirectory().createDirectory())
    {
        std::fprintf (stderr, "cannot create %s\n", output.getParentDirectory().getFullPathName().toRawUTF8());
        return 1;
    }

    // Atomic write, like every other file this project produces (CLAUDE.md, Persistenz).
    juce::TemporaryFile temp (output);

    if (! temp.getFile().replaceWithText (content, false, false, "\n") || ! temp.overwriteTargetFileWithTemporary())
    {
        std::fprintf (stderr, "cannot write %s\n", output.getFullPathName().toRawUTF8());
        return 1;
    }

    std::printf ("wrote %s\n", output.getFullPathName().toRawUTF8());
    return 0;
}
