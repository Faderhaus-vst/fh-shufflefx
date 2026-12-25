// What a lock, an add and a shuffle promise (DESIGN.md 10.2, 10.3, 10.5, 7.1; D-134).
//
// Three reports from the listening test, each with the rule it broke:
//   1. a locked module stayed in the chain but came back with new values after a shuffle;
//   3. adding a module sometimes took another one out;
//   6. a shuffle changed the mode, which only the user may do.
//
// The chain is driven the way the processor drives it - generate with the locks, put the order on, write
// the overrides in - through the core functions it calls, so the tests check what runs.

#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "core/SeedDelta.h"
#include "gui/ModuleModel.h"
#include "persist/Favorites.h"
#include "persist/Preset.h"
#include "persist/StateChunk.h"

using namespace shufflefx;

namespace
{

/** The processor's state, reduced to what the chain depends on. */
struct Chain
{
    explicit Chain (std::uint32_t seedValue) : seed (seedValue) { refresh(); }

    void refresh()
    {
        rolled = RecipeGenerator::generate (seed, overrides::locksFor (stored, rolled));
        overrides::applyOrder (rolled, stored);
        effective = overrides::applyTo (rolled, stored);

        if (overrides::holdLocks (stored, rolled, effective))
            effective = overrides::applyTo (rolled, stored);
    }

    void setMode (Mode mode)
    {
        seed = seed::withMode (seed, mode);
        refresh();
    }

    void shuffle()
    {
        seed = seed::nextForShuffle (seed);
        stored = overrides::afterShuffle (stored);
        refresh();
    }

    /** What `ShuffleFXProcessor::setSeedText` does: a seed string, plain or modified (D-140). */
    bool load (const juce::String& text)
    {
        delta::Parsed parsed;
        delta::ParseResult deltaResult {};

        if (delta::fromString (text, parsed, deltaResult) != seed::ParseResult::ok
            || (parsed.hadDelta && deltaResult != delta::ParseResult::ok))
            return false;

        seed = parsed.seedValue;
        stored = overrides::forSeedLoad (stored, parsed.overrides);
        refresh();
        return true;
    }

    /** What `ShuffleFXProcessor::loadFavorite` does with a favourite that carries its chain (D-140). */
    bool loadChain (const juce::String& json)
    {
        ChainState state;
        seed::Parsed parsed;

        if (persist::fromJson (json, state) != persist::ParseResult::ok
            || seed::parse (state.seed, parsed) != seed::ParseResult::ok)
            return false;

        seed = parsed.value;
        stored = state.overrides;
        refresh();
        return true;
    }

    juce::String chainJson() const { return persist::toJson (ChainState { seed::toString (seed), stored }); }

    std::uint32_t seed;
    Overrides stored;
    Recipe rolled {}, effective {};
};

/** Everything a module plays with: every parameter as the engine reads it, and Time's slots. */
std::vector<double> soundOf (const Recipe& recipe, ModuleId module)
{
    std::vector<double> values;

    if (module == ModuleId::time)
    {
        values.push_back (recipe.slotCount);

        for (int s = 0; s < recipe.slotCount; ++s)
            for (const auto v : { recipe.slots[s].mode, recipe.slots[s].position, recipe.slots[s].length,
                                  recipe.slots[s].every })
                values.push_back (v);

        for (int s = 0; s < recipe.slotCount; ++s)
        {
            values.push_back (recipe.slots[s].speed);
            values.push_back (recipe.slots[s].smooth);
        }

        return values;
    }

    const auto table = paramTable (module);

    for (int p = 0; p < table.count; ++p)
        values.push_back (table.specs[p].kind == ParamKind::choice ? static_cast<double> (recipe.param (module, p))
                                                                   : paramValue (recipe, module, p));

    return values;
}

/** The index of a parameter in its module's table, or -1. */
int model_indexOf (ModuleId module, const char* name)
{
    const auto table = paramTable (module);

    for (int i = 0; i < table.count; ++i)
        if (juce::String (table.specs[i].name) == name)
            return i;

    return -1;
}

} // namespace

TEST_CASE ("A locked module keeps its values through a shuffle", "[locks][shuffle]")
{
    // Over many seeds and every module the seed draws, Time included: lock it, shuffle five times, and it
    // must still be in the chain with exactly the values it had.
    auto checked = 0;

    for (std::uint32_t value = 1; value < 400; value += 7)
    {
        const Chain start (value * 2654435761u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (! start.effective.isActive (module))
                continue;

            Chain chain = start;
            overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
            chain.refresh();

            const auto before = soundOf (chain.effective, module);

            for (int round = 0; round < 5; ++round)
            {
                chain.shuffle();

                INFO ("seed " << value << ", module " << info (module).displayName << ", round " << round);
                REQUIRE (chain.effective.isActive (module));
                CHECK (soundOf (chain.effective, module) == before);
            }

            ++checked;
        }
    }

    CHECK (checked > 100);
}

TEST_CASE ("A module added by hand is a reel like any other: the next shuffle rolls it", "[locks][added][shuffle]")
{
    // D-145: adding is no lock. The module keeps its place on the machine (the count stands), not its sound.
    auto checked = 0, gone = 0;

    for (std::uint32_t value = 1; value < 200; value += 3)
    {
        Chain chain (value * 40503u + 17u);

        ModuleId added = ModuleId::glue;

        for (int i = 0; i < numEffectModules && added == ModuleId::glue; ++i)
            if (! chain.effective.isActive (static_cast<ModuleId> (i)))
                added = static_cast<ModuleId> (i);

        if (added == ModuleId::glue)
            continue;

        overrides::add (chain.stored, chain.rolled, added);
        chain.refresh();
        REQUIRE (chain.effective.isActive (added));
        CHECK (overrides::lockedCount (chain.stored) == 0);

        chain.shuffle();

        INFO ("seed " << value << ", module " << info (added).displayName);
        CHECK (chain.stored == Overrides {});
        CHECK (chain.effective == RecipeGenerator::generate (chain.seed));
        gone += chain.effective.isActive (added) ? 0 : 1;
        ++checked;
    }

    CHECK (checked > 30);
    CHECK (gone > 5);
}

TEST_CASE ("Adding a module takes nothing out and changes nothing else", "[added]")
{
    // The report was "sometimes": the generator placed the added module first, and its cost or class then
    // pushed out a module that had been drawn. Every seed here, every module that can be added.
    auto checked = 0;

    for (std::uint32_t value = 1; value < 300; value += 5)
    {
        const Chain start (value * 2246822519u + 3u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (start.effective.isActive (module))
                continue;

            Chain chain = start;
            overrides::add (chain.stored, chain.rolled, module);
            chain.refresh();

            INFO ("seed " << value << ", adding " << info (module).displayName);
            CHECK (chain.effective.isActive (module));

            for (int k = 0; k < numModules; ++k)
            {
                const auto other = static_cast<ModuleId> (k);

                if (! start.effective.isActive (other))
                    continue;

                INFO ("kept " << info (other).displayName);
                CHECK (chain.effective.isActive (other));

                if (other != ModuleId::glue)
                    CHECK (soundOf (chain.effective, other) == soundOf (start.effective, other));
            }

            ++checked;
        }
    }

    CHECK (checked > 200);
}

TEST_CASE ("Locking a module changes nothing in the chain", "[locks]")
{
    // A lock asks to keep; it must not re-select the rest while the seed stays the same.
    for (std::uint32_t value = 1; value < 300; value += 11)
    {
        const Chain start (value * 974711u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (! start.effective.isActive (module))
                continue;

            Chain chain = start;
            overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
            chain.refresh();

            INFO ("seed " << value << ", locking " << info (module).displayName);

            for (int k = 0; k < numModules; ++k)
                CHECK (chain.effective.isActive (static_cast<ModuleId> (k))
                       == start.effective.isActive (static_cast<ModuleId> (k)));
        }
    }
}

TEST_CASE ("A shuffle keeps the mode the user chose", "[shuffle][mode]")
{
    for (const auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
    {
        auto value = seed::withMode (0x1234567u, mode);

        for (int round = 0; round < 200; ++round)
        {
            const auto next = seed::nextForShuffle (value);

            INFO ("mode " << static_cast<int> (mode) << ", round " << round);
            CHECK (seed::modeOf (next) == mode);
            CHECK (next != value);
            value = next;
        }
    }
}

TEST_CASE ("A preset plays the same chain in a fresh instance", "[preset]")
{
    // Export from a chain with history - shuffles, a lock, an edit, an addition - and import into an
    // instance that has never seen it. The recipe the engine gets must be identical, byte for byte, and the
    // five host parameters must come back as they were.
    for (std::uint32_t value = 1; value < 60; value += 3)
    {
        Chain source (value * 2654435761u + 99u);
        source.shuffle();

        ModuleId first = ModuleId::glue, missing = ModuleId::glue;

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto m = static_cast<ModuleId> (i);

            if (source.effective.isActive (m) && first == ModuleId::glue)
                first = m;
            else if (! source.effective.isActive (m) && missing == ModuleId::glue)
                missing = m;
        }

        REQUIRE (first != ModuleId::glue);
        overrides::toggleLock (source.stored, source.rolled, source.effective, first);

        if (missing != ModuleId::glue)
            overrides::add (source.stored, source.rolled, missing);

        source.refresh();
        source.shuffle();
        source.shuffle();

        persist::Preset out;
        out.name = "Test " + juce::String (value);
        out.state.seed = seed::toString (source.seed);
        out.state.overrides = source.stored;
        out.amount = 0.4f;
        out.widthPercent = 150.0f;
        out.inGainDb = -3.5f;
        out.chainOrder = persist::chainOrderOf (source.rolled);

        const auto text = persist::toJson (out);

        persist::Preset in;
        REQUIRE (persist::fromJson (text, in));
        CHECK (in.name == out.name);
        CHECK (juce::approximatelyEqual (in.amount, 0.4f));
        CHECK (juce::approximatelyEqual (in.widthPercent, 150.0f));
        CHECK (juce::approximatelyEqual (in.inGainDb, -3.5f));

        // What the processor does on import, in an instance that started somewhere else.
        Chain target (0x0BADF00Du);
        seed::Parsed parsed;
        REQUIRE (seed::parse (in.state.seed, parsed) == seed::ParseResult::ok);
        target.seed = parsed.value;
        target.stored = in.state.overrides;
        target.refresh();

        if (persist::chainOrderOf (target.rolled) != in.chainOrder)
        {
            target.stored.order = in.chainOrder;
            target.refresh();
        }

        INFO ("seed " << value);
        CHECK (target.effective == source.effective);
    }

    // Not a preset: refused, and nothing is touched.
    persist::Preset untouched;
    untouched.name = "keep";
    CHECK (! persist::fromJson ("{\"format\":\"something else\"}", untouched));
    CHECK (! persist::fromJson ("not json", untouched));
    CHECK (untouched.name == "keep");
}

TEST_CASE ("Slower rates are reachable by hand and never rolled", "[rates]")
{
    // One, two and four bars (listening test: "the rate never gets slower than 1/4"). The generator keeps
    // its eight rates, so every seed sounds as it did; the slider and the modified seed reach the new ones.
    CHECK (juce::String (rateLabels[numRates - 1]) == "4 bars");
    CHECK (juce::exactlyEqual (rateInQuarters (numRates - 1), 16.0));

    const auto gateRate = model_indexOf (ModuleId::gate, "Rate");
    REQUIRE (gateRate >= 0);

    for (std::uint32_t value = 1; value < 3000; value += 13)
    {
        const auto recipe = RecipeGenerator::generate (value * 2654435761u);

        for (int m = 0; m < numModules; ++m)
        {
            const auto module = static_cast<ModuleId> (m);
            const auto table = paramTable (module);

            if (! recipe.isActive (module))
                continue;

            for (int p = 0; p < table.count; ++p)
                if (table.specs[p].labels == rateLabels)
                    CHECK (recipe.param (module, p) < numGeneratorRates);
        }
    }

    // A hand-set "4 bars" reaches the engine's recipe and survives the modified seed.
    std::uint32_t seedValue = 0;
    Recipe recipe {};

    for (std::uint32_t value = 1; value < 20000 && seedValue == 0; ++value)
    {
        recipe = RecipeGenerator::generate (value);

        if (recipe.isActive (ModuleId::gate))
            seedValue = value;
    }

    REQUIRE (seedValue != 0);

    for (const auto rate : { numRates - 1, numRates - 3, numGeneratorRates - 1, 0 })
    {
        Overrides stored;
        overrides::setParam (stored, ModuleId::gate, "Rate", rate);

        const auto playing = overrides::applyTo (recipe, stored);
        CHECK (static_cast<int> (playing.param (ModuleId::gate, gateRate)) == rate);

        const auto text = delta::toString (seedValue, recipe, stored);
        delta::Parsed parsed;
        delta::ParseResult result {};

        INFO ("rate " << rate << ", modified seed " << text);
        REQUIRE (delta::fromString (text, parsed, result) == seed::ParseResult::ok);
        CHECK (juce::roundToInt (parsed.overrides.modules["gate"].params["Rate"]) == rate);
    }
}

TEST_CASE ("A lock holds the whole module, whatever moves the seed", "[locks][mode]")
{
    // Second listening test: "the values hold, but the low-pass sometimes becomes a high-pass and the
    // reverb changes its type" (D-135). The plain shuffle already held; what did not:
    //   - a module added by hand (AUTO-LOCK) carried no values until the next shuffle, so a mode change
    //     rolled it again - type and all;
    //   - RESET or a double-click on a locked module took values out of the lock, and the next shuffle
    //     rolled exactly those.
    auto added = 0, reset = 0;

    for (std::uint32_t value = 1; value < 200; value += 3)
    {
        const Chain start (value * 2654435761u + 5u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);
            INFO ("seed " << value << ", module " << info (module).displayName);

            if (! start.effective.isActive (module))
            {
                // Added by hand and put on hold (adding alone is no lock, D-145), then every mode in turn and a shuffle in each.
                Chain chain = start;
                overrides::add (chain.stored, chain.rolled, module);
                chain.refresh();
                overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
                chain.refresh();

                const auto before = soundOf (chain.effective, module);

                for (const auto mode : { Mode::chaos, Mode::subtle, Mode::dirty, Mode::rhythmic })
                {
                    chain.setMode (mode);
                    REQUIRE (chain.effective.isActive (module));
                    CHECK (soundOf (chain.effective, module) == before);

                    chain.shuffle();
                    CHECK (soundOf (chain.effective, module) == before);
                }

                ++added;
                continue;
            }

            // Locked, then reset: the lock holds what plays after the reset.
            Chain chain = start;
            overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
            chain.refresh();
            overrides::reset (chain.stored, module);
            chain.refresh();

            // And one value taken out by double-click: the first one the module has, which is its type.
            if (module != ModuleId::time)
                overrides::clearParam (chain.stored, module, paramTable (module).specs[0].name);
            else
                overrides::clearParam (chain.stored, module, "slot0.mode");

            chain.refresh();

            const auto before = soundOf (chain.effective, module);

            for (int round = 0; round < 4; ++round)
            {
                chain.shuffle();
                REQUIRE (chain.effective.isActive (module));
                CHECK (soundOf (chain.effective, module) == before);
            }

            chain.setMode (Mode::chaos);
            CHECK (soundOf (chain.effective, module) == before);

            ++reset;
        }
    }

    CHECK (added > 100);
    CHECK (reset > 100);
}

TEST_CASE ("Options added for the hand are never rolled and old seeds still read", "[options][delta]")
{
    // D-135: a notch, two triplets and a dotted quarter for the delay, four and eight bars for the
    // modulation. Appended with weight 0, so no draw moves and every seed sounds as it did.
    struct Added { ModuleId module; const char* name; int rolled, all; };

    const Added options[] = { { ModuleId::filter, "Type", numGeneratorFilterTypes, numFilterTypes },
                              { ModuleId::delay, "Time", numGeneratorDelayTimes, numDelayTimes },
                              { ModuleId::modulation, "Rate sync", numGeneratorModRates, numModRates } };

    for (const auto& option : options)
    {
        const auto index = model_indexOf (option.module, option.name);
        REQUIRE (index >= 0);
        REQUIRE (paramTable (option.module).specs[index].steps == option.all);

        std::uint32_t seedValue = 0;
        Recipe recipe {};

        for (std::uint32_t value = 1; value < 4000; ++value)
        {
            const auto drawn = RecipeGenerator::generate (value * 2654435761u);

            if (! drawn.isActive (option.module))
                continue;

            INFO (option.name << " in seed " << value);
            REQUIRE (drawn.param (option.module, index) < option.rolled);

            if (seedValue == 0)
            {
                seedValue = value * 2654435761u;
                recipe = drawn;
            }
        }

        REQUIRE (seedValue != 0);

        // Every option, new and old, reaches the recipe the engine plays and survives the modified seed.
        for (int choice = 0; choice < option.all; ++choice)
        {
            Overrides stored;
            overrides::setParam (stored, option.module, option.name, choice);

            CHECK (static_cast<int> (overrides::applyTo (recipe, stored).param (option.module, index)) == choice);

            delta::Parsed parsed;
            delta::ParseResult result {};
            const auto text = delta::toString (seedValue, recipe, stored);

            INFO (option.name << " = " << choice << ", modified seed " << text);
            REQUIRE (delta::fromString (text, parsed, result) == seed::ParseResult::ok);

            if (choice != static_cast<int> (recipe.param (option.module, index)))
                CHECK (juce::roundToInt (parsed.overrides.modules[info (option.module).id].params[option.name]) == choice);
        }

        // A string written before the options existed means what it meant then.
        for (int choice = 0; choice < option.rolled; ++choice)
        {
            if (choice == static_cast<int> (recipe.param (option.module, index)))
                continue;

            Overrides stored;
            overrides::setParam (stored, option.module, option.name, choice);

            delta::Parsed parsed;
            delta::ParseResult result {};
            const auto old = delta::toString (seedValue, recipe, stored, 2);

            INFO (option.name << " = " << choice << ", version 2 string " << old);
            REQUIRE (old != delta::toString (seedValue, recipe, stored) );
            REQUIRE (delta::fromString (old, parsed, result) == seed::ParseResult::ok);
            CHECK (juce::roundToInt (parsed.overrides.modules[info (option.module).id].params[option.name]) == choice);
        }
    }

    CHECK (juce::exactlyEqual (delayTimeQuarters[numDelayTimes - 1], 1.5));
    CHECK (juce::exactlyEqual (modRateBars[numModRates - 1], 8.0));
}

namespace
{

/** The place of a module in the chain, counted from the top without Glue. */
int placeIn (const Recipe& recipe, ModuleId module)
{
    auto place = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
    {
        if (static_cast<ModuleId> (recipe.order[i]) == module)
            return place;

        if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
            ++place;
    }

    return -1;
}

int lengthOf (const Recipe& recipe)
{
    auto count = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
        if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
            ++count;

    return count;
}

} // namespace

TEST_CASE ("A locked module stays on its place in the chain", "[locks][order]")
{
    // Third listening test (D-137): "a locked module moves away from its position with every shuffle until
    // it sits on top". The lock asked for the position of the previous recipe; a shorter chain clamped it,
    // and nothing ever put it back. A dragged order did the same in one step: it named only the modules it
    // knew, so everything new went behind the locked one.
    auto checked = 0, moved = 0;

    for (std::uint32_t value = 1; value < 300; value += 7)
    {
        const Chain start (value * 2654435761u + 11u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (! start.effective.isActive (module))
                continue;

            for (const auto dragged : { false, true })
            {
                Chain chain = start;

                // With a hand-made order too: the locked module dragged to the end of the chain.
                if (dragged)
                {
                    overrides::reorder (chain.stored, chain.rolled, module, lengthOf (chain.rolled));
                    chain.refresh();
                }

                overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
                chain.refresh();

                const auto held = placeIn (chain.rolled, module);
                REQUIRE (held >= 0);

                for (int round = 0; round < 12; ++round)
                {
                    chain.shuffle();

                    // On its place - or at the end of a chain too short to have that place.
                    const auto expected = juce::jmin (held, lengthOf (chain.rolled) - 1);

                    INFO ("seed " << value << ", module " << info (module).displayName << ", round " << round
                                  << (dragged ? ", dragged" : "") << ", held place " << held
                                  << ", chain of " << lengthOf (chain.rolled));
                    REQUIRE (chain.rolled.isActive (module));
                    CHECK (placeIn (chain.rolled, module) == expected);
                    CHECK (placeIn (chain.effective, module) == expected);

                    if (placeIn (chain.rolled, module) != expected)
                        ++moved;
                }

                ++checked;
            }
        }
    }

    INFO ("shuffles that moved a locked module: " << moved);
    CHECK (checked > 150);
}

TEST_CASE ("The rack shows what a locked module plays, not what the seed rolled", "[locks][rack]")
{
    // Third listening test (D-137): "with a locked reverb the type still changes". It did not - the sound
    // held - but the line under the name of the module and its wet meter were read from the rolled recipe,
    // so the rack said ROOM while a HALL was playing.
    auto checked = 0;

    for (std::uint32_t value = 1; value < 300; value += 5)
    {
        const Chain start (value * 2654435761u + 23u);

        for (const auto module : { ModuleId::reverb, ModuleId::filter, ModuleId::delay, ModuleId::modulation })
        {
            if (! start.effective.isActive (module))
                continue;

            Chain chain = start;
            overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
            chain.refresh();

            const auto unitOf = [&chain, module]
            {
                for (const auto& unit : gui::model::buildUnits (chain.rolled, chain.effective, &chain.stored))
                    if (unit.module == module)
                        return unit;

                return gui::model::Unit {};
            };

            const auto before = unitOf();
            REQUIRE (before.module == module);

            for (int round = 0; round < 8; ++round)
            {
                chain.shuffle();

                const auto now = unitOf();

                INFO ("seed " << value << ", module " << info (module).displayName << ", round " << round);
                CHECK (now.variant == before.variant);
                CHECK (juce::exactlyEqual (now.wet, before.wet));
            }

            ++checked;
        }
    }

    CHECK (checked > 40);
}

TEST_CASE ("Loading a seed leaves what is locked alone", "[locks][seed]")
{
    // D-135 named it open: a seed string carries no lock (D-117), and loading one replaced every override,
    // so a locked module lost its values and its padlock. A seed respects what the user holds, exactly as a
    // shuffle does (D-140): locked modules keep what they have, the rest is the seed's.
    auto locked = 0, added = 0, removed = 0;

    for (std::uint32_t value = 1; value < 200; value += 3)
    {
        const Chain start (value * 2654435761u + 41u);
        const auto other = seed::toString (seed::nextForShuffle (start.seed * 7u + 3u));

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);
            INFO ("seed " << value << ", module " << info (module).displayName << ", loaded " << other);

            Chain chain = start;

            if (start.effective.isActive (module))
            {
                overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
                chain.refresh();
                ++locked;
            }
            else
            {
                overrides::add (chain.stored, chain.rolled, module);
                chain.refresh();
                overrides::toggleLock (chain.stored, chain.rolled, chain.effective, module);
                chain.refresh();
                ++added;
            }

            const auto before = soundOf (chain.effective, module);

            // A plain seed, then the same seed with an edit of its own on this module: the lock wins.
            REQUIRE (chain.load (other));
            REQUIRE (overrides::isLocked (chain.stored, module));
            REQUIRE (chain.effective.isActive (module));
            CHECK (soundOf (chain.effective, module) == before);

            Chain sender (chain.seed);
            if (sender.effective.isActive (module) && module != ModuleId::time)
            {
                const auto spec = paramTable (module).specs[0];
                if (spec.kind == ParamKind::ranged)
                {
                    const auto range = paramRange (sender.rolled, module, 0);
                    overrides::setParam (sender.stored, module, spec.name, range.minimum);
                    sender.refresh();
                }
            }

            REQUIRE (chain.load (delta::toString (sender.seed, sender.rolled, sender.stored)));
            REQUIRE (overrides::isLocked (chain.stored, module));
            CHECK (soundOf (chain.effective, module) == before);
        }

        // A module taken out is not held: loading a seed is a new result, like a shuffle, so the removal
        // goes with it (D-142).
        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (! start.effective.isActive (module))
                continue;

            Chain chain = start;
            overrides::remove (chain.stored, module);
            chain.refresh();

            REQUIRE (chain.load (other));
            CHECK_FALSE (overrides::isLocked (chain.stored, module));

            const auto entry = chain.stored.modules.find (info (module).id);
            CHECK ((entry == chain.stored.modules.end() || ! entry->second.removed));
            ++removed;
            break;
        }
    }

    CHECK (locked > 100);
    CHECK (added > 100);
    CHECK (removed > 30);
}

TEST_CASE ("Without a lock, loading a seed plays exactly that seed", "[locks][seed]")
{
    // The hold must not leak: no lock, no held module - the chain is what the pasted string says, also when
    // an unlocked module had been edited before.
    for (std::uint32_t value = 1; value < 200; value += 9)
    {
        Chain chain (value * 2654435761u + 77u);

        for (int i = 0; i < numEffectModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);

            if (chain.effective.isActive (module) && module != ModuleId::time)
            {
                overrides::toggleBypass (chain.stored, module);
                chain.refresh();
                break;
            }
        }

        const Chain fresh (seed::nextForShuffle (value * 31u + 5u));
        REQUIRE (chain.load (seed::toString (fresh.seed)));

        INFO ("seed " << value);
        CHECK (chain.stored == Overrides {});
        CHECK (delta::toString (chain.seed, chain.rolled, chain.stored) == seed::toString (fresh.seed));

        for (int i = 0; i < numModules; ++i)
        {
            const auto module = static_cast<ModuleId> (i);
            CHECK (chain.effective.isActive (module) == fresh.effective.isActive (module));

            if (fresh.effective.isActive (module))
                CHECK (soundOf (chain.effective, module) == soundOf (fresh.effective, module));
        }
    }
}

TEST_CASE ("A favourite brings its locks back", "[locks][favorites]")
{
    // A favourite keeps the chain as it was saved, padlocks included (D-140): save with a lock, wander off
    // to another seed with nothing locked, load the favourite - the module is locked again and plays what
    // it played, and so does the rest of the chain.
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("ShuffleFX-test-favourite-locks");
    folder.deleteRecursively();
    persist::Favorites favorites (folder.getChildFile ("favorites.json"));

    auto checked = 0;

    for (std::uint32_t value = 1; value < 120; value += 11)
    {
        Chain saved (value * 2654435761u + 9u);
        const auto module = static_cast<ModuleId> (saved.effective.order[0]);
        REQUIRE (module != ModuleId::glue);

        overrides::toggleLock (saved.stored, saved.rolled, saved.effective, module);
        saved.refresh();
        saved.shuffle();
        saved.shuffle();

        const auto name = "fav " + juce::String (value);
        REQUIRE (favorites.add (name, delta::toString (saved.seed, saved.rolled, saved.stored), 1, saved.chainJson()));

        persist::Favorites::Entry entry;
        for (const auto& e : favorites.all())
            if (e.name == name)
                entry = e;

        REQUIRE (entry.chain.isNotEmpty());

        Chain elsewhere (value * 977u + 1u);
        REQUIRE (elsewhere.loadChain (entry.chain));

        INFO ("seed " << value << ", module " << info (module).displayName);
        CHECK (elsewhere.seed == saved.seed);
        CHECK (overrides::isLocked (elsewhere.stored, module));

        for (int i = 0; i < numModules; ++i)
        {
            const auto m = static_cast<ModuleId> (i);
            CHECK (elsewhere.effective.isActive (m) == saved.effective.isActive (m));

            // The chain is the project-state document, which rounds to six decimals (13) - the same as
            // saving and reopening the project.
            if (saved.effective.isActive (m))
            {
                const auto a = soundOf (elsewhere.effective, m), b = soundOf (saved.effective, m);
                REQUIRE (a.size() == b.size());

                for (size_t k = 0; k < a.size(); ++k)
                    CHECK (std::abs (a[k] - b[k]) <= 1.0e-6 * juce::jmax (1.0, std::abs (b[k])));
            }
        }

        // And the lock still holds through the next shuffle.
        const auto held = soundOf (elsewhere.effective, module);
        elsewhere.shuffle();
        CHECK (soundOf (elsewhere.effective, module) == held);

        ++checked;
    }

    folder.deleteRecursively();
    CHECK (checked >= 10);
}
