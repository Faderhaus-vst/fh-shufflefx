// The "Effekt-Rack" GUI (DESIGN.md 12, D-133): geometry, states and what a press reports.
//
// The editor itself cannot be built here (an AudioProcessor needs the plugin build's defines), so each
// component is checked through the same geometry its mouse handling uses. The picture is checked by eye
// against the prototype; what is checked here is what a picture cannot show reliably - that nothing
// overlaps, that every state is told apart, and that a press lands on exactly one thing.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "gui/AddModuleMenu.h"
#include "gui/FooterBar.h"
#include "gui/HeaderBar.h"
#include "gui/Layout.h"
#include "gui/MasterSection.h"
#include "gui/ModuleModel.h"
#include "gui/RackView.h"
#include "gui/SeedMenu.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

using namespace shufflefx;
using namespace shufflefx::gui;

namespace
{

juce::MouseEvent eventAt (juce::Component& target, juce::Point<int> point)
{
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), point.toFloat(), juce::ModifierKeys(),
                             1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, juce::Time(), point.toFloat(), juce::Time(),
                             1, false);
}

void pressAt (juce::Component& target, juce::Point<int> point)
{
    target.mouseDown (eventAt (target, point));
    target.mouseUp (eventAt (target, point));
}

/** A rack that holds the chain of a seed, the way the processor builds it. */
struct Rig
{
    explicit Rig (std::uint32_t seed = 0x5EED1234u) : seedValue (seed), generated (RecipeGenerator::generate (seed))
    {
        rack.setSize (684, 520);
        refresh();
    }

    void refresh()
    {
        rolled = RecipeGenerator::generate (seedValue, overrides::locksFor (stored, rolledOrGenerated()));
        overrides::applyOrder (rolled, stored);
        hasRolled = true;
        // As the processor does it: every lock carries its values and its place (D-135, D-137).
        overrides::holdLocks (stored, rolled, overrides::applyTo (rolled, stored));
        rack.setChain (overrides::applyTo (rolled, stored), rolled, &stored, 1.0);
    }

    int itemOf (ModuleId module) const
    {
        for (int i = 0; i < static_cast<int> (rack.getItems().size()); ++i)
        {
            const auto& item = rack.getItems()[static_cast<size_t> (i)];

            if (item.unit >= 0 && rack.getUnits()[static_cast<size_t> (item.unit)].module == module)
                return i;
        }

        return -1;
    }

    ModuleId firstModule() const
    {
        for (const auto& unit : rack.getUnits())
            if (unit.module != ModuleId::glue && unit.module != ModuleId::time)
                return unit.module;

        return ModuleId::glue;
    }

    const Recipe& rolledOrGenerated() const { return hasRolled ? rolled : generated; }

    std::uint32_t seedValue;
    Recipe generated, rolled;
    bool hasRolled = false;
    Overrides stored;
    RackView rack;
};

void checkNoOverlap (const std::vector<juce::Rectangle<int>>& boxes)
{
    for (size_t i = 0; i < boxes.size(); ++i)
        for (size_t j = i + 1; j < boxes.size(); ++j)
        {
            INFO ("box " << i << " " << boxes[i].toString() << " and box " << j << " " << boxes[j].toString());
            CHECK (! boxes[i].intersects (boxes[j]));
        }
}

} // namespace

TEST_CASE ("The four regions sit where the handoff puts them", "[rack][layout]")
{
    const auto layout = Layout::forWindow ({ 0, 0, theme::size::windowWidth, theme::size::windowHeight });

    CHECK (layout.header == juce::Rectangle<int> (0, 0, 960, 56));
    CHECK (layout.master == juce::Rectangle<int> (12, 68, 240, 520));
    CHECK (layout.rack == juce::Rectangle<int> (264, 68, 684, 520));
    CHECK (layout.footer == juce::Rectangle<int> (0, 600, 960, 26));
}

TEST_CASE ("The faces are the ones that ship", "[rack][theme]")
{
    // D-23, D-133: compiled in, so the picture does not depend on what the machine happens to have.
    // The condensed cuts report their typographic family, "Barlow"; that they are the condensed ones shows
    // in the width - narrower than the same word in Archivo at the same size.
    CHECK (theme::condensedFont (12.0f).getTypefaceName().startsWith ("Barlow"));
    CHECK (juce::GlyphArrangement::getStringWidth (theme::condensedFont (12.0f), "SHUFFLE")
           < 0.85f * juce::GlyphArrangement::getStringWidth (theme::sansFont (12.0f), "SHUFFLE"));
    CHECK (theme::monoFont (12.0f).getTypefaceName() == "JetBrains Mono");
    CHECK (theme::sansFont (12.0f).getTypefaceName() == "Archivo");

    // Three weights of the condensed face, and they are three different cuts.
    const auto semi = theme::condensedFont (12.0f, theme::Weight::semiBold).getTypefaceStyle();
    const auto bold = theme::condensedFont (12.0f, theme::Weight::bold).getTypefaceStyle();
    const auto extra = theme::condensedFont (12.0f, theme::Weight::extraBold).getTypefaceStyle();
    CHECK (semi != bold);
    CHECK (bold != extra);

    // The size is the CSS size: an em of 20 is wider than an em of 10.
    CHECK (juce::GlyphArrangement::getStringWidth (theme::condensedFont (20.0f), "SHUFFLE")
           > 1.9f * juce::GlyphArrangement::getStringWidth (theme::condensedFont (10.0f), "SHUFFLE"));
}

TEST_CASE ("Everything in the header fits and nothing overlaps", "[rack][header]")
{
    HeaderBar header;
    header.setSize (960, 56);

    std::vector<juce::Rectangle<int>> boxes { header.logoBounds(), header.seedBounds(), header.styleFrame() };

    for (const auto button : { HeaderBar::Button::seeds, HeaderBar::Button::undo, HeaderBar::Button::redo,
                               HeaderBar::Button::unlockAll, HeaderBar::Button::shuffle })
        boxes.push_back (header.buttonBounds (button));

    for (const auto& box : boxes)
    {
        INFO (box.toString());
        CHECK (header.getLocalBounds().contains (box));
    }

    checkNoOverlap (boxes);

    // The style keys sit inside their frame.
    for (const auto mode : { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos })
        CHECK (header.styleFrame().contains (header.styleBounds (mode)));

    // The heights are the handoff's.
    CHECK (header.seedBounds().getHeight() == 34);
    CHECK (header.buttonBounds (HeaderBar::Button::undo).getHeight() == 30);
    CHECK (header.buttonBounds (HeaderBar::Button::shuffle).getHeight() == 38);
}

TEST_CASE ("A disabled header key reports nothing, an enabled one reports once", "[rack][header]")
{
    HeaderBar header;
    header.setSize (960, 56);

    std::vector<HeaderBar::Button> pressed;
    header.onPress = [&pressed] (HeaderBar::Button b) { pressed.push_back (b); };

    header.setUndoState (false, false);
    header.setLockedCount (0);

    pressAt (header, header.buttonBounds (HeaderBar::Button::undo).getCentre());
    pressAt (header, header.buttonBounds (HeaderBar::Button::unlockAll).getCentre());
    CHECK (pressed.empty());

    header.setUndoState (true, false);
    header.setLockedCount (2);

    pressAt (header, header.buttonBounds (HeaderBar::Button::undo).getCentre());
    pressAt (header, header.buttonBounds (HeaderBar::Button::unlockAll).getCentre());
    pressAt (header, header.buttonBounds (HeaderBar::Button::shuffle).getCentre());

    REQUIRE (pressed.size() == 3);
    CHECK (pressed[0] == HeaderBar::Button::undo);
    CHECK (pressed[1] == HeaderBar::Button::unlockAll);
    CHECK (pressed[2] == HeaderBar::Button::shuffle);

    // The style switch reports the mode, and only a different one.
    std::vector<Mode> modes;
    header.onModeChosen = [&modes] (Mode m) { modes.push_back (m); };
    header.setMode (Mode::rhythmic);
    pressAt (header, header.styleBounds (Mode::rhythmic).getCentre());
    pressAt (header, header.styleBounds (Mode::chaos).getCentre());
    REQUIRE (modes.size() == 1);
    CHECK (modes[0] == Mode::chaos);
}

TEST_CASE ("The rack stacks its units at the handoff's heights", "[rack]")
{
    Rig rig;
    const auto& items = rig.rack.getItems();

    REQUIRE (! items.empty());

    // Glue is last, at full height, and every module unit is 80 high.
    CHECK (rig.rack.getUnits().back().module == ModuleId::glue);
    CHECK (items.back().unit == static_cast<int> (rig.rack.getUnits().size()) - 1);

    const auto modules = model::moduleUnitCount (rig.rack.getUnits());
    auto slots = 0;

    for (const auto& item : items)
    {
        if (item.form == RackView::Form::slot)
        {
            ++slots;
            CHECK (item.bounds.getHeight() == RackView::slotHeight);
        }
        else
        {
            CHECK (item.form == RackView::Form::full);
            CHECK (item.bounds.getHeight() == RackView::unitHeight);
        }

        CHECK (rig.rack.getLocalBounds().contains (item.bounds));
    }

    CHECK (slots == (modules < model::maxRackModules ? 1 : 0));
    CHECK (items.front().bounds.getY() == 8);

    for (size_t i = 1; i < items.size(); ++i)
        CHECK (items[i].bounds.getY() == items[i - 1].bounds.getBottom() + RackView::gap);
}

TEST_CASE ("An open unit fills the rack and the others become strips", "[rack]")
{
    Rig rig;
    const auto module = rig.firstModule();
    REQUIRE (module != ModuleId::glue);

    rig.rack.setOpenModule (module);
    const auto open = rig.rack.openItem();
    REQUIRE (open >= 0);

    const auto& items = rig.rack.getItems();

    for (int i = 0; i < static_cast<int> (items.size()); ++i)
        if (i != open)
            CHECK (items[static_cast<size_t> (i)].bounds.getHeight() == RackView::stripHeight);

    // Down to eight pixels from the bottom, like the stack without an open unit starts eight from the top.
    CHECK (items.back().bounds.getBottom() == rig.rack.getHeight() - 8);

    // Every slider lies in the open unit, no two overlap, and none runs into the shape column.
    std::vector<juce::Rectangle<int>> sliders;

    for (int f = 0; f < static_cast<int> (rig.rack.getOpenFields().size()); ++f)
    {
        const auto box = rig.rack.sliderBounds (f);

        if (box.isEmpty())
            continue;

        INFO ("field " << f << " " << box.toString());
        CHECK (items[static_cast<size_t> (open)].bounds.contains (box));
        CHECK (! box.intersects (rig.rack.shapeDisplayBounds()));
        sliders.push_back (box);
    }

    CHECK (! sliders.empty());
    checkNoOverlap (sliders);

    // Only one unit is open: opening another closes the first.
    const auto glue = rig.itemOf (ModuleId::glue);
    pressAt (rig.rack, rig.rack.nameBounds (glue).getCentre());
    CHECK (rig.rack.getOpenModule() == ModuleId::glue);

    auto openCount = 0;

    for (const auto& item : rig.rack.getItems())
        if (item.form == RackView::Form::open)
            ++openCount;

    CHECK (openCount == 1);
}

TEST_CASE ("Keys, grip, name and knobs of a unit do not overlap", "[rack]")
{
    Rig rig;

    for (int i = 0; i < static_cast<int> (rig.rack.getItems().size()); ++i)
    {
        const auto& item = rig.rack.getItems()[static_cast<size_t> (i)];

        if (item.form != RackView::Form::full)
            continue;

        const auto module = rig.rack.getUnits()[static_cast<size_t> (item.unit)].module;
        std::vector<juce::Rectangle<int>> boxes { rig.rack.nameBounds (i) };

        for (const auto key : { RackView::Key::bypass, RackView::Key::lock, RackView::Key::reroll, RackView::Key::remove })
            if (! rig.rack.keyBounds (i, key).isEmpty())
                boxes.push_back (rig.rack.keyBounds (i, key));

        if (! rig.rack.gripBounds (i).isEmpty())
            boxes.push_back (rig.rack.gripBounds (i));

        for (int f = 0; f < 4; ++f)
            if (! rig.rack.knobBounds (i, f).isEmpty())
                boxes.push_back (rig.rack.knobBounds (i, f));

        INFO (info (module).displayName);

        for (const auto& box : boxes)
            CHECK (item.bounds.contains (box));

        checkNoOverlap (boxes);

        // Glue: no lock, no cross, no grip - it is always in and always last.
        const auto isGlue = module == ModuleId::glue;
        CHECK (rig.rack.keyBounds (i, RackView::Key::lock).isEmpty() == isGlue);
        CHECK (rig.rack.keyBounds (i, RackView::Key::remove).isEmpty() == isGlue);
        CHECK (rig.rack.gripBounds (i).isEmpty() == isGlue);
    }
}

TEST_CASE ("The four states of a unit are told apart", "[rack]")
{
    Rig rig;
    const auto module = rig.firstModule();
    REQUIRE (module != ModuleId::glue);

    const auto unitOf = [&rig, module]
    {
        return rig.rack.getUnits()[static_cast<size_t> (rig.rack.getItems()[static_cast<size_t> (rig.itemOf (module))].unit)];
    };

    CHECK (model::statusOf (unitOf()) == model::Status::none);

    overrides::toggleLock (rig.stored, rig.rolled, module);
    rig.refresh();
    CHECK (model::statusOf (unitOf()) == model::Status::locked);

    // Muted beats locked (handoff 5: STUMM before GESPERRT before AUTO-LOCK).
    overrides::toggleBypass (rig.stored, module);
    rig.refresh();
    CHECK (model::statusOf (unitOf()) == model::Status::muted);

    overrides::toggleBypass (rig.stored, module);
    overrides::toggleLock (rig.stored, rig.rolled, module);
    rig.refresh();

    // Added by hand is the automatic lock: dashed, AUTO-LOCK.
    ModuleId added = ModuleId::glue;

    for (int i = 0; i < numEffectModules && added == ModuleId::glue; ++i)
        if (! model::inRack (rig.rack.getUnits(), static_cast<ModuleId> (i)))
            added = static_cast<ModuleId> (i);

    REQUIRE (added != ModuleId::glue);
    overrides::add (rig.stored, added);
    rig.refresh();

    const auto item = rig.itemOf (added);
    REQUIRE (item >= 0);
    CHECK (model::statusOf (rig.rack.getUnits()[static_cast<size_t> (rig.rack.getItems()[static_cast<size_t> (item)].unit)])
           == model::Status::autoLock);

    // Removed by hand: a vent panel with a restore key, and the key reports the module.
    overrides::remove (rig.stored, module);
    rig.refresh();

    const auto removed = rig.itemOf (module);
    REQUIRE (removed >= 0);
    CHECK (rig.rack.getItems()[static_cast<size_t> (removed)].form == RackView::Form::removed);

    ModuleId restored = ModuleId::glue;
    rig.rack.onRestore = [&restored] (ModuleId m) { restored = m; };
    pressAt (rig.rack, rig.rack.keyBounds (removed, RackView::Key::restore).getCentre());
    CHECK (restored == module);
}

TEST_CASE ("A knob drag reports values and one finished edit", "[rack]")
{
    Rig rig;
    const auto module = rig.firstModule();
    const auto item = rig.itemOf (module);
    REQUIRE (item >= 0);

    const auto knob = rig.rack.knobBounds (item, 0);
    REQUIRE (! knob.isEmpty());

    std::vector<double> values;
    auto finished = 0;
    rig.rack.onParamChanged = [&values] (ModuleId, const juce::String&, double v) { values.push_back (v); };
    rig.rack.onEditFinished = [&finished] { ++finished; };

    rig.rack.mouseDown (eventAt (rig.rack, knob.getCentre()));
    rig.rack.mouseDrag (eventAt (rig.rack, knob.getCentre().translated (0, -20)));
    rig.rack.mouseDrag (eventAt (rig.rack, knob.getCentre().translated (0, -40)));
    rig.rack.mouseUp (eventAt (rig.rack, knob.getCentre().translated (0, -40)));

    CHECK (values.size() == 2);
    CHECK (finished == 1);
}

TEST_CASE ("A unit dragged down by its grip lands after the one it was dropped on", "[rack]")
{
    Rig rig;

    std::vector<int> movable;

    for (int i = 0; i < static_cast<int> (rig.rack.getItems().size()); ++i)
        if (! rig.rack.gripBounds (i).isEmpty())
            movable.push_back (i);

    REQUIRE (movable.size() >= 2);

    ModuleId moved = ModuleId::glue;
    auto toIndex = -1;
    rig.rack.onReorder = [&] (ModuleId m, int index) { moved = m; toIndex = index; };

    const auto grip = rig.rack.gripBounds (movable[0]).getCentre();
    rig.rack.mouseDown (eventAt (rig.rack, grip));
    rig.rack.mouseDrag (eventAt (rig.rack, grip.translated (0, RackView::unitHeight + RackView::gap)));
    rig.rack.mouseUp (eventAt (rig.rack, grip.translated (0, RackView::unitHeight + RackView::gap)));

    const auto first = rig.rack.getUnits()[static_cast<size_t> (rig.rack.getItems()[static_cast<size_t> (movable[0])].unit)].module;
    const auto second = rig.rack.getUnits()[static_cast<size_t> (rig.rack.getItems()[static_cast<size_t> (movable[1])].unit)].module;

    CHECK (moved == first);

    // An insertion point after the second module, which `overrides::reorder` turns into "second place".
    auto secondIndex = -1;

    for (int i = 0; i < rig.rolled.orderLength; ++i)
        if (static_cast<ModuleId> (rig.rolled.order[i]) == second)
            secondIndex = i;

    CHECK (toIndex == secondIndex + 1);

    overrides::reorder (rig.stored, rig.rolled, moved, toIndex);
    rig.refresh();
    CHECK (rig.rack.getUnits()[1].module == first);
}

TEST_CASE ("The front plate shows four values and never the shape choice", "[rack][model]")
{
    const auto generated = RecipeGenerator::generate (0x5EED1234u);

    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto fields = model::buildFields (generated, generated, module, nullptr, 1.0);
        const auto face = model::faceFields (fields, module);

        INFO (info (module).displayName);
        CHECK (face.size() <= 4);

        for (const auto f : face)
            CHECK (fields[static_cast<size_t> (f)].key != "Shape");

        if (module == ModuleId::time && generated.slotCount > 0)
        {
            REQUIRE (face.size() == 2);
            CHECK (fields[static_cast<size_t> (face[0])].key == "slot0.length");
            CHECK (fields[static_cast<size_t> (face[1])].key == "slot0.every");
        }
        else if (module != ModuleId::glue && module != ModuleId::time)
        {
            CHECK (face.size() == 4);
        }
    }
}

TEST_CASE ("The cyan dot marks an edit, not a lock", "[rack][model]")
{
    // A lock stores the rolled values to hold the sound (DESIGN.md 10.2); a dot on every one of them was the
    // first version of the old panel, and the screenshot showed it.
    const auto generated = RecipeGenerator::generate (0x5EED1234u);
    ModuleId module = ModuleId::glue;

    for (int i = 0; i < generated.orderLength && module == ModuleId::glue; ++i)
        if (paramTable (static_cast<ModuleId> (generated.order[i])).count > 0)
            module = static_cast<ModuleId> (generated.order[i]);

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::toggleLock (stored, generated, module);

    for (const auto& field : model::buildFields (overrides::applyTo (generated, stored), generated, module, &stored, 1.0))
        CHECK (! field.edited);

    const auto table = paramTable (module);
    auto index = -1;

    for (int i = 0; i < table.count && index < 0; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            index = i;

    REQUIRE (index >= 0);

    const auto range = model::editRange (generated, module, index);
    overrides::setParam (stored, module, table.specs[index].name, range.maximum);

    const auto fields = model::buildFields (overrides::applyTo (generated, stored), generated, module, &stored, 1.0);
    CHECK (fields[static_cast<size_t> (index)].edited);
}

TEST_CASE ("A Time step selects a slot position only where a slot may start", "[rack][model]")
{
    for (int step = 0; step < 16; ++step)
    {
        const auto position = model::positionForStep (step);

        if (position >= 0)
            CHECK (juce::roundToInt ((timePositions[position] - 1.0) * 4.0) == step);
    }

    // Beat 3 is the ninth sixteenth, beat 4.75 the last.
    CHECK (model::positionForStep (8) == 0);
    CHECK (model::positionForStep (15) == numTimePositions - 1);
    CHECK (model::positionForStep (0) == -1);
}

TEST_CASE ("The add menu offers what the rack does not hold, up to five", "[rack][menu]")
{
    Rig rig;

    AddModuleMenu menu;
    menu.setSize (960, 626);
    menu.setUnits (rig.rack.getUnits());

    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        INFO (info (module).displayName);
        CHECK (menu.isAvailable (module) == (! model::inRack (rig.rack.getUnits(), module)
                                             && model::moduleUnitCount (rig.rack.getUnits()) < model::maxRackModules));
        CHECK (menu.panelBounds().contains (menu.itemBounds (i)));
    }

    CHECK (! menu.isAvailable (ModuleId::glue));

    // A click on an available module reports it; a click outside the panel dismisses.
    ModuleId added = ModuleId::glue;
    auto dismissed = 0;
    menu.onAdd = [&added] (ModuleId m) { added = m; };
    menu.onDismiss = [&dismissed] { ++dismissed; };

    for (int i = 0; i < numEffectModules; ++i)
        if (menu.isAvailable (static_cast<ModuleId> (i)))
        {
            pressAt (menu, menu.itemBounds (i).getCentre());
            CHECK (added == static_cast<ModuleId> (i));
            break;
        }

    pressAt (menu, { 5, 5 });
    CHECK (dismissed == 1);

    // Five modules in the rack: nothing more goes in.
    while (model::moduleUnitCount (rig.rack.getUnits()) < model::maxRackModules)
    {
        for (int i = 0; i < numEffectModules; ++i)
            if (! model::inRack (rig.rack.getUnits(), static_cast<ModuleId> (i)))
            {
                overrides::add (rig.stored, static_cast<ModuleId> (i));
                break;
            }

        rig.refresh();
    }

    menu.setUnits (rig.rack.getUnits());

    for (int i = 0; i < numEffectModules; ++i)
        CHECK (! menu.isAvailable (static_cast<ModuleId> (i)));

    // And the free slot is gone from the rack.
    for (const auto& item : rig.rack.getItems())
        CHECK (item.form != RackView::Form::slot);
}

TEST_CASE ("The seed menu refuses a seed that does not load", "[rack][menu]")
{
    SeedMenu menu;
    menu.setSize (960, 626);
    menu.setSeedText ("V5-0000-000", "V5-0000-000");
    menu.setHistory ({ "V5-AAAA-AAA", "V5-BBBB-BBB" });
    menu.prepareToShow();

    juce::StringArray asked;
    menu.onLoad = [&asked] (const juce::String& text) { asked.add (text); return text == "V5-BBBB-BBB"; };

    // A row that loads and one that does not: the second turns the field red.
    pressAt (menu, menu.rowBounds (1).getCentre().withX (menu.rowBounds (1).getX() + 20));
    CHECK (! menu.isInvalid());
    pressAt (menu, menu.rowBounds (0).getCentre().withX (menu.rowBounds (0).getX() + 20));
    CHECK (menu.isInvalid());
    CHECK (asked == juce::StringArray ({ "V5-BBBB-BBB", "V5-AAAA-AAA" }));

    // The star on a row toggles that row's seed, not the current one.
    juce::String starred;
    menu.onToggleFavorite = [&starred] (const juce::String& s) { starred = s; };
    pressAt (menu, menu.starBounds (0).getCentre());
    CHECK (starred == "V5-AAAA-AAA");

    // Name, save, copy, export and import sit in the popover, apart; save and export pass the typed name.
    {
        std::vector<juce::Rectangle<int>> keys { menu.fieldBounds(), menu.loadBounds(), menu.nameBounds(), menu.saveBounds(),
                                                 menu.copyBounds(), menu.exportBounds(), menu.importBounds(),
                                                 menu.tabBounds (SeedMenu::Tab::history), menu.listBounds() };

        for (const auto& key : keys)
            CHECK (menu.panelBounds().contains (key));

        checkNoOverlap (keys);

        juce::String saved = "-", exported = "-";
        auto imports = 0;
        menu.onSaveFavorite = [&saved] (const juce::String& n) { saved = n; };
        menu.onExport = [&exported] (const juce::String& n) { exported = n; };
        menu.onImport = [&imports] { ++imports; };

        menu.getNameField().setText ("Mein Groove", false);
        pressAt (menu, menu.saveBounds().getCentre());
        pressAt (menu, menu.exportBounds().getCentre());
        pressAt (menu, menu.importBounds().getCentre());

        CHECK (saved == "Mein Groove");
        CHECK (exported == "Mein Groove");
        CHECK (imports == 1);
    }

    // Outside the popover is a dismissal.
    auto dismissed = 0;
    menu.onDismiss = [&dismissed] { ++dismissed; };
    pressAt (menu, { 900, 600 });
    CHECK (dismissed == 1);
}

TEST_CASE ("The footer counts the chain without Glue and writes the host's numbers", "[rack][footer]")
{
    const auto recipe = RecipeGenerator::generate (0x5EED1234u);

    FooterBar footer;
    footer.setSize (960, 26);
    footer.setChain (recipe, Overrides {});

    auto modules = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
        if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
            ++modules;

    CHECK (footer.getModuleCount() == modules);
    CHECK (footer.getBudgetSegments() >= 0);
    CHECK (footer.getBudgetSegments() <= FooterBar::budgetSegments);

    CHECK (footer.rateText() == "NOT CONNECTED");

    footer.setHostInfo (48000.0, 252);
    CHECK (footer.rateText() == "48.0 kHz");
    CHECK (footer.latencyText() == theme::utf8 ("LATENCY 252 SMP · 5.25 ms"));
}

TEST_CASE ("A master knob drags vertically and reports one gesture", "[rack][master]")
{
    MasterSection master;
    master.setSize (240, 520);

    // The five knobs lie in the column and do not touch.
    std::vector<juce::Rectangle<int>> boxes;

    for (int i = 0; i < MasterSection::numControls; ++i)
    {
        const auto box = master.knobBounds (static_cast<MasterSection::Control> (i));
        CHECK (master.getLocalBounds().contains (box));
        boxes.push_back (box);
    }

    boxes.push_back (master.displayBounds());
    boxes.push_back (master.mixLcdBounds());
    checkNoOverlap (boxes);

    master.setControl (MasterSection::Control::amount, 0.5, 0.0, "50 %");

    std::vector<double> values;
    auto starts = 0, ends = 0;
    master.onValueChange = [&values] (MasterSection::Control, double v) { values.push_back (v); };
    master.onGestureStart = [&starts] (MasterSection::Control) { ++starts; };
    master.onGestureEnd = [&ends] (MasterSection::Control) { ++ends; };

    const auto centre = master.knobBounds (MasterSection::Control::amount).getCentre();
    master.mouseDown (eventAt (master, centre));
    master.mouseDrag (eventAt (master, centre.translated (40, 0)));     // sideways does nothing
    master.mouseDrag (eventAt (master, centre.translated (40, -14)));   // up is more: 14 of 140 px
    master.mouseUp (eventAt (master, centre.translated (40, -14)));

    REQUIRE (values.size() == 2);
    CHECK (juce::approximatelyEqual (values[0], 0.5));
    CHECK (std::abs (values[1] - 0.6) < 1.0e-9);
    CHECK (starts == 1);
    CHECK (ends == 1);
}

TEST_CASE ("Every component paints a real chain without failing", "[rack][paint]")
{
    // Not a screenshot test: no file is written (screenshots of the Windows build are not committed). It
    // proves that each painter runs over a real chain in every form, which is where a bad index would show.
    Rig rig;
    overrides::add (rig.stored, ModuleId::time);
    rig.refresh();

    juce::Image image (juce::Image::ARGB, 960, 626, true);

    const auto render = [&image] (juce::Component& component)
    {
        juce::Graphics g (image);
        component.paintEntireComponent (g, true);
    };

    render (rig.rack);

    for (const auto& unit : rig.rack.getUnits())
        if (! unit.removedByHand)
        {
            rig.rack.setOpenModule (unit.module);
            render (rig.rack);
        }

    HeaderBar header;
    header.setSize (960, 56);
    header.setSeedText ("V5-59NH-T1Z");
    header.setEdited (true);
    render (header);

    MasterSection master;
    master.setSize (240, 520);
    master.setSignal (std::vector<float> (72, 0.3f), std::vector<float> (72, -0.2f));
    master.setLevels (0.8f, 0.95f);
    render (master);

    FooterBar footer;
    footer.setSize (960, 26);
    footer.setChain (rig.rolled, rig.stored);
    render (footer);

    SUCCEED();
}

TEST_CASE ("A unit is carried by its name, and a click on the name still opens it", "[rack][carry]")
{
    // Third listening test (D-137): the 14 px grip was not found. The whole left block of a unit carries it
    // now; whether a press was a click or a carry is decided by whether the mouse moved.
    Rig rig;

    std::vector<int> movable;

    for (int i = 0; i < static_cast<int> (rig.rack.getItems().size()); ++i)
        if (! rig.rack.carryBounds (i).isEmpty())
            movable.push_back (i);

    REQUIRE (movable.size() >= 2);

    const auto moduleAt = [&rig] (int item)
    {
        return rig.rack.getUnits()[static_cast<size_t> (rig.rack.getItems()[static_cast<size_t> (item)].unit)].module;
    };

    const auto first = moduleAt (movable[0]);
    const auto second = moduleAt (movable[1]);

    // The name and the grip both carry, and the carrying area is far larger than the grip.
    CHECK (rig.rack.carryBounds (movable[0]).contains (rig.rack.nameBounds (movable[0])));
    CHECK (rig.rack.carryBounds (movable[0]).contains (rig.rack.gripBounds (movable[0])));
    CHECK (rig.rack.carryBounds (movable[0]).getWidth() > 5 * rig.rack.gripBounds (movable[0]).getWidth());

    ModuleId moved = ModuleId::glue;
    auto toIndex = -1, opened = 0;
    rig.rack.onReorder = [&] (ModuleId m, int index) { moved = m; toIndex = index; };
    rig.rack.onOpenChanged = [&opened] (std::optional<ModuleId>) { ++opened; };

    // Carried down by the name, one unit further.
    const auto name = rig.rack.nameBounds (movable[0]).getCentre();
    const auto step = juce::Point<int> (0, RackView::unitHeight + RackView::gap);

    rig.rack.mouseDown (eventAt (rig.rack, name));
    rig.rack.mouseDrag (eventAt (rig.rack, name + step));
    rig.rack.mouseUp (eventAt (rig.rack, name + step));

    CHECK (moved == first);
    CHECK (opened == 0);
    CHECK (! rig.rack.getOpenModule().has_value());

    REQUIRE (toIndex >= 0);
    overrides::reorder (rig.stored, rig.rolled, moved, toIndex);
    rig.refresh();
    CHECK (rig.rack.getUnits()[0].module == second);
    CHECK (rig.rack.getUnits()[1].module == first);

    // A press that does not move is a click: the unit opens, and nothing is reordered.
    moved = ModuleId::glue;
    pressAt (rig.rack, rig.rack.nameBounds (rig.itemOf (first)).getCentre());

    CHECK (opened == 1);
    CHECK (moved == ModuleId::glue);
    REQUIRE (rig.rack.getOpenModule().has_value());
    CHECK (*rig.rack.getOpenModule() == first);

    // With a unit open the others are strips, and a strip is carried the same way: down, past the open unit.
    const auto strip = rig.itemOf (second);
    REQUIRE (rig.rack.getItems()[static_cast<size_t> (strip)].form == RackView::Form::strip);
    REQUIRE (! rig.rack.carryBounds (strip).isEmpty());

    const auto from = rig.rack.carryBounds (strip).getCentre();
    const auto to = juce::Point<int> (from.x, rig.rack.getItems()[static_cast<size_t> (rig.itemOf (first))].bounds.getCentreY() + 10);

    rig.rack.mouseDown (eventAt (rig.rack, from));
    rig.rack.mouseDrag (eventAt (rig.rack, to));
    rig.rack.mouseUp (eventAt (rig.rack, to));

    CHECK (moved == second);
}

TEST_CASE ("A click with an unsteady hand still opens the unit", "[rack][carry]")
{
    // The press moved far enough to count as a carry and came back: nothing was moved, the pointer is still
    // on the name, so it was a click (D-137). Without this a slightly shaky click did nothing at all.
    Rig rig;
    const auto module = rig.firstModule();
    REQUIRE (module != ModuleId::glue);

    auto reordered = 0;
    rig.rack.onReorder = [&reordered] (ModuleId, int) { ++reordered; };

    const auto name = rig.rack.nameBounds (rig.itemOf (module)).getCentre();

    rig.rack.mouseDown (eventAt (rig.rack, name));
    rig.rack.mouseDrag (eventAt (rig.rack, name.translated (0, 9)));
    rig.rack.mouseDrag (eventAt (rig.rack, name.translated (0, 2)));
    rig.rack.mouseUp (eventAt (rig.rack, name.translated (0, 2)));

    CHECK (reordered == 0);
    REQUIRE (rig.rack.getOpenModule().has_value());
    CHECK (*rig.rack.getOpenModule() == module);
}
