#pragma once

#include "core/Recipe.h"
#include "gui/ModuleModel.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace shufflefx::gui
{

/** "MODUL EINSETZEN" (handoff 6): eleven modules in two columns over a darkened window. A module already in
    the rack is greyed and tagged IN KETTE; with five modules in the rack everything is. A new module goes in
    before Glue and comes with the values its sub-seed holds (DESIGN.md 10.5). */
class AddModuleMenu final : public juce::Component
{
public:
    AddModuleMenu();

    void setUnits (const std::vector<model::Unit>& units);

    std::function<void (ModuleId)> onAdd;
    std::function<void()> onDismiss;

    static constexpr int width = 432;

    juce::Rectangle<int> panelBounds() const noexcept;
    juce::Rectangle<int> itemBounds (int index) const noexcept;   ///< index 0..14 = ModuleId
    juce::Rectangle<int> closeBounds() const noexcept;
    bool isAvailable (ModuleId module) const noexcept;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    std::vector<model::Unit> units;
    juce::Point<int> mouse { -1, -1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AddModuleMenu)
};

} // namespace shufflefx::gui
