// What the GUI's clicks do to the chain (DESIGN.md 10.2 to 10.5, 12.4).
//
// The editor itself cannot be built here - an AudioProcessor needs the plugin build's defines - so the
// rules are checked where they live, in `overrides::`, and the panel is checked through the same geometry
// the mouse uses. What is *not* covered by either is the wiring in PluginEditor.cpp itself, and that is
// said out loud rather than implied by a green suite.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include "gui/ModuleModel.h"
#include "gui/ModulePanel.h"
#include "gui/SlotMachine.h"
#include "persist/StateChunk.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <vector>

using namespace shufflefx;
using namespace shufflefx::gui;

namespace
{

/** A seed whose recipe has Gate in it, so the tests can set values on a module that plays. */
ModuleId firstActive (const Recipe& recipe)
{
    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto module = static_cast<ModuleId> (recipe.order[i]);

        // Not a colour module: its macros span 0..1 already, so no value lies beyond what is drawn (D-142).
        if (module != ModuleId::glue && module != ModuleId::time && ! isColourModule (module)
            && paramTable (module).count > 0)
            return module;
    }

    return ModuleId::glue;
}

} // namespace

TEST_CASE ("A hand-set value reaches the recipe the engine gets", "[wiring]")
{
    // The whole point of the chain from slider to sound. `applyTo` puts the value in and `paramValue`
    // gives it back - which means the engine, the applier and the dump all see it without being told that
    // overrides exist.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    const auto table = paramTable (module);
    auto index = -1;

    for (int i = 0; i < table.count; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            index = i;

    REQUIRE (index >= 0);

    const auto name = juce::String (table.specs[index].name);
    const auto rolled = paramValue (generated, module, index);

    // A value the generator cannot produce: outside the range it draws from, which is exactly what the
    // wider slider is for (D-114).
    const auto edit = model::editRange (generated, module, index);
    const auto drawn = paramRange (generated, module, index);
    const auto wanted = (drawn.maximum + edit.maximum) * 0.5;

    INFO (info (module).id << " " << name << ": rolled " << rolled << ", wanted " << wanted);
    REQUIRE (wanted > drawn.maximum);

    Overrides stored;
    overrides::setParam (stored, module, name, wanted);

    const auto effective = overrides::applyTo (generated, stored);

    CHECK (juce::exactlyEqual (paramValue (effective, module, index), wanted));

    // And the recipe the generator produced is untouched, which is what keeps "same seed, same bytes" true.
    CHECK (juce::exactlyEqual (paramValue (generated, module, index), rolled));
}

TEST_CASE ("A re-roll changes the values and stays reproducible", "[wiring]")
{
    // DESIGN.md 10.5: a new purpose counter per re-roll, stored in the override. So the same count has to
    // give the same values however often it is applied, and a different count has to give different ones -
    // otherwise the button does nothing or does something unrepeatable.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    Overrides once;
    overrides::reroll (once, module);

    Overrides twice;
    overrides::reroll (twice, module);
    overrides::reroll (twice, module);

    const auto first = overrides::applyTo (generated, once);
    const auto again = overrides::applyTo (generated, once);
    const auto second = overrides::applyTo (generated, twice);

    CHECK (first.modules[static_cast<int> (module)] == again.modules[static_cast<int> (module)]);
    CHECK (first.modules[static_cast<int> (module)] != generated.modules[static_cast<int> (module)]);
    CHECK (second.modules[static_cast<int> (module)] != first.modules[static_cast<int> (module)]);

    // Count zero draws the same values twice, and the counter did not shift them: the golden files are
    // the proof for the second half, since the generator's own draw is `paramBase + p` and still is.
    //
    // It is **not** the same as what the generator left in the recipe, and that is deliberate: a re-roll
    // runs the same path as adding a module, so the couplings from D-111 are applied again against the
    // chain as it stands now (D-115). Asserting equality here was the first version of this check and it
    // was asserting something that is not true and should not be.
    auto plain = generated;
    RecipeGenerator::drawModule (plain, generated.seed, module, 0);

    auto plainAgain = generated;
    RecipeGenerator::drawModule (plainAgain, generated.seed, module, 0);

    CHECK (plain.modules[static_cast<int> (module)] == plainAgain.modules[static_cast<int> (module)]);
}

TEST_CASE ("Bypass takes the module out of the chain and leaves it in the row", "[wiring]")
{
    // DESIGN.md 10.4: the values and the position stay, the slot stays occupied. So the bar - which reads
    // the generated recipe - still shows it where it was, and the engine - which reads the effective one -
    // does not run it.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::toggleBypass (stored, module);

    const auto effective = overrides::applyTo (generated, stored);

    CHECK (generated.isActive (module));
    CHECK (! effective.isActive (module));
    CHECK (effective.orderLength == generated.orderLength - 1);

    for (int i = 0; i < effective.orderLength; ++i)
        CHECK (static_cast<ModuleId> (effective.order[i]) != module);

    // The rest of the chain keeps its relative order - a bypass is not a reshuffle.
    juce::Array<int> remaining;

    for (int i = 0; i < generated.orderLength; ++i)
        if (static_cast<ModuleId> (generated.order[i]) != module)
            remaining.add (generated.order[i]);

    for (int i = 0; i < effective.orderLength; ++i)
        CHECK (effective.order[i] == remaining[i]);

    // And Glue is still last, which no code path may change (CLAUDE.md, Modul-Grenzen).
    CHECK (static_cast<ModuleId> (effective.order[effective.orderLength - 1]) == ModuleId::glue);
}

TEST_CASE ("Reset puts the values back and leaves the lock alone", "[wiring]")
{
    // Two different questions with two different controls: Reset is about values, the padlock is about
    // whether the module stays. A reset that also unlocked would answer the second one without being asked.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);

    Overrides stored;
    overrides::toggleLock (stored, generated, generated, module);
    overrides::reroll (stored, module);
    overrides::toggleBypass (stored, module);
    overrides::setParam (stored, module, "Mix", 0.42);

    overrides::reset (stored, module);

    const auto& entry = stored.modules[juce::String (info (module).id)];

    CHECK (entry.params.empty());
    CHECK (entry.rerollCount == 0);
    CHECK (! entry.bypassed);
    CHECK (entry.locked);
}

TEST_CASE ("The re-roll counter survives a save and reload", "[wiring]")
{
    // It is the only thing that says what a re-rolled module sounds like, so a project that loses it loses
    // the sound - the same reason the seed is in the chunk.
    ChainState state;
    state.seed = "V1-K7M3-QX9";
    state.overrides.modules["gate"].rerollCount = 3;
    state.overrides.modules["gate"].locked = true;

    const auto json = persist::toJson (state);

    ChainState loaded;
    REQUIRE (persist::fromJson (json, loaded) == persist::ParseResult::ok);

    CHECK (loaded.overrides.modules["gate"].rerollCount == 3);
    CHECK (loaded == state);
}

namespace
{

void pressAt (juce::Component& target, juce::Point<float> point)
{
    const juce::MouseEvent event (juce::Desktop::getInstance().getMainMouseSource(), point, juce::ModifierKeys(),
                                  1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, juce::Time(), point, juce::Time(), 1, false);
    target.mouseDown (event);
    target.mouseUp (event);
}

/** Opens `module` of a chain in the panel, as the editor does. */
void openIn (ModulePanel& panel, ModuleId module, const Recipe& playing, const Recipe& rolled, const Overrides& stored)
{
    for (const auto& unit : model::buildUnits (rolled, playing, &stored))
        if (unit.module == module)
            panel.setModule (unit, model::buildFields (playing, rolled, module, &stored, 1.0), playing);

    REQUIRE (panel.getModule() == module);
}

/** The slider of a value: the lower part of its field, below the name. */
juce::Rectangle<float> sliderOf (const ModulePanel& panel, const juce::String& key)
{
    for (int f = 0; f < panel.getFieldCount(); ++f)
        if (juce::String (panel.getField (f).key) == key)
            return panel.fieldBounds (f).withTrimmedTop (19.0f);

    return {};
}

} // namespace

TEST_CASE ("A click on a slider sets the value under the pointer", "[wiring]")
{
    // The mouse and the paint read the same geometry, so what this really checks is that they agree: a
    // click at the left end of the open module's slider asks for the bottom of the edit range and one at
    // the right end for the top - which is what makes the wider-than-drawn range reachable (D-114).
    const auto generated = RecipeGenerator::generate (0x5EED1234u);

    // Filter has to be in the rack to be opened; added by hand when the seed did not draw it.
    Overrides stored;

    if (! generated.isActive (ModuleId::filter))
        overrides::add (stored, generated, ModuleId::filter);

    // What the processor does: the generator takes the add as a lock, then the overrides go on top.
    const auto rolled = RecipeGenerator::generate (0x5EED1234u, overrides::locksFor (stored, generated));

    MachineArt art;
    ModulePanel panel (art);
    openIn (panel, ModuleId::filter, overrides::applyTo (rolled, stored), rolled, stored);

    const auto cutoff = model::indexOfParam (ModuleId::filter, "Cutoff");
    REQUIRE (cutoff >= 0);

    const auto track = sliderOf (panel, "Cutoff");
    const auto edit = model::editRange (overrides::applyTo (rolled, stored), ModuleId::filter, cutoff);
    REQUIRE (! track.isEmpty());

    double reported = -1.0;
    juce::String key;
    panel.onParamChanged = [&] (ModuleId, const juce::String& k, double v) { key = k; reported = v; };

    pressAt (panel, { track.getX() + 1.0f, track.getCentreY() });
    CHECK (key == "Cutoff");
    CHECK (std::abs (reported - edit.minimum) < edit.minimum * 1.0e-9);

    pressAt (panel, { track.getRight() - 1.0f, track.getCentreY() });
    CHECK (std::abs (reported - edit.maximum) < edit.maximum * 1.0e-9);

    // Cutoff is logarithmic, so the middle of the track is the geometric mean and not the arithmetic one.
    pressAt (panel, track.getCentre());
    INFO ("middle of the track: " << reported << ", geometric mean " << std::sqrt (edit.minimum * edit.maximum));
    CHECK (std::abs (reported - std::sqrt (edit.minimum * edit.maximum)) < reported * 0.03);

    // A choice snaps: there is nothing between two rates.
    const auto rateTrack = sliderOf (panel, "Rate");
    REQUIRE (! rateTrack.isEmpty());
    pressAt (panel, rateTrack.getCentre().translated (3.0f, 0.0f));

    CHECK (key == "Rate");
    CHECK (juce::exactlyEqual (reported, std::round (reported)));
    CHECK (reported >= 0.0);
    CHECK (reported <= numRates - 1);
}

TEST_CASE ("A slider is as high as a finger, and the picture beside it is no slider", "[wiring]")
{
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    MachineArt art;
    ModulePanel panel (art);
    openIn (panel, module, generated, generated, Overrides {});

    int presses = 0;
    panel.onParamChanged = [&presses] (ModuleId, const juce::String&, double) { ++presses; };

    const auto track = panel.fieldBounds (0).withTrimmedTop (19.0f);
    CHECK (track.getHeight() >= 30.0f);
    pressAt (panel, { track.getCentreX(), track.getY() + 1.0f });
    pressAt (panel, { track.getCentreX(), track.getBottom() - 1.0f });
    CHECK (presses == 2);

    pressAt (panel, { panel.panelBounds().getX() + 120.0f, 250.0f });
    CHECK (presses == 2);
}

TEST_CASE ("A slot setting reaches the slot, and the length follows the mode", "[wiring]")
{
    // Time's overrides are keyed "slot0.mode" because it has slots instead of a parameter table (D-15).
    // The mode is the one that has to be careful: each mode has its own list of lengths, and an index past
    // the end of the new list would be clamped by the engine - the panel would then show a length the
    // chain does not play.
    auto generated = RecipeGenerator::generate (0x5EED1234u);

    // A Repeat slot with the longest of its three lengths.
    generated.modules[static_cast<int> (ModuleId::time)].active = true;
    generated.slotCount = 1;
    generated.slots[0] = { static_cast<std::uint8_t> (TimeMode::repeat), 3, 2, 1, 512, 200 };

    REQUIRE (timeLengthCount (TimeMode::repeat) == 3);
    REQUIRE (timeLengthCount (TimeMode::reverse) == 2);

    Overrides stored;
    overrides::setParam (stored, ModuleId::time, "slot0.position", 5.0);
    overrides::setParam (stored, ModuleId::time, "slot0.every", 2.0);

    auto effective = overrides::applyTo (generated, stored);

    CHECK (effective.slots[0].position == 5);
    CHECK (effective.slots[0].every == 2);
    CHECK (effective.slots[0].length == 2);     // untouched so far

    // Now the mode changes to one with a shorter list, and the length comes with it.
    overrides::setParam (stored, ModuleId::time, "slot0.mode",
                         static_cast<double> (TimeMode::reverse));

    effective = overrides::applyTo (generated, stored);

    CHECK (effective.slots[0].mode == static_cast<std::uint8_t> (TimeMode::reverse));
    CHECK (effective.slots[0].length == 1);     // clamped into Reverse's two, not left at 2

    // Values out of range come from project files, which people edit. Nothing past the end gets through.
    overrides::setParam (stored, ModuleId::time, "slot0.position", 99.0);
    overrides::setParam (stored, ModuleId::time, "slot0.mode", -3.0);

    effective = overrides::applyTo (generated, stored);

    CHECK (effective.slots[0].position == numTimePositions - 1);
    CHECK (effective.slots[0].mode == 0);

    // A key for a slot that does not exist is ignored rather than written past the end of the array.
    overrides::setParam (stored, ModuleId::time, "slot1.mode", 4.0);
    CHECK_NOTHROW (overrides::applyTo (generated, stored));
}

TEST_CASE ("A hand-dragged order beats the ordering rules", "[wiring]")
{
    // DESIGN.md 8 and D-113: a lock asks for a position and yields when a rule says otherwise; **a drag
    // does not.** "Time before the room modules" is one of those rules and it exists because the result
    // usually sounds worse the other way round - which is the point. The user said so.
    auto generated = RecipeGenerator::generate (0x5EED1234u);

    // A chain with Time in it and at least one module after it.
    Overrides stored;
    overrides::add (stored, generated, ModuleId::time);
    overrides::add (stored, generated, ModuleId::reverb);

    generated = RecipeGenerator::generate (generated.seed, overrides::locksFor (stored, generated));

    REQUIRE (generated.isActive (ModuleId::time));
    REQUIRE (generated.isActive (ModuleId::reverb));

    const auto placeOf = [] (const Recipe& recipe, ModuleId module)
    {
        for (int i = 0; i < recipe.orderLength; ++i)
            if (static_cast<ModuleId> (recipe.order[i]) == module)
                return i;

        return -1;
    };

    INFO ("before: time at " << placeOf (generated, ModuleId::time)
                             << ", reverb at " << placeOf (generated, ModuleId::reverb));
    REQUIRE (placeOf (generated, ModuleId::time) < placeOf (generated, ModuleId::reverb));

    // Drag Time to the very end of the chain - behind Reverb, which the rules would never do.
    auto count = 0;

    for (int i = 0; i < generated.orderLength; ++i)
        if (static_cast<ModuleId> (generated.order[i]) != ModuleId::glue)
            ++count;

    overrides::reorder (stored, generated, ModuleId::time, count);

    auto moved = RecipeGenerator::generate (generated.seed, overrides::locksFor (stored, generated));
    overrides::applyOrder (moved, stored);

    INFO ("after: time at " << placeOf (moved, ModuleId::time)
                            << ", reverb at " << placeOf (moved, ModuleId::reverb));

    CHECK (placeOf (moved, ModuleId::time) > placeOf (moved, ModuleId::reverb));

    // Glue is still last, which is the one thing a drag may not change (CLAUDE.md, Modul-Grenzen).
    CHECK (static_cast<ModuleId> (moved.order[moved.orderLength - 1]) == ModuleId::glue);

    // The chain still holds exactly what it held - a reorder moves, it does not add or drop.
    CHECK (moved.orderLength == generated.orderLength);

    for (int i = 0; i < generated.orderLength; ++i)
    {
        const auto module = static_cast<ModuleId> (generated.order[i]);
        INFO (info (module).id << " must still be in the chain");
        CHECK (placeOf (moved, module) >= 0);
    }
}

TEST_CASE ("A shuffle drops the dragged order and Unlock all leaves it", "[wiring]")
{
    // D-142, reversing D-116: a shuffle orders the unlocked modules anew; what should stay in place is
    // locked, and a lock carries its own place. "Unlock all" changes nothing that is heard (D-145).
    const auto generated = RecipeGenerator::generate (0x5EED1234u);

    Overrides stored;

    auto count = 0;

    for (int i = 0; i < generated.orderLength; ++i)
        if (static_cast<ModuleId> (generated.order[i]) != ModuleId::glue)
            ++count;

    REQUIRE (count >= 2);

    const auto first = static_cast<ModuleId> (generated.order[0]);
    overrides::reorder (stored, generated, first, count);

    REQUIRE (! stored.order.empty());

    CHECK (overrides::afterShuffle (stored).order.empty());

    auto unlocked = stored;
    overrides::unlockAll (unlocked, generated, generated);

    CHECK (unlocked.order == stored.order);
}

TEST_CASE ("Locking Time stores its slots", "[wiring]")
{
    // `toggleLock` writes the module's values into the override so the padlock holds the sound (DESIGN.md
    // 10.2). It walked the parameter table, which is empty for Time (D-15) - so locking Time stored
    // nothing at all and the next shuffle rolled its slots again under an intact padlock.
    auto generated = RecipeGenerator::generate (0x5EED1234u);

    generated.modules[static_cast<int> (ModuleId::time)].active = true;
    generated.slotCount = 2;
    generated.slots[0] = { static_cast<std::uint8_t> (TimeMode::stutter), 3, 1, 0, 700, 300 };
    generated.slots[1] = { static_cast<std::uint8_t> (TimeMode::tapeStop), 5, 1, 1, 400, 800 };

    Overrides stored;
    overrides::toggleLock (stored, generated, generated, ModuleId::time);

    const auto& entry = stored.modules["time"];

    CHECK (entry.params.count ("slot0.mode") == 1);
    CHECK (entry.params.count ("slot1.smooth") == 1);
    CHECK (entry.params.size() == 13);       // six fields, two slots, and the slot count (D-134)
    CHECK (juce::exactlyEqual (entry.params.at ("slots"), 2.0));

    // And they are the values that were there, so applying them back changes nothing.
    auto rolled = generated;
    rolled.slots[0].position = 0;
    rolled.slots[1].every = 0;

    const auto restored = overrides::applyTo (rolled, stored);

    CHECK (restored.slots[0] == generated.slots[0]);
    CHECK (restored.slots[1] == generated.slots[1]);
}

TEST_CASE ("Moving a module to the right lands it where the pointer was", "[wiring]")
{
    // The insertion point the bar reports counts the chain **as it stands**, with the dragged module still
    // in it. Taking it out shifts everything after it one to the left, so a drop beyond its old place means
    // one less than the number said. Without that adjustment every rightward drag overshoots by one - and
    // the first version of this suite could not tell, because its only drag went to the very end, where the
    // clamp hides the difference.
    // A chain of at least three, found by walking seeds in order rather than by picking one that happens
    // to work today - the first seed this file uses has only two modules besides Glue.
    Recipe generated;
    std::vector<ModuleId> chain;

    for (std::uint32_t seed = 1; seed < 64 && chain.size() < 3; ++seed)
    {
        generated = RecipeGenerator::generate (seed);
        chain.clear();

        for (int i = 0; i < generated.orderLength; ++i)
            if (static_cast<ModuleId> (generated.order[i]) != ModuleId::glue)
                chain.push_back (static_cast<ModuleId> (generated.order[i]));
    }

    REQUIRE (chain.size() >= 3);

    // Drop the first module just past the second one: insertion point 2 in a chain that still holds it.
    Overrides stored;
    overrides::reorder (stored, generated, chain[0], 2);

    REQUIRE (stored.order.size() == chain.size());

    INFO ("chain was " << info (chain[0]).id << ", " << info (chain[1]).id << ", " << info (chain[2]).id
                       << " - now " << stored.order[0] << ", " << stored.order[1] << ", "
                       << stored.order[2]);

    CHECK (stored.order[0] == info (chain[1]).id);
    CHECK (stored.order[1] == info (chain[0]).id);     // second, not third
    CHECK (stored.order[2] == info (chain[2]).id);

    // And leftwards needs no adjustment: the third module dropped before the first is first.
    Overrides back;
    overrides::reorder (back, generated, chain[2], 0);

    CHECK (back.order[0] == info (chain[2]).id);
    CHECK (back.order[1] == info (chain[0]).id);
    CHECK (back.order[2] == info (chain[1]).id);
}

TEST_CASE ("The bypass key under the reel and in the open module are one state", "[wiring][bypass]")
{
    // **The coupling that broke silently once** (D-124, D-125). Two keys show and set the same thing: the
    // power key under the reel and BYPASS in the open module. Both report through a callback and write
    // nothing themselves; both read `Overrides::bypassed`. The editor's two lambdas are the same one, which
    // calls `ShuffleFXProcessor::toggleBypass` and so `overrides::toggleBypass` - the call driven here.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    Overrides stored;

    MachineArt art;
    SlotMachine machine (art);
    machine.setChain (generated, generated, &stored, 1.0);

    auto presses = 0;
    ModuleId reported = ModuleId::glue;
    const auto toggle = [&] (ModuleId m) { ++presses; reported = m; };
    machine.onToggleBypass = toggle;

    auto reel = 0;

    while (reel < machine.getReelCount() && machine.getModule (reel) != module)
        ++reel;

    REQUIRE (reel < machine.getReelCount());

    // The key says what happened and changes nothing by itself.
    pressAt (machine, machine.boundsOf ({ SlotMachine::Part::bypass, reel }).getCentre());
    CHECK (presses == 1);
    CHECK (reported == module);
    CHECK (stored.modules.find (info (module).id) == stored.modules.end());

    // What the editor does with it.
    overrides::toggleBypass (stored, module);
    const auto playing = overrides::applyTo (generated, stored);
    machine.setChain (playing, generated, &stored, 1.0);
    CHECK (machine.getUnits()[static_cast<size_t> (reel)].bypassed);

    // The open module shows the same state and its BYPASS key reports the same module.
    ModulePanel panel (art);
    panel.onToggleBypass = toggle;
    openIn (panel, module, playing, generated, stored);

    pressAt (panel, panel.keyBounds (ModulePanel::Key::bypass).getCentre());
    CHECK (presses == 2);
    CHECK (reported == module);

    overrides::toggleBypass (stored, module);
    machine.setChain (overrides::applyTo (generated, stored), generated, &stored, 1.0);
    CHECK (! machine.getUnits()[static_cast<size_t> (reel)].bypassed);
}

TEST_CASE ("Bypass is not a lock and not an override", "[wiring][bypass]")
{
    // DESIGN.md 10.4 and D-29.4, checked rather than trusted: muting a module to compare it must not
    // quietly pin it into the chain, or the next shuffle would be a different shuffle because somebody
    // listened.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);

    Overrides stored;
    overrides::toggleBypass (stored, module);

    CHECK (! overrides::isLocked (stored, module));
    CHECK (overrides::lockedCount (stored) == 0);

    // And the generator is told nothing about it.
    const auto locks = overrides::locksFor (stored, generated);
    const auto i = static_cast<int> (module);

    CHECK (! locks.locked[i]);
    CHECK (! locks.removed[i]);
    CHECK (! locks.added[i]);
}

TEST_CASE ("A bypassed module is really not running", "[wiring][bypass][engine]")
{
    // **The question the brief asks: the state exists, but does it reach the audio.** The recipe-level
    // wiring is checked above; this drives `ShuffleEngine`, which is what the plugin runs.
    //
    // Two claims, and the second is the one with teeth. The output has to *change* - otherwise the button
    // does nothing - and it has to become exactly what the same chain sounds like with that module taken
    // out of the order by hand. An engine that ran every registered module regardless of the order would
    // pass the first and fail the second.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    const auto module = firstActive (generated);
    REQUIRE (module != ModuleId::glue);

    const auto render = [] (const Recipe& recipe)
    {
        ShuffleEngine engine;
        engine.prepare (48000.0, 256, 2);
        engine.setRecipe (recipe);

        std::vector<float> out;
        juce::AudioBuffer<float> buffer (2, 256);

        for (int block = 0; block < 32; ++block)
        {
            for (int i = 0; i < 256; ++i)
            {
                const auto n = block * 256 + i;
                const auto value = static_cast<float> (std::sin (n * 0.02) * 0.4 + std::sin (n * 0.31) * 0.2);

                buffer.getWritePointer (0)[i] = value;
                buffer.getWritePointer (1)[i] = value;
            }

            engine.process (buffer, nullptr, {});

            for (int i = 0; i < 256; ++i)
                out.push_back (buffer.getReadPointer (0)[i]);
        }

        return out;
    };

    Overrides stored;
    overrides::toggleBypass (stored, module);

    // The chain without it, built by hand rather than by the same function under test.
    auto byHand = generated;
    byHand.modules[static_cast<int> (module)].active = false;

    auto write = 0;

    for (int i = 0; i < byHand.orderLength; ++i)
        if (byHand.order[i] != static_cast<std::uint8_t> (module))
            byHand.order[write++] = byHand.order[i];

    byHand.orderLength = static_cast<std::uint8_t> (write);

    const auto running = render (generated);
    const auto muted = render (overrides::applyTo (generated, stored));
    const auto without = render (byHand);

    REQUIRE (running.size() == muted.size());
    REQUIRE (muted.size() == without.size());

    // `exactlyEqual` rather than `==`, and not to quiet a warning: bit-identical is the claim, and the
    // plain operator would have the compiler warn that a float comparison is usually a mistake. Here it is
    // the point, so it is said in a way that reads as deliberate.
    auto differs = 0;

    for (size_t i = 0; i < running.size(); ++i)
        differs += juce::exactlyEqual (running[i], muted[i]) ? 0 : 1;

    INFO ("bypassing " << info (module).id << " changed " << differs << " of "
          << running.size() << " samples");
    CHECK (differs > 0);

    for (size_t i = 0; i < muted.size(); ++i)
    {
        INFO ("sample " << i);
        REQUIRE (juce::exactlyEqual (muted[i], without[i]));
    }
}
