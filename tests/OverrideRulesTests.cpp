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

TEST_CASE ("Adding and removing are not locks", "[overrides]")
{
    // D-145: both hold for the result in front of the user. They bind the generator for this seed, and
    // neither asks for anything beyond it.
    Overrides stored;
    entryFor (stored, ModuleId::reverb).added = true;
    entryFor (stored, ModuleId::gate).removed = true;

    const auto previous = RecipeGenerator::generate (0x5EED0001u);
    const auto locks = locksFor (stored, previous);

    CHECK (locks.added[static_cast<int> (ModuleId::reverb)]);
    CHECK (! locks.locked[static_cast<int> (ModuleId::reverb)]);
    CHECK (locks.removed[static_cast<int> (ModuleId::gate)]);
    CHECK (! isLocked (stored, ModuleId::reverb));
    CHECK (! isLocked (stored, ModuleId::gate));
    CHECK (lockedCount (stored) == 0);
    CHECK (afterShuffle (stored) == Overrides {});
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

    INFO ("reverb was added by hand and is not on hold, so it is rolled like any other reel");
    CHECK (after.modules.find (info (ModuleId::reverb).id) == after.modules.end());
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
    toggleLock (stored, recipe, recipe, module);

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

    // Unlocking drops them again when the seed plays the same without them: they were there to serve the
    // lock, and keeping them would turn a lock quietly into a permanent edit.
    toggleLock (stored, recipe, recipe, module);

    CHECK (! look (stored, module).locked);
    CHECK (look (stored, module).params.empty());
}

TEST_CASE ("A module put in by hand stands last and starts fresh", "[overrides][add]")
{
    const auto recipe = RecipeGenerator::generate (0x5EED0004u);
    REQUIRE (! recipe.isActive (ModuleId::pitch));

    Overrides stored;
    add (stored, recipe, ModuleId::pitch);

    // Adding a module stores no values: they come from the sub-seed every time, which is what makes adding
    // the same one twice give the same result.
    CHECK (look (stored, ModuleId::pitch).params.empty());

    auto played = RecipeGenerator::generate (recipe.seed, locksFor (stored, recipe));
    applyOrder (played, stored);

    // The new reel is the last before Glue, and everything else stands where it stood (D-145).
    REQUIRE (played.orderLength == recipe.orderLength + 1);
    CHECK (played.order[played.orderLength - 2] == static_cast<std::uint8_t> (ModuleId::pitch));

    for (int i = 0; i < recipe.orderLength - 1; ++i)
        CHECK (played.order[i] == recipe.order[i]);

    // And removing then adding is not two flags at once.
    remove (stored, ModuleId::pitch);
    CHECK (! look (stored, ModuleId::pitch).added);
    CHECK (look (stored, ModuleId::pitch).removed);
}

TEST_CASE ("Letting go of a hold after a spin changes nothing that is heard", "[overrides][locks]")
{
    // The seed after a spin knows nothing of the held module. Dropping the hold on the spot put another
    // module on the reel; it has to stay until the next spin (D-145).
    auto released = 0;

    for (std::uint32_t n = 1; n < 40; ++n)
    {
        const auto before = RecipeGenerator::generate (0x5EED0000u + n);
        const auto module = static_cast<ModuleId> (before.order[0]);

        Overrides stored;
        toggleLock (stored, before, before, module);
        holdLocks (stored, before, before);
        stored = afterShuffle (stored);

        const auto next = seed::nextForShuffle (before.seed);
        auto rolled = RecipeGenerator::generate (next, locksFor (stored, before));
        applyOrder (rolled, stored);
        const auto effective = applyTo (rolled, stored);
        REQUIRE (effective.isActive (module));

        toggleLock (stored, rolled, effective, module);
        CHECK (lockedCount (stored) == 0);

        auto after = RecipeGenerator::generate (next, locksFor (stored, rolled));
        applyOrder (after, stored);
        const auto heard = applyTo (after, stored);

        INFO ("seed " << n << ", " << info (module).id);
        REQUIRE (heard.orderLength == effective.orderLength);

        for (int i = 0; i < heard.orderLength; ++i)
            CHECK (heard.order[i] == effective.order[i]);

        for (int p = 0; p < paramTable (module).count; ++p)
            CHECK (juce::exactlyEqual (paramValue (heard, module, p), paramValue (effective, module, p)));

        released += look (stored, module).released ? 1 : 0;
        CHECK (afterShuffle (stored) == Overrides {});
    }

    CHECK (released > 20);
}
