// What the stored overrides mean when the user shuffles (DESIGN.md 10.2 to 10.5).
//
// Every line of that table is a rule somebody will otherwise reimplement slightly differently in the GUI,
// so each one is pinned here against the function that decides it.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/Seed.h"

using namespace shufflefx;
using namespace shufflefx::overrides;

namespace
{

ModuleOverride& entryFor (Overrides& o, ModuleId module)
{
    return o.modules[info (module).id];
}

/** A read of the map that does not need it to be non-const. */
const ModuleOverride& look (const Overrides& o, ModuleId module)
{
    static const ModuleOverride none;
    const auto entry = o.modules.find (info (module).id);
    return entry == o.modules.end() ? none : entry->second;
}

} // namespace

TEST_CASE ("Adding and removing are implicit locks", "[overrides]")
{
    // DESIGN.md 10.2: a module the user added stays and is implicitly locked; one they removed stays out
    // and is implicitly locked. Neither is an explicit lock, and both bind the generator the same way.
    Overrides stored;
    entryFor (stored, ModuleId::reverb).added = true;
    entryFor (stored, ModuleId::gate).removed = true;

    const auto previous = RecipeGenerator::generate (0x5EED0001u);
    const auto locks = locksFor (stored, previous);

    CHECK (locks.added[static_cast<int> (ModuleId::reverb)]);
    CHECK (locks.locked[static_cast<int> (ModuleId::reverb)]);
    CHECK (locks.removed[static_cast<int> (ModuleId::gate)]);
}

TEST_CASE ("A lock asks for the slot the module has now", "[overrides]")
{
    // There is no other position the user can have meant: they locked what they were looking at.
    const auto previous = RecipeGenerator::generate (0x5EED0002u);

    REQUIRE (previous.orderLength > 1);
    const auto module = static_cast<ModuleId> (previous.order[0]);

    Overrides stored;
    entryFor (stored, module).locked = true;

    const auto locks = locksFor (stored, previous);
    CHECK (locks.position[static_cast<int> (module)] == 0);

    // And a module nobody touched carries no position at all.
    for (int i = 0; i < numModules; ++i)
        if (static_cast<ModuleId> (i) != module)
            CHECK (locks.position[i] == -1);
}

TEST_CASE ("Bypass does not survive a shuffle", "[overrides]")
{
    // DESIGN.md 10.2 and D-29.4: bypass is project state, not an override. It is the one flag the shuffle
    // clears, and it is cleared for locked modules too - a lock is about what the seed may change, and
    // bypass was never the seed's to begin with.
    Overrides stored;
    entryFor (stored, ModuleId::delay).bypassed = true;
    entryFor (stored, ModuleId::filter).bypassed = true;
    entryFor (stored, ModuleId::filter).locked = true;

    const auto after = afterShuffle (stored);

    CHECK (! look (after, ModuleId::filter).bypassed);
    CHECK (after.modules.find (info (ModuleId::delay).id) == after.modules.end());
    CHECK (look (after, ModuleId::filter).locked);
}

TEST_CASE ("Edited values survive only under a lock", "[overrides]")
{
    // The line that is easiest to get backwards. An unlocked module is rolled again and its override falls
    // away; keeping the values would leave a shuffle that shuffled everything except the part the user had
    // touched, which is the opposite of what the button says.
    Overrides stored;
    entryFor (stored, ModuleId::delay).params["Feedback"] = 0.8;
    entryFor (stored, ModuleId::filter).params["Cutoff"] = 1200.0;
    entryFor (stored, ModuleId::filter).locked = true;
    entryFor (stored, ModuleId::reverb).params["Size"] = 0.5;
    entryFor (stored, ModuleId::reverb).added = true;

    const auto after = afterShuffle (stored);

    INFO ("delay is unlocked, so its edit lapses");
    CHECK (after.modules.find (info (ModuleId::delay).id) == after.modules.end());

    INFO ("filter is locked, so its edit stays");
    CHECK (look (after, ModuleId::filter).params.count ("Cutoff") == 1);

    INFO ("reverb was added by hand, which is an implicit lock, so its edit stays too");
    CHECK (look (after, ModuleId::reverb).params.count ("Size") == 1);
}

TEST_CASE ("A displaced lock is reported rather than hidden", "[overrides][locks]")
{
    // DESIGN.md 8 after D-113: a lock yields to the precedence rules, so it can be moved - and the GUI has
    // to show that. This is the question it asks.
    const auto value = [
    ]
    {
        for (std::uint32_t raw = 1; raw < 80000; ++raw)
        {
            const auto v = seed::withMode (raw / 4, static_cast<Mode> (raw % 4));
            const auto r = RecipeGenerator::generate (v);

            if (r.isActive (ModuleId::time) && r.isActive (ModuleId::delay) && r.mode != Mode::chaos)
                return v;
        }

        return 0u;
    }();

    REQUIRE (value != 0);

    // Build a "previous" in which Time sits behind Delay, which the rules forbid, then lock it there.
    auto previous = RecipeGenerator::generate (value);

    for (int i = 0; i < previous.orderLength; ++i)
        if (previous.order[i] == static_cast<std::uint8_t> (ModuleId::time))
        {
            std::swap (previous.order[i], previous.order[previous.orderLength - 2]);
            break;
        }

    Overrides stored;
    entryFor (stored, ModuleId::time).locked = true;

    const auto result = RecipeGenerator::generate (value, locksFor (stored, previous));

    INFO ("the rule moved Time, so the lock was not honoured and the GUI must say so");
    CHECK (! lockWasHonoured (stored, previous, result, ModuleId::time));

    // A module nobody locked never counts as denied.
    CHECK (lockWasHonoured (stored, previous, result, ModuleId::filter));
}

TEST_CASE ("Locking stores the values, unlocking drops them", "[overrides][locks]")
{
    // DESIGN.md 10.2 after D-112: a lock holds membership and position, and it holds the *values* only if
    // they are stored. So locking stores them - otherwise the padlock keeps the module in the chain and
    // lets the next shuffle give it a different sound, which is not what a padlock means.
    const auto recipe = RecipeGenerator::generate (0x5EED0003u);

    ModuleId module = ModuleId::glue;

    for (int i = 0; i < numEffectModules; ++i)
        if (recipe.isActive (static_cast<ModuleId> (i)))
        {
            module = static_cast<ModuleId> (i);
            break;
        }

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    toggleLock (stored, recipe, module);

    const auto table = paramTable (module);
    REQUIRE (table.count > 0);

    INFO ("locking " << info (module).id << " stores " << look (stored, module).params.size()
          << " of " << table.count << " values");

    CHECK (look (stored, module).locked);
    CHECK (static_cast<int> (look (stored, module).params.size()) == table.count);

    // And they are the values the recipe actually has, not zeroes.
    CHECK (juce::exactlyEqual (look (stored, module).params.at (table.specs[0].name),
                               paramValue (recipe, module, 0)));

    // A locked module survives a shuffle with its values (the rule from the table above).
    CHECK (! afterShuffle (stored).modules.empty());

    // Unlocking drops them again: they were there to serve the lock, and keeping them would turn a lock
    // quietly into a permanent edit.
    toggleLock (stored, recipe, module);

    CHECK (! look (stored, module).locked);
    CHECK (look (stored, module).params.empty());
}

TEST_CASE ("Removing and adding are the implicit kind of lock", "[overrides][locks]")
{
    // The GUI shows implicit locks dimmed and lets one click release them (DESIGN.md 10.2), so it has to be
    // able to tell the two apart.
    const auto recipe = RecipeGenerator::generate (0x5EED0004u);

    Overrides stored;
    remove (stored, ModuleId::gate);
    add (stored, ModuleId::reverb);
    toggleLock (stored, recipe, ModuleId::filter);

    CHECK (isLocked (stored, ModuleId::gate));
    CHECK (isImplicitLock (stored, ModuleId::gate));

    CHECK (isLocked (stored, ModuleId::reverb));
    CHECK (isImplicitLock (stored, ModuleId::reverb));

    CHECK (isLocked (stored, ModuleId::filter));
    CHECK (! isImplicitLock (stored, ModuleId::filter));

    CHECK (! isLocked (stored, ModuleId::delay));

    // Adding a module stores no values: they come from the sub-seed every time, which is what makes adding
    // the same one twice give the same result.
    CHECK (look (stored, ModuleId::reverb).params.empty());

    // And removing then adding is not two flags at once.
    remove (stored, ModuleId::reverb);
    CHECK (! look (stored, ModuleId::reverb).added);
    CHECK (look (stored, ModuleId::reverb).removed);
}
