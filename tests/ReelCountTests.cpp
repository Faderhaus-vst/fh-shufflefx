// The slot machine's rules (D-145): as many reels as modules, one to eight; a spin keeps their number; what is
// added by hand is not on hold; and a seed string carries a chain of any length.

#include <catch2/catch_test_macros.hpp>

#include "core/ChainState.h"
#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/SeedDelta.h"
#include "dsp/QualityCheck.h"
#include "persist/StateChunk.h"

using namespace shufflefx;

namespace
{

int countOf (const Recipe& recipe)
{
    auto count = 0;

    for (int m = 0; m < numEffectModules; ++m)
        count += recipe.isActive (static_cast<ModuleId> (m)) ? 1 : 0;

    return count;
}

std::uint32_t seedWithReels (int reels, std::uint32_t from = 0x5EED0000u)
{
    while (RecipeGenerator::reelCountOf (from) != reels)
        from = seed::nextForShuffle (from);

    return from;
}

} // namespace

TEST_CASE ("A shuffle keeps the number of reels, whatever it is", "[reels][shuffle]")
{
    quality::Pool pool;

    for (int reels = RecipeGenerator::minReels; reels <= RecipeGenerator::maxReels; ++reels)
    {
        auto value = seedWithReels (reels);
        auto standing = RecipeGenerator::generate (value);
        REQUIRE (countOf (standing) == reels);

        variety::History history;

        for (int spin = 0; spin < 3; ++spin)
        {
            value = quality::pickShuffle (value, history, Overrides {}, standing, pool);
            standing = RecipeGenerator::generate (value);

            INFO (reels << " reels, spin " << spin << ", " << seed::toString (value));
            CHECK (countOf (standing) == reels);
        }
    }
}

TEST_CASE ("A reel added by hand spins with the others, and the machine keeps it", "[reels][shuffle][add]")
{
    quality::Pool pool;
    const auto value = seedWithReels (4);
    auto recipe = RecipeGenerator::generate (value);
    Overrides stored;

    for (int m = 0; m < numEffectModules; ++m)
        if (! recipe.isActive (static_cast<ModuleId> (m)))
        {
            overrides::add (stored, recipe, static_cast<ModuleId> (m));
            break;
        }

    recipe = RecipeGenerator::generate (value, overrides::locksFor (stored, recipe));
    overrides::applyOrder (recipe, stored);
    REQUIRE (countOf (recipe) == 5);

    const auto kept = overrides::afterShuffle (stored);
    CHECK (kept == Overrides {});

    variety::History history;
    const auto next = quality::pickShuffle (value, history, kept, recipe, pool);
    CHECK (countOf (RecipeGenerator::generate (next, overrides::locksFor (kept, recipe))) == 5);
}

TEST_CASE ("A held reel counts, and the rest is filled up to the same number", "[reels][shuffle][locks]")
{
    for (int reels = 2; reels <= RecipeGenerator::maxReels; ++reels)
        for (std::uint32_t n = 0; n < 20; ++n)
        {
            const auto recipe = RecipeGenerator::generate (seedWithReels (reels, 0x71C0000u + n * 977u));

            Overrides stored;
            overrides::toggleLock (stored, recipe, recipe, static_cast<ModuleId> (recipe.order[0]));
            overrides::toggleLock (stored, recipe, recipe, static_cast<ModuleId> (recipe.order[1]));
            overrides::holdLocks (stored, recipe, recipe);
            stored = overrides::afterShuffle (stored);

            const auto next = seedWithReels (reels, seed::nextForShuffle (recipe.seed));
            const auto rolled = RecipeGenerator::generate (next, overrides::locksFor (stored, recipe));

            INFO (reels << " reels, " << seed::toString (recipe.seed) << " to " << seed::toString (next));
            CHECK (countOf (rolled) == reels);
            CHECK (rolled.isActive (static_cast<ModuleId> (recipe.order[0])));
            CHECK (rolled.isActive (static_cast<ModuleId> (recipe.order[1])));
        }
}

TEST_CASE ("A seed string carries eight held reels through a spin", "[reels][delta]")
{
    // The seed after the spin knows none of the held modules, so all of them travel as differences.
    const auto start = RecipeGenerator::generate (seedWithReels (8));

    Overrides stored;

    for (int i = 0; i < start.orderLength; ++i)
        if (static_cast<ModuleId> (start.order[i]) != ModuleId::glue)
            overrides::toggleLock (stored, start, start, static_cast<ModuleId> (start.order[i]));

    overrides::holdLocks (stored, start, start);
    stored = overrides::afterShuffle (stored);

    const auto next = seedWithReels (8, seed::nextForShuffle (start.seed));
    auto rolled = RecipeGenerator::generate (next, overrides::locksFor (stored, start));
    overrides::applyOrder (rolled, stored);
    const auto sent = overrides::applyTo (rolled, stored);
    REQUIRE (countOf (sent) == 8);

    const auto text = delta::toString (next, rolled, stored);
    delta::Parsed parsed;
    delta::ParseResult result {};
    REQUIRE (delta::fromString (text, parsed, result) == seed::ParseResult::ok);
    REQUIRE (result == delta::ParseResult::ok);

    auto received = RecipeGenerator::generate (parsed.seedValue, overrides::locksFor (parsed.overrides, Recipe {}));
    overrides::applyOrder (received, parsed.overrides);
    received = overrides::applyTo (received, parsed.overrides);

    INFO (text);
    REQUIRE (received.orderLength == sent.orderLength);

    for (int i = 0; i < sent.orderLength; ++i)
        CHECK (received.order[i] == sent.order[i]);

    for (int m = 0; m < numEffectModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);

        if (! sent.isActive (module) || module == ModuleId::time)
            continue;

        for (int p = 0; p < paramTable (module).count; ++p)
        {
            INFO (info (module).id << " " << paramTable (module).specs[p].name);

            if (paramTable (module).specs[p].kind == ParamKind::choice)
            {
                CHECK (received.param (module, p) == sent.param (module, p));
            }
            else
            {
                const auto range = delta::editRange (sent, module, p);
                CHECK (std::abs (paramValue (received, module, p) - paramValue (sent, module, p))
                       <= (range.maximum - range.minimum) * 0.02);
            }
        }
    }
}

TEST_CASE ("The style for the next spin is part of the state and changes nothing that plays", "[reels][state]")
{
    ChainState state;
    state.seed = seed::toString (seedWithReels (3));
    state.nextMode = Mode::dirty;

    ChainState loaded;
    REQUIRE (persist::fromJson (persist::toJson (state), loaded) == persist::ParseResult::ok);
    CHECK (loaded == state);
    CHECK (loaded.nextMode == Mode::dirty);
    CHECK (loaded.seed == state.seed);
}
