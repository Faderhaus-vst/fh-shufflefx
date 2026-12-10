// What a lock does to the chain order (DESIGN.md 8, 10.2, D-113 which reverses D-42).
//
// Two levels, and the whole point is the difference between them: a lock asks for a position and yields to
// a rule; deliberately moving a module is an override and outranks the rule. This file pins the first.

#include <catch2/catch_test_macros.hpp>

#include "core/RecipeGenerator.h"
#include "core/Seed.h"

using namespace shufflefx;

namespace
{

int positionOf (const Recipe& recipe, ModuleId module)
{
    for (int i = 0; i < recipe.orderLength; ++i)
        if (recipe.order[i] == static_cast<std::uint8_t> (module))
            return i;

    return -1;
}

/** A seed whose recipe has all of `wanted` active and at least `minimumLength` modules besides Glue.

    Searched rather than assumed - a hand-picked seed that stops matching after a generator change would
    make this test lie quietly. The length is part of the search for the same reason: version 4 moved the
    first matching seed to one with two modules, and the test then failed on a precondition instead of
    silently checking a chain too short to have an interesting slot. */
std::uint32_t seedWith (std::initializer_list<ModuleId> wanted, int minimumLength = 0)
{
    // Every mode: since D-143 each mode draws from its own chain archetypes, and some pairs only meet in one.
    for (std::uint32_t raw = 1; raw < 80000; ++raw)
    {
        const auto value = seed::withMode (raw / 4, static_cast<Mode> (raw % 4));
        const auto recipe = RecipeGenerator::generate (value);
        auto all = recipe.orderLength - 1 >= minimumLength;

        for (auto module : wanted)
            all = all && recipe.isActive (module);

        if (all)
            return value;
    }

    return 0;
}

} // namespace

TEST_CASE ("A locked module goes to the slot it remembers", "[order][locks]")
{
    const auto value = seedWith ({ ModuleId::filter, ModuleId::character }, 3);
    REQUIRE (value != 0);

    const auto plain = RecipeGenerator::generate (value);
    const auto length = plain.orderLength - 1;      // without Glue, which is always last
    REQUIRE (length >= 3);

    // Ask for a slot the module is not already in, and one no rule has an opinion about: Character has no
    // precedence constraint of its own.
    const auto was = positionOf (plain, ModuleId::character);
    const auto wanted = was == 0 ? 1 : 0;

    RecipeGenerator::Locks locks;
    locks.locked[static_cast<int> (ModuleId::character)] = true;
    locks.position[static_cast<int> (ModuleId::character)] = wanted;

    const auto locked = RecipeGenerator::generate (value, locks);

    INFO ("character was at " << was << ", asked for " << wanted
          << ", got " << positionOf (locked, ModuleId::character));

    CHECK (positionOf (locked, ModuleId::character) == wanted);
}

TEST_CASE ("A rule moves a locked module out of the way", "[order][locks]")
{
    // The reversal of D-42, and the reason for it: "Time before the room" exists because the result
    // usually sounds bad otherwise. Locking Time behind the room must not switch it off.
    const auto value = seedWith ({ ModuleId::time, ModuleId::delay });
    REQUIRE (value != 0);

    const auto plain = RecipeGenerator::generate (value);
    REQUIRE (plain.mode != Mode::chaos);        // the rule does not apply in Chaos

    const auto delayAt = positionOf (plain, ModuleId::delay);
    REQUIRE (delayAt >= 0);

    // Pin Time behind Delay, which the rule forbids outside Chaos.
    RecipeGenerator::Locks locks;
    locks.locked[static_cast<int> (ModuleId::time)] = true;
    locks.position[static_cast<int> (ModuleId::time)] = plain.orderLength - 2;

    const auto locked = RecipeGenerator::generate (value, locks);

    const auto timeAt = positionOf (locked, ModuleId::time);
    const auto roomAt = positionOf (locked, ModuleId::delay);

    INFO ("time at " << timeAt << ", delay at " << roomAt << " (time was asked for "
          << (plain.orderLength - 2) << ")");

    REQUIRE (timeAt >= 0);
    REQUIRE (roomAt >= 0);
    CHECK (timeAt < roomAt);
}

TEST_CASE ("Glue stays last even when something is locked into its slot", "[order][locks]")
{
    // Rule 1 is the one exception that survived the reversal: Glue is the last link and no lock changes it.
    const auto value = seedWith ({ ModuleId::filter });
    REQUIRE (value != 0);

    const auto plain = RecipeGenerator::generate (value);

    RecipeGenerator::Locks locks;
    locks.locked[static_cast<int> (ModuleId::filter)] = true;
    locks.position[static_cast<int> (ModuleId::filter)] = plain.orderLength - 1;   // Glue's slot

    const auto locked = RecipeGenerator::generate (value, locks);

    CHECK (locked.order[locked.orderLength - 1] == static_cast<std::uint8_t> (ModuleId::glue));
}

TEST_CASE ("Two locks on one slot do not displace each other", "[order][locks]")
{
    const auto value = seedWith ({ ModuleId::filter, ModuleId::character }, 3);
    REQUIRE (value != 0);

    RecipeGenerator::Locks locks;
    locks.locked[static_cast<int> (ModuleId::filter)] = true;
    locks.position[static_cast<int> (ModuleId::filter)] = 0;
    locks.locked[static_cast<int> (ModuleId::character)] = true;
    locks.position[static_cast<int> (ModuleId::character)] = 0;

    const auto locked = RecipeGenerator::generate (value, locks);

    // Both are still in the chain, and each has exactly one slot.
    CHECK (positionOf (locked, ModuleId::filter) >= 0);
    CHECK (positionOf (locked, ModuleId::character) >= 0);
    CHECK (positionOf (locked, ModuleId::filter) != positionOf (locked, ModuleId::character));
}

TEST_CASE ("A module added by hand may push the chain past the mode's limit", "[generator][overrides]")
{
    // DESIGN.md 10.3: the limit is a rule for the generator, not for the user. The footer already shows
    // "6/4" in a warning colour when it happens - but nothing checked that it *can* happen, so the promise
    // was a sentence in the spec and a display with nothing behind it.
    //
    // **The mechanism is not the one it looks like**, and the mutation probe is what said so. Clamping
    // `target` back to the mode's limit after the pinned modules are placed changes nothing: they were
    // already taken, and the clamp only stops the generator adding *more*. What carries 10.3 is that the
    // pinned modules are taken unconditionally, before the loop and before any limit is consulted -
    // putting `active < limits.maxModules` on that line is what makes this test red.
    //
    // Neither mentions a number, so the test keeps holding when the distribution changes.
    for (std::uint32_t seed = 0; seed < 64; ++seed)
    {
        const auto plain = RecipeGenerator::generate (seed);
        const auto limits = RecipeGenerator::limitsFor (plain.mode);

        RecipeGenerator::Locks locks;
        auto added = 0;

        // Pin in everything the recipe does not have, one per class so the class rule cannot be the
        // reason it is refused, and Raum twice because that is the documented exception (DESIGN.md 7.3).
        bool classTaken[static_cast<int> (ModuleClass::none)] = {};

        for (int i = 0; i < numEffectModules; ++i)
            if (plain.isActive (static_cast<ModuleId> (i)))
            {
                const auto moduleClass = info (static_cast<ModuleId> (i)).moduleClass;

                if (moduleClass != ModuleClass::raum)
                    classTaken[static_cast<int> (moduleClass)] = true;
            }

        for (int i = 0; i < numEffectModules && added < 4; ++i)
        {
            const auto module = static_cast<ModuleId> (i);
            const auto moduleClass = info (module).moduleClass;

            if (plain.isActive (module) || classTaken[static_cast<int> (moduleClass)])
                continue;

            if (moduleClass != ModuleClass::raum)
                classTaken[static_cast<int> (moduleClass)] = true;

            locks.added[i] = true;
            ++added;
        }

        if (added == 0)
            continue;

        const auto bigger = RecipeGenerator::generate (seed, locks);

        auto active = 0;

        for (int i = 0; i < numEffectModules; ++i)
            active += bigger.isActive (static_cast<ModuleId> (i)) ? 1 : 0;

        // Every pinned module is in, whatever the limit and whatever the budget say.
        for (int i = 0; i < numEffectModules; ++i)
            if (locks.added[i])
            {
                INFO ("seed " << seed << ", pinned " << info (static_cast<ModuleId> (i)).id);
                CHECK (bigger.isActive (static_cast<ModuleId> (i)));
            }

        INFO ("seed " << seed << ": " << active << " modules against a limit of " << limits.maxModules);
        CHECK (active >= added);

        // And at least one seed has to actually exceed the limit, or this test is checking nothing.
        if (active > limits.maxModules)
            SUCCEED();
    }

    // The claim above is per seed; this one is about the run. Pinning four modules into a Subtle recipe
    // whose limit is three has to produce a chain longer than three somewhere in sixty-four seeds.
    auto exceeded = 0;

    for (std::uint32_t seed = 0; seed < 64; ++seed)
    {
        const auto plain = RecipeGenerator::generate (seed);
        const auto limits = RecipeGenerator::limitsFor (plain.mode);

        RecipeGenerator::Locks locks;
        bool classTaken[static_cast<int> (ModuleClass::none)] = {};

        for (int i = 0; i < numEffectModules; ++i)
            if (plain.isActive (static_cast<ModuleId> (i)))
            {
                const auto moduleClass = info (static_cast<ModuleId> (i)).moduleClass;

                if (moduleClass != ModuleClass::raum)
                    classTaken[static_cast<int> (moduleClass)] = true;
            }

        auto added = 0;

        for (int i = 0; i < numEffectModules && added < 4; ++i)
        {
            const auto module = static_cast<ModuleId> (i);
            const auto moduleClass = info (module).moduleClass;

            if (plain.isActive (module) || classTaken[static_cast<int> (moduleClass)])
                continue;

            if (moduleClass != ModuleClass::raum)
                classTaken[static_cast<int> (moduleClass)] = true;

            locks.added[i] = true;
            ++added;
        }

        const auto bigger = RecipeGenerator::generate (seed, locks);
        auto active = 0;

        for (int i = 0; i < numEffectModules; ++i)
            active += bigger.isActive (static_cast<ModuleId> (i)) ? 1 : 0;

        exceeded += active > limits.maxModules ? 1 : 0;
    }

    INFO (exceeded << " of 64 seeds ended up longer than their mode allows");
    CHECK (exceeded > 0);
}
