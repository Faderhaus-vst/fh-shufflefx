// What a shuffle keeps and what it lets go (D-142), walked through the way the processor does it.
//
//   1. Removing a module holds for the result in front of the user only: the next shuffle may draw it again.
//   2. A lock means "not rolled again": the module keeps its type and values through a shuffle, and the user
//      can still drag it and edit it - the shuffle leaves it at the user's place with the user's values.
//   3. The unlocked modules are ordered anew by a shuffle, even after a drag.
//   4. A colour module is an ordinary module: it can be edited, moved, locked and removed.
//   5. Undo, redo and the project state carry all of it.
//
// The processor itself cannot be built here (it needs the plugin build's defines), so `Session` repeats its
// steps exactly - `refreshRecipe`, `shuffle` and the rack's actions - on the same functions it calls.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "dsp/QualityCheck.h"
#include "core/SeedDelta.h"
#include "core/UndoHistory.h"
#include "core/Variety.h"
#include "dsp/RecipeApplier.h"
#include "dsp/colour/ColourModule.h"
#include "gui/ModuleModel.h"
#include "persist/StateChunk.h"

#include <cmath>

using namespace shufflefx;

namespace
{

/** The processor's chain logic, step for step (PluginProcessor.cpp: refreshRecipe, shuffle, the actions). */
struct Session
{
    std::uint32_t seedValue = 0;
    ChainState state;
    Recipe recipe, effective;
    variety::History history;
    quality::Pool checker;
    UndoHistory undo;

    explicit Session (std::uint32_t seed)
    {
        seedValue = seed;
        state.seed = seed::toString (seedValue);
        recipe = RecipeGenerator::generate (seedValue);
        refresh();
        undo.reset (state);
    }

    void refresh()
    {
        const auto locks = overrides::locksFor (state.overrides, recipe);
        recipe = RecipeGenerator::generate (seedValue, locks);
        overrides::applyOrder (recipe, state.overrides);
        effective = overrides::applyTo (recipe, state.overrides);

        if (overrides::holdLocks (state.overrides, recipe, effective))
            effective = overrides::applyTo (recipe, state.overrides);
    }

    void record() { undo.record (state); }

    void shuffle()
    {
        const auto kept = overrides::afterShuffle (state.overrides);
        seedValue = quality::pickShuffle (seedValue, history, kept, recipe, checker);

        state.seed = seed::toString (seedValue);
        state.overrides = kept;
        refresh();
        record();
    }

    void remove (ModuleId m)    { overrides::remove (state.overrides, m); refresh(); record(); }
    void add (ModuleId m)       { overrides::add (state.overrides, recipe, m); refresh(); record(); }
    void restore (ModuleId m)   { overrides::restore (state.overrides, seedValue, recipe, m); refresh(); record(); }
    void lock (ModuleId m)      { overrides::toggleLock (state.overrides, recipe, effective, m); refresh(); record(); }
    void move (ModuleId m, int to) { overrides::reorder (state.overrides, recipe, m, to); refresh(); record(); }
    void set (ModuleId m, const char* name, double value)
    {
        overrides::setParam (state.overrides, m, name, value);
        refresh();
        record();
    }

    void apply (const ChainState& s)
    {
        state = s;
        seed::Parsed parsed;

        if (seed::parse (state.seed, parsed) == seed::ParseResult::ok)
            seedValue = parsed.value;

        refresh();
    }

    void stepBack()    { apply (undo.undo()); }
    void stepForward() { apply (undo.redo()); }

    /** The place in the chain without Glue, or -1. */
    int placeOf (ModuleId m) const
    {
        int place = 0;

        for (int i = 0; i < effective.orderLength; ++i)
        {
            const auto entry = static_cast<ModuleId> (effective.order[i]);

            if (entry == m)
                return place;

            if (entry != ModuleId::glue)
                ++place;
        }

        return -1;
    }

    int effectCount() const { return effective.orderLength - 1; }
};

/** A seed whose chain has `module` and at least `minimum` effect modules, along the shuffle walk. */
std::uint32_t seedWith (ModuleId module, int minimum = 1, std::uint32_t start = 0x2A6B1D07u)
{
    auto value = seed::withMode (start, Mode::chaos);

    for (int i = 0; i < 5000; ++i)
    {
        const auto recipe = RecipeGenerator::generate (value);

        if (recipe.isActive (module) && recipe.orderLength - 1 >= minimum)
            return value;

        value = seed::nextForShuffle (value);
    }

    FAIL ("no seed found");
    return value;
}

const ModuleOverride* entryOf (const Session& s, ModuleId m)
{
    const auto found = s.state.overrides.modules.find (info (m).id);
    return found == s.state.overrides.modules.end() ? nullptr : &found->second;
}

constexpr ModuleId colourModules[] = { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion };

} // namespace

TEST_CASE ("A removed module stays out for this seed and may come back on the next shuffle", "[hold]")
{
    for (const auto module : { ModuleId::reverb, ModuleId::grain, ModuleId::lofi })
    {
        INFO ("module " << info (module).id);
        Session session (seedWith (module, 3));
        REQUIRE (session.effective.isActive (module));

        // A lock on it first: removing takes the lock with it.
        session.lock (module);
        session.remove (module);
        CHECK_FALSE (session.effective.isActive (module));
        CHECK_FALSE (session.recipe.isActive (module));

        // Within the same seed it stays out, whatever else happens to the chain.
        const auto other = static_cast<ModuleId> (session.effective.order[0]);
        session.lock (other);
        CHECK_FALSE (session.effective.isActive (module));
        session.lock (other);

        // The next shuffle forgets the removal ...
        session.shuffle();
        const auto* entry = entryOf (session, module);
        CHECK ((entry == nullptr || (! entry->removed && ! entry->locked)));

        // ... so the module is drawn again as soon as a seed wants it.
        bool cameBack = session.effective.isActive (module);

        for (int i = 0; i < 80 && ! cameBack; ++i)
        {
            session.shuffle();
            cameBack = session.effective.isActive (module);
        }

        CHECK (cameBack);
    }
}

TEST_CASE ("Removing leaves the slot empty and restoring gives the same chain back, unlocked", "[hold][restore]")
{
    for (std::uint32_t k = 0; k < 200; ++k)
    {
        Session session (0x5EED0000u + k * 7919u);
        const auto before = session.effective;

        for (int m = 0; m < numEffectModules; ++m)
        {
            const auto module = static_cast<ModuleId> (m);

            if (! before.isActive (module))
                continue;

            INFO ("seed " << session.seedValue << ", module " << info (module).id);
            session.remove (module);

            // Nothing takes its place, and nobody else leaves.
            for (int other = 0; other < numEffectModules; ++other)
                CHECK (session.effective.isActive (static_cast<ModuleId> (other))
                       == (other != m && before.isActive (static_cast<ModuleId> (other))));

            CHECK (session.effective.orderLength == before.orderLength - 1);

            session.restore (module);
            CHECK (session.effective == before);
            CHECK_FALSE (overrides::isLocked (session.state.overrides, module));
            CHECK (session.state.overrides == Overrides {});
        }
    }
}

TEST_CASE ("A module restored next to an added one is there, unlocked, and the next shuffle may drop it", "[hold][restore]")
{
    Session session (seedWith (ModuleId::reverb, 3));
    ModuleId added = ModuleId::glue;

    for (int m = 0; m < numEffectModules && added == ModuleId::glue; ++m)
        if (! session.effective.isActive (static_cast<ModuleId> (m)))
            added = static_cast<ModuleId> (m);

    REQUIRE (added != ModuleId::glue);

    session.remove (ModuleId::reverb);
    session.add (added);
    session.restore (ModuleId::reverb);

    CHECK (session.effective.isActive (ModuleId::reverb));
    CHECK (session.effective.isActive (added));
    CHECK_FALSE (overrides::isLocked (session.state.overrides, ModuleId::reverb));
    CHECK_FALSE (overrides::isLocked (session.state.overrides, added));

    // The added one is not in the seed: restoring has to bring it back by itself, and still without a lock.
    session.remove (added);
    CHECK_FALSE (session.effective.isActive (added));
    session.restore (added);
    CHECK (session.effective.isActive (added));
    CHECK_FALSE (overrides::isLocked (session.state.overrides, added));
    CHECK (overrides::lockedCount (session.state.overrides) == 0);

    // The project state carries it.
    ChainState loaded;
    REQUIRE (persist::fromJson (persist::toJson (session.state), loaded) == persist::ParseResult::ok);
    CHECK (loaded == session.state);

    // Not a lock: the shuffle holds nothing.
    CHECK (overrides::afterShuffle (session.state.overrides) == Overrides {});
}

TEST_CASE ("A locked module keeps the user's place and values through shuffles", "[hold]")
{
    // A colour module and a classic one, each locked, dragged to the end and edited by hand.
    for (const auto module : { ModuleId::tone, ModuleId::delay })
    {
        INFO ("module " << info (module).id);
        Session session (seedWith (module, 4));
        REQUIRE (session.effective.isActive (module));

        session.lock (module);

        // Dragged to the end of the chain (an insertion point after everything).
        session.move (module, session.effectCount());
        const auto place = session.placeOf (module);
        REQUIRE (place == session.effectCount() - 1);

        // Edited by hand: the mix and, for the colour module, the effect itself.
        session.set (module, "Mix", 0.33);

        if (isColourModule (module))
            session.set (module, "Type", 2.0);       // Resonator

        const auto beforeShuffle = session.effective.modules[static_cast<int> (module)];

        for (int step = 0; step < 12; ++step)
        {
            session.shuffle();
            INFO ("shuffle " << step << " seed " << session.state.seed);

            REQUIRE (session.effective.isActive (module));

            // The user's values, not the new seed's.
            CHECK (std::abs (paramValue (session.effective, module, gui::model::indexOfParam (module, "Mix")) - 0.33) < 1.0e-9);

            if (isColourModule (module))
                CHECK (session.effective.param (module, colourParam::type) == 2);

            // Every rolled value of the module is held, not only the edited ones.
            auto reference = session.effective;
            reference.modules[static_cast<int> (module)] = beforeShuffle;

            for (int p = 0; p < paramTable (module).count; ++p)
                CHECK (std::abs (paramValue (session.effective, module, p) - paramValue (reference, module, p)) < 1.0e-9);

            // The user's place: where it was dragged, or the end when the new chain is shorter.
            CHECK (session.placeOf (module) == juce::jmin (place, session.effectCount() - 1));
        }

        // Still editable and still movable while locked.
        session.set (module, "Mix", 0.5);
        CHECK (std::abs (paramValue (session.effective, module, gui::model::indexOfParam (module, "Mix")) - 0.5) < 1.0e-9);
        session.move (module, 0);
        CHECK (session.placeOf (module) == 0);
        session.shuffle();
        CHECK (session.placeOf (module) == 0);
        CHECK (std::abs (paramValue (session.effective, module, gui::model::indexOfParam (module, "Mix")) - 0.5) < 1.0e-9);
    }
}

TEST_CASE ("A shuffle orders the unlocked modules anew, even after a drag", "[hold]")
{
    Session session (seedWith (ModuleId::reverb, 4));
    const auto module = static_cast<ModuleId> (session.effective.order[0]);

    session.move (module, session.effectCount());
    CHECK_FALSE (session.state.overrides.order.empty());

    session.shuffle();
    CHECK (session.state.overrides.order.empty());
}

TEST_CASE ("A colour module is editable in the chain like any other", "[hold][colour]")
{
    Session session (seedWith (ModuleId::lofi, 2));
    const auto module = ModuleId::lofi;
    const auto rolledType = session.effective.param (module, colourParam::type);
    const auto newType = (rolledType + 1) % colourTypesOf (module).count;

    session.set (module, "Type", newType);
    session.set (module, "A", 0.9);
    session.set (module, "Key", 4.0);

    CHECK (session.effective.param (module, colourParam::type) == newType);
    CHECK (std::abs (paramValue (session.effective, module, colourParam::a) - 0.9) < 1.0e-9);
    CHECK (session.effective.param (module, colourParam::key) == 4);

    // The panel names the macros after the effect that now plays, and shows it in the variant line.
    const auto fields = gui::model::buildFields (session.effective, session.recipe, module, &session.state.overrides, 1.0);
    const auto fx = colourFxFor (module, newType);
    REQUIRE (fields.size() == static_cast<size_t> (colourParam::count));
    CHECK (fields[colourParam::a].label == juce::String (info (fx).paramA).toUpperCase());
    CHECK (fields[colourParam::a].edited);
    CHECK (gui::model::variantText (session.effective, module).startsWith (info (fx).name));

    // And the module in the engine plays it.
    ColourModule unit (module);
    unit.prepare (48000.0, 512, 2);
    unit.setParams (RecipeApplier::apply (session.effective, module, 1.0));
    CHECK (unit.getEffect() == fx);

    // Moving and removing it are the same gestures as for any module.
    session.move (module, 0);
    CHECK (session.placeOf (module) == 0);
    session.remove (module);
    CHECK_FALSE (session.effective.isActive (module));
}

TEST_CASE ("Undo and redo carry removals, locks and colour edits across a shuffle", "[hold]")
{
    Session session (seedWith (ModuleId::motion, 3));
    const auto seedBefore = session.state.seed;

    session.remove (ModuleId::motion);
    session.shuffle();

    session.stepBack();
    CHECK (session.state.seed == seedBefore);
    CHECK_FALSE (session.effective.isActive (ModuleId::motion));
    REQUIRE (entryOf (session, ModuleId::motion) != nullptr);
    CHECK (entryOf (session, ModuleId::motion)->removed);

    session.stepBack();
    CHECK (session.effective.isActive (ModuleId::motion));

    session.stepForward();
    session.stepForward();
    CHECK (session.state.seed != seedBefore);
    const auto* entry = entryOf (session, ModuleId::motion);
    CHECK ((entry == nullptr || ! entry->removed));
}

TEST_CASE ("A locked, moved and edited colour module survives the project state", "[hold][colour]")
{
    Session session (seedWith (ModuleId::grain, 3));
    session.lock (ModuleId::grain);
    session.move (ModuleId::grain, session.effectCount());
    session.set (ModuleId::grain, "Type", 4.0);      // Chop
    session.set (ModuleId::grain, "B", 0.125);

    // The chunk writes numbers with six significant digits (StateChunk), so the promise is the one its
    // header makes: what is read back writes the same text again, and plays the same values to 1e-5.
    ChainState loaded;
    const auto json = persist::toJson (session.state);
    REQUIRE (persist::fromJson (json, loaded) == persist::ParseResult::ok);
    CHECK (persist::toJson (loaded) == json);
    CHECK (loaded.seed == session.state.seed);

    Session restored (session.seedValue);
    restored.apply (loaded);

    REQUIRE (restored.effective.isActive (ModuleId::grain));
    CHECK (restored.effective.param (ModuleId::grain, colourParam::type) == 4);
    CHECK (restored.placeOf (ModuleId::grain) == session.placeOf (ModuleId::grain));
    CHECK (restored.effective.orderLength == session.effective.orderLength);

    for (int p = 0; p < colourParam::count; ++p)
        CHECK (std::abs (paramValue (restored.effective, ModuleId::grain, p)
                         - paramValue (session.effective, ModuleId::grain, p)) < 1.0e-5);

    // And the shared seed string (copy seed) carries the colour edit as well.
    const auto text = delta::toString (session.seedValue, session.recipe, session.state.overrides);
    delta::Parsed parsed;
    delta::ParseResult deltaResult {};
    REQUIRE (delta::fromString (text, parsed, deltaResult) == seed::ParseResult::ok);
    REQUIRE (deltaResult == delta::ParseResult::ok);

    const auto shared = overrides::applyTo (RecipeGenerator::generate (parsed.seedValue), parsed.overrides);
    CHECK (shared.param (ModuleId::grain, colourParam::type) == 4);
    CHECK (std::abs (paramValue (shared, ModuleId::grain, colourParam::b) - 0.125) < 0.002);
}
