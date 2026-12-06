#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "gui/ModuleModel.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <optional>
#include <vector>

namespace shufflefx::gui
{

/** The rack (DESIGN.md 12.3, 12.4, handoff 1): two rails and one unit per module, stacked - the modules in
    chain order, the free slot while there is room, and Glue last.

    A unit is drawn in one of four forms: **full** (80 px, the front plate with its knobs), **strip** (30 px,
    while another unit is open), **open** (fills the rest: every parameter as a slider, the shape preview or
    Time's mode and slot keys) and **removed** (a vent panel with a restore key). Only one unit is open at a
    time; clicking the name opens and closes it.

    The rack shows and reports. What a lock, a bypass or a value means lives in `overrides::`, and the
    editor calls the processor; the rack never touches a DSP object (CLAUDE.md, GUI). */
class RackView final : public juce::Component
{
public:
    RackView();

    /** What to show. `rolled` is the seed's recipe (it orders the units and keeps a bypassed module in
        place), `playing` the effective one the engine has (it carries the user's values). */
    void setChain (const Recipe& playing, const Recipe& rolled, const Overrides* stored, double amount);

    /** The open unit, if any. A module that left the rack closes. */
    void setOpenModule (std::optional<ModuleId> module);
    std::optional<ModuleId> getOpenModule() const noexcept { return openModule; }

    /** Seconds since the editor opened - the playheads of the shape preview and the Time steps. */
    void setClock (double seconds, double beatsPerSecond);

    /** Whether the add menu is up: the free slot then shows amber. */
    void setAddMenuOpen (bool open);

    // --- what the rack reports ---------------------------------------------------------------------------
    std::function<void (ModuleId)> onToggleBypass, onToggleLock, onReroll, onRemove, onRestore, onReset;
    std::function<void (std::optional<ModuleId>)> onOpenChanged;
    std::function<void()> onAddRequested;
    std::function<void (ModuleId, const juce::String& key, double value)> onParamChanged;
    std::function<void (ModuleId, const juce::String& key)> onParamReset;
    std::function<void()> onEditFinished;

    /** A unit was dragged by its grip. `toIndex` is an insertion point in the chain as it stands (see
        `overrides::reorder`). */
    std::function<void (ModuleId, int toIndex)> onReorder;

    // --- geometry, shared by painting and hit testing ----------------------------------------------------
    enum class Form { full, strip, open, removed, slot };

    struct Item
    {
        Form form = Form::full;
        int unit = -1;                 ///< index into the units, -1 for the free slot
        juce::Rectangle<int> bounds;
    };

    const std::vector<Item>& getItems() const noexcept { return items; }
    const std::vector<model::Unit>& getUnits() const noexcept { return units; }

    enum class Key { bypass, lock, reroll, remove, reset, collapse, restore, open };

    /** Where a key of a unit sits, or empty when that unit has no such key in its current form. */
    juce::Rectangle<int> keyBounds (int item, Key key) const;

    /** The name field (click to open), the grip, the knob of face field `n`, and in the open unit the
        slider of field `n`, shape key `n`, Time mode key `n` and Time step `n`. */
    juce::Rectangle<int> nameBounds (int item) const;
    juce::Rectangle<int> gripBounds (int item) const;

    /** Everything a unit can be carried by: the grip and the name of a full unit, the label of a strip. Empty
        for Glue, a removed unit and the open one (D-137). */
    juce::Rectangle<int> carryBounds (int item) const;
    juce::Rectangle<int> knobBounds (int item, int face) const;
    juce::Rectangle<int> sliderBounds (int field) const;
    juce::Rectangle<int> shapeKeyBounds (int shape) const;
    juce::Rectangle<int> modeKeyBounds (int mode) const;
    juce::Rectangle<int> stepBounds (int item, int step) const;
    juce::Rectangle<int> shapeDisplayBounds() const;

    /** Which item a point is on, or -1. */
    int itemAt (juce::Point<int> point) const noexcept;

    int openItem() const noexcept;
    const std::vector<model::Field>& getOpenFields() const noexcept { return openFields; }

    static constexpr int unitHeight = 80;
    static constexpr int stripHeight = 30;
    static constexpr int slotHeight = 36;
    static constexpr int gap = 4;
    static constexpr int railInset = 4;
    static constexpr int railWidth = 10;
    static constexpr double knobTravel = 140.0;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct FaceCache
    {
        std::vector<model::Field> fields;
        std::vector<int> face;
    };

    void layoutItems();
    void paintFull (juce::Graphics&, const Item&) const;
    void paintStrip (juce::Graphics&, const Item&) const;
    void paintOpen (juce::Graphics&, const Item&) const;
    void paintRemoved (juce::Graphics&, const Item&) const;
    void paintSlot (juce::Graphics&, const Item&) const;
    void paintKey (juce::Graphics&, int item, Key key) const;
    void paintNameBlock (juce::Graphics&, const Item&, juce::Rectangle<float> area, bool strip) const;
    void paintSteps (juce::Graphics&, const Item&, bool big) const;

    juce::Rectangle<int> zoneBounds (int item) const;
    int dropIndexFor (int item, int dy) const;

    Recipe playing {}, rolled {};
    const Overrides* overrides = nullptr;
    double amount = 1.0;

    std::vector<model::Unit> units;
    std::vector<FaceCache> faces;
    std::vector<model::Field> openFields;
    std::vector<Item> items;
    std::optional<ModuleId> openModule;
    std::array<bool, 16> steps {};

    double seconds = 0.0, beatsPerSecond = 2.0;
    bool addMenuOpen = false;

    juce::Point<int> mouse { -1, -1 };

    /** `pending` is a press on the name of a unit that has not moved yet: released in place it opens the
        unit, moved it becomes `grip` and the unit is carried (D-137). */
    enum class Drag { none, knob, slider, grip, pending };
    Drag drag = Drag::none;
    int dragItem = -1, dragField = -1, dragOffset = 0;
    double dragValue = 0.0;
    int lastY = 0, pressY = 0;

    /** The carry began as a press on the name, not on the grip. Such a carry that ends where it began, with
        the pointer still on the name, was a click with an unsteady hand and opens the unit (D-137). */
    bool carryFromName = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackView)
};

} // namespace shufflefx::gui
