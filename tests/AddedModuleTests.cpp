// What a module gets when the user adds it by hand (DESIGN.md 10.5, D-111 variant c).
//
// Three things have to hold, and the third is the one the user asked to see rather than discover:
// the values come from the sub-seed and not from defaults, they survive a save and reload, and they depend
// on which neighbours are active *at the moment of the click*.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "persist/StateChunk.h"

using namespace shufflefx;

namespace
{

/** A seed whose recipe leaves `wanted` out, so adding it is a real addition. */
std::uint32_t seedWithout (ModuleId wanted, ModuleId alsoActive)
{
    for (std::uint32_t value = 1; value < 20000; ++value)
    {
        const auto recipe = RecipeGenerator::generate (value);

        if (! recipe.isActive (wanted) && recipe.isActive (alsoActive))
            return value;
    }

    return 0;
}

} // namespace

TEST_CASE ("An added module gets the sub-seed values, not defaults", "[added]")
{
    const auto value = seedWithout (ModuleId::reverb, ModuleId::filter);
    REQUIRE (value != 0);

    auto recipe = RecipeGenerator::generate (value);
    REQUIRE (! recipe.isActive (ModuleId::reverb));

    RecipeGenerator::drawModule (recipe, value, ModuleId::reverb);

    CHECK (recipe.isActive (ModuleId::reverb));

    // Not all zero, which is what a default-constructed module would look like.
    auto anySet = false;

    for (int p = 0; p < paramTable (ModuleId::reverb).count; ++p)
        anySet = anySet || recipe.param (ModuleId::reverb, p) != 0;

    CHECK (anySet);

    // And the same call twice gives the same values: it is a function of the seed, not of a running state.
    auto again = RecipeGenerator::generate (value);
    RecipeGenerator::drawModule (again, value, ModuleId::reverb);

    for (int p = 0; p < paramTable (ModuleId::reverb).count; ++p)
        CHECK (recipe.param (ModuleId::reverb, p) == again.param (ModuleId::reverb, p));
}

TEST_CASE ("The values survive a save and a reload", "[added][persist]")
{
    // The user's requirement: adding a module, saving the project and loading it again has to give the
    // same values. Nothing is stored about them - what is stored is that the module was added, and the
    // draw is replayed from the seed - so this is really a test that the replay is stable.
    const auto value = seedWithout (ModuleId::reverb, ModuleId::filter);
    REQUIRE (value != 0);

    ChainState state;
    state.seed = seed::toString (value);
    state.overrides.modules[info (ModuleId::reverb).id].added = true;

    const auto json = persist::toJson (state);

    ChainState loaded;
    REQUIRE (persist::fromJson (json, loaded) == persist::ParseResult::ok);

    seed::Parsed parsed;
    REQUIRE (seed::parse (loaded.seed, parsed) == seed::ParseResult::ok);
    CHECK (parsed.value == value);
    CHECK (loaded.overrides.modules[info (ModuleId::reverb).id].added);

    // Replay on both sides and compare.
    auto before = RecipeGenerator::generate (value, overrides::locksFor (state.overrides, Recipe {}));
    auto after = RecipeGenerator::generate (parsed.value, overrides::locksFor (loaded.overrides, Recipe {}));

    RecipeGenerator::drawModule (before, value, ModuleId::reverb);
    RecipeGenerator::drawModule (after, parsed.value, ModuleId::reverb);

    for (int p = 0; p < paramTable (ModuleId::reverb).count; ++p)
    {
        INFO ("parameter " << p);
        REQUIRE (before.param (ModuleId::reverb, p) == after.param (ModuleId::reverb, p));
    }
}

TEST_CASE ("The order of the clicks changes what a module gets, and that is variant c", "[added]")
{
    // The case the user called out as the awkward one, and wanted tested rather than discovered.
    //
    // Add Reverb, then remove Delay, then add Delay back. The second time Delay is drawn, Reverb is active,
    // so the shared wet budget from 7.3 applies to it - and it did not the first time, because there was no
    // Reverb then. The same module ends up with different values depending on the order of the clicks.
    //
    // That follows from variant c and it is the price of not rewriting the modules that are already there.
    // What must not happen is the reverse: the existing Reverb keeping its value is the promise.
    // Searched for a seed where the shared budget actually bites: with a pair that already fits under 45
    // percent both orders agree, and the test would take the quiet branch and demonstrate nothing.
    const auto value = [] () -> std::uint32_t
    {
        for (std::uint32_t v = 1; v < 40000; ++v)
        {
            auto recipe = RecipeGenerator::generate (v);

            if (recipe.isActive (ModuleId::reverb) || ! recipe.isActive (ModuleId::delay))
                continue;

            RecipeGenerator::drawModule (recipe, v, ModuleId::reverb);

            if (paramValue (recipe, ModuleId::delay, 5) + paramValue (recipe, ModuleId::reverb, 5) > 0.45)
                return v;
        }

        return 0;
    }();

    REQUIRE (value != 0);

    const auto plain = RecipeGenerator::generate (value);
    REQUIRE (plain.isActive (ModuleId::delay));

    // First order: Delay is already there, Reverb is added to it.
    auto first = plain;
    RecipeGenerator::drawModule (first, value, ModuleId::reverb);

    const auto delayMixFirst = first.param (ModuleId::delay, 5);
    const auto reverbMixFirst = first.param (ModuleId::reverb, 5);

    // Adding Reverb must not have touched Delay - that is the whole point of variant c.
    CHECK (delayMixFirst == plain.param (ModuleId::delay, 5));

    // Second order: Delay is taken out and put back while Reverb is there.
    auto second = first;
    second.modules[static_cast<int> (ModuleId::delay)].active = false;
    RecipeGenerator::drawModule (second, value, ModuleId::delay);

    const auto delayMixSecond = second.param (ModuleId::delay, 5);

    INFO ("delay mix index first time " << delayMixFirst << ", after being re-added " << delayMixSecond
          << ", reverb mix " << reverbMixFirst);

    // Reverb, which was there already, is untouched by the re-add.
    CHECK (second.param (ModuleId::reverb, 5) == reverbMixFirst);

    // And Delay is now damped against Reverb where before it was not - unless the pair was already inside
    // the shared budget, in which case both orders agree and the test says so rather than failing.
    const auto sharedBudgetApplies = paramValue (first, ModuleId::delay, 5)
                                   + paramValue (first, ModuleId::reverb, 5) > 0.45;

    INFO ("shared budget applies: " << (sharedBudgetApplies ? "yes" : "no"));

    // The seed was chosen so that it does - otherwise this test would pass without showing anything.
    REQUIRE (sharedBudgetApplies);
    CHECK (delayMixSecond < delayMixFirst);
}
