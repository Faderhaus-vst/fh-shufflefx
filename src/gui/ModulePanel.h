#pragma once

#include "core/Recipe.h"
#include "gui/MachineArt.h"
#include "gui/ModuleModel.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

namespace shufflefx::gui
{

/** An open module (DESIGN.md 12.4, D-145): a paper panel over the reels with every value as a slider, its
    rhythm shape, and its keys. Time shows the sixteen steps of the bar in place of the shape.

    It covers the whole sheet while it is open. A press beside it closes it, except on the console and the
    header, which stay usable: `hitTest` leaves those to the machine. */
class ModulePanel final : public juce::Component
{
public:
    explicit ModulePanel (MachineArt& pictures);

    void setModule (const model::Unit& unit, std::vector<model::Field> fields, const Recipe& playing);
    ModuleId getModule() const noexcept { return unit.module; }

    std::function<void()> onClose;
    std::function<void (ModuleId)> onToggleHold, onToggleBypass, onReroll, onReset;
    std::function<void (ModuleId, const juce::String& key, double value)> onParamChanged;
    std::function<void (ModuleId, const juce::String& key)> onParamReset;
    std::function<void()> onEditFinished;

    // --- geometry, on the sheet ----------------------------------------------------------------------------
    enum class Key { hold, bypass, reroll, reset, close };

    juce::Rectangle<float> panelBounds() const noexcept;
    juce::Rectangle<float> keyBounds (Key key) const noexcept;
    juce::Rectangle<float> fieldBounds (int field) const noexcept;   ///< name, value and slider
    juce::Rectangle<float> displayBounds() const noexcept;
    juce::Rectangle<float> shapeBounds (int shape) const noexcept;
    juce::Rectangle<float> stepBounds (int step) const noexcept;

    int getFieldCount() const noexcept { return static_cast<int> (rows.size()); }
    const model::Field& getField (int field) const { return fields[static_cast<size_t> (rows[static_cast<size_t> (field)])]; }
    bool hasShape() const noexcept { return shape >= 0; }
    bool hasSteps() const noexcept { return unit.module == ModuleId::time; }

    // Component
    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> trackBounds (int field) const noexcept;
    int fieldAt (juce::Point<float> position) const noexcept;
    void setFromMouse (juce::Point<float> position);

    MachineArt& art;
    model::Unit unit;
    std::vector<model::Field> fields;
    std::vector<int> rows;                  ///< the fields that get a slider, in order
    std::array<bool, 16> steps {};
    int shape = -1;

    juce::Point<float> mouse { -1.0f, -1.0f };
    int dragging = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulePanel)
};

} // namespace shufflefx::gui
