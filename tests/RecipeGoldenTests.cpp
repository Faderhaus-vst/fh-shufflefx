// The golden recipe file: 200 fixed seeds and the recipes this generator version produces for them.
//
// This is the contract that makes a seed mean something. A failure here is either a real regression or a
// deliberate change that requires bumping the generator version and regenerating the file with a reason in
// the commit message (CLAUDE.md 1.3).

#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#include "core/Hash.h"
#include "core/RecipeGenerator.h"

using namespace shufflefx;

namespace
{

juce::File goldenFile()
{
    return juce::File (SHUFFLEFX_GOLDEN_DIR).getChildFile ("recipes_v1.json");
}

ModuleId moduleFromId (const juce::String& id)
{
    for (int i = 0; i < numModules; ++i)
        if (id == info (static_cast<ModuleId> (i)).id)
            return static_cast<ModuleId> (i);

    FAIL ("unknown module id: " << id);
    return ModuleId::glue;
}

} // namespace

TEST_CASE ("Golden recipes match this build", "[recipe][golden]")
{
    const auto file = goldenFile();
    INFO ("golden file: " << file.getFullPathName());
    REQUIRE (file.existsAsFile());

    juce::var root;
    REQUIRE (juce::JSON::parse (file.loadFileAsString(), root).wasOk());
    REQUIRE (static_cast<int> (root["format"]) == 1);
    REQUIRE (static_cast<int> (root["generatorVersion"]) == currentGeneratorVersion);

    auto* recipes = root["recipes"].getArray();
    REQUIRE (recipes != nullptr);
    REQUIRE (recipes->size() == 200);

    for (const auto& expected : *recipes)
    {
        const auto seedValue = static_cast<std::uint32_t> (expected["seed"].toString().getHexValue64());
        INFO ("seed " << expected["text"].toString());

        // The stored text must decode back to the stored value, so the file is self-consistent.
        seed::Parsed parsed;
        REQUIRE (seed::parse (expected["text"].toString(), parsed) == seed::ParseResult::ok);
        REQUIRE (parsed.value == seedValue);

        const auto recipe = RecipeGenerator::generate (seedValue);

        REQUIRE (static_cast<int> (recipe.mode) == static_cast<int> (expected["mode"]));
        REQUIRE (static_cast<int> (recipe.swing) == static_cast<int> (expected["swing"]));
        REQUIRE (static_cast<int> (recipe.budgetUsed) == static_cast<int> (expected["budgetUsed"]));

        auto* flags = expected["flags"].getArray();
        REQUIRE (flags != nullptr);
        REQUIRE (flags->size() == 4);
        CHECK (recipe.distPreFilter    == (static_cast<int> ((*flags)[0]) != 0));
        CHECK (recipe.delayPreReverb   == (static_cast<int> ((*flags)[1]) != 0));
        CHECK (recipe.contrastSkipped  == (static_cast<int> ((*flags)[2]) != 0));
        CHECK (recipe.delayMixExtended == (static_cast<int> ((*flags)[3]) != 0));

        auto* slots = expected["slots"].getArray();
        REQUIRE (slots != nullptr);
        REQUIRE (static_cast<int> (recipe.slotCount) == slots->size());

        for (int s = 0; s < slots->size(); ++s)
        {
            auto* fields = (*slots)[s].getArray();
            REQUIRE (fields != nullptr);
            REQUIRE (fields->size() == 6);

            const auto& slot = recipe.slots[s];
            CHECK (static_cast<int> (slot.mode)     == static_cast<int> ((*fields)[0]));
            CHECK (static_cast<int> (slot.position) == static_cast<int> ((*fields)[1]));
            CHECK (static_cast<int> (slot.length)   == static_cast<int> ((*fields)[2]));
            CHECK (static_cast<int> (slot.every)    == static_cast<int> ((*fields)[3]));
            CHECK (static_cast<int> (slot.speed)    == static_cast<int> ((*fields)[4]));
            CHECK (static_cast<int> (slot.smooth)   == static_cast<int> ((*fields)[5]));
        }

        auto* order = expected["order"].getArray();
        REQUIRE (order != nullptr);
        REQUIRE (static_cast<int> (recipe.orderLength) == order->size());

        for (int o = 0; o < order->size(); ++o)
            CHECK (recipe.order[o] == static_cast<std::uint8_t> (moduleFromId ((*order)[o].toString())));

        auto* params = expected["params"].getDynamicObject();
        REQUIRE (params != nullptr);

        for (const auto& property : params->getProperties())
        {
            const auto m = moduleFromId (property.name.toString());
            INFO ("module " << property.name.toString());

            REQUIRE (recipe.isActive (m));

            auto* values = property.value.getArray();
            REQUIRE (values != nullptr);
            REQUIRE (values->size() == paramTable (m).count);

            for (int p = 0; p < values->size(); ++p)
                CHECK (recipe.param (m, p) == static_cast<std::uint16_t> (static_cast<int> ((*values)[p])));
        }
    }
}

TEST_CASE ("Generating the same seed twice gives the same recipe", "[recipe]")
{
    for (std::uint32_t seedValue : { 0u, 1u, 0x0BADC0DEu, 0x40000000u, 0x80000000u, 0xC0000000u, 0xFFFFFFFFu })
    {
        const auto a = RecipeGenerator::generate (seedValue);
        const auto b = RecipeGenerator::generate (seedValue);
        REQUIRE (a == b);
    }
}

TEST_CASE ("Switching mode keeps every other decision reachable", "[recipe]")
{
    // The lower thirty bits are the roll; only the mode bits change. The recipes must differ, but both must
    // be well formed (D-04).
    const std::uint32_t roll = 0x2ABCDEF0u;

    for (int m = 0; m < 4; ++m)
    {
        const auto recipe = RecipeGenerator::generate (seed::withMode (roll, static_cast<Mode> (m)));

        INFO ("mode " << toString (static_cast<Mode> (m)));
        REQUIRE (recipe.orderLength >= 1);
        CHECK (recipe.order[recipe.orderLength - 1] == static_cast<std::uint8_t> (ModuleId::glue));
        // The number of reels belongs to the roll, not to the mode (D-145).
        CHECK (recipe.orderLength - 1 == RecipeGenerator::reelCountOf (roll));
    }
}

TEST_CASE ("Rule invariants hold over ten thousand seeds per mode", "[recipe][rules]")
{
    // DESIGN.md 14, Limit-Regeln. Mirrors what tools/recipe_tool reports, but as a hard gate.
    for (int m = 0; m < 4; ++m)
    {
        const auto mode = static_cast<Mode> (m);
        INFO ("mode " << toString (mode));

        for (int i = 0; i < 10000; ++i)
        {
            const auto seedValue = seed::withMode (static_cast<std::uint32_t> (splitmix64 (static_cast<std::uint64_t> (i) + 1)), mode);
            const auto recipe = RecipeGenerator::generate (seedValue);

            int active = 0;
            bool classSeen[static_cast<int> (ModuleClass::none)] = {};

            for (int k = 0; k < numEffectModules; ++k)
            {
                if (! recipe.modules[k].active)
                    continue;

                ++active;
                const auto moduleClass = info (static_cast<ModuleId> (k)).moduleClass;

                if (! classAllowsSeveral (moduleClass))
                {
                    REQUIRE_FALSE (classSeen[static_cast<int> (moduleClass)]);
                    classSeen[static_cast<int> (moduleClass)] = true;
                }
            }

            REQUIRE (active == RecipeGenerator::reelCountOf (seedValue));
            REQUIRE (active >= RecipeGenerator::minReels);
            REQUIRE (active <= RecipeGenerator::maxReels);
            REQUIRE (recipe.orderLength == active + 1);
            REQUIRE (recipe.order[recipe.orderLength - 1] == static_cast<std::uint8_t> (ModuleId::glue));

            // Contrast rule: satisfied, or provably impossible (D-37).
            if (! recipe.contrastSkipped && active >= 2)
            {
                bool quiet = false;

                for (int k = 0; k < numEffectModules && ! quiet; ++k)
                    if (recipe.modules[k].active
                        && RecipeGenerator::intensityOf (recipe, static_cast<ModuleId> (k)) < 0.40)
                        quiet = true;

                REQUIRE (quiet);
            }
        }
    }
}
