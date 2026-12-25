#pragma once

#include "core/Recipe.h"
#include "gui/MachineArt.h"
#include "gui/ModuleModel.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace shufflefx::gui
{

/** "ADD MODULE AS REEL n" (DESIGN.md 12.5, D-145): the fifteen modules as cards over the reels, and RANDOM. A
    module already on the machine is greyed. A new one comes as the last reel before Glue, with the values its
    sub-seed holds (DESIGN.md 10.5), and is not on hold.

    Like the open module it leaves the header and the console to the machine. */
class AddModuleMenu final : public juce::Component
{
public:
    explicit AddModuleMenu (MachineArt& pictures);

    void setUnits (const std::vector<model::Unit>& units);

    std::function<void (ModuleId)> onAdd;
    std::function<void()> onRandom;
    std::function<void()> onDismiss;

    juce::Rectangle<float> panelBounds() const noexcept;
    juce::Rectangle<float> itemBounds (int index) const noexcept;   ///< index 0..14 = ModuleId
    juce::Rectangle<float> randomBounds() const noexcept;
    juce::Rectangle<float> closeBounds() const noexcept;
    bool isAvailable (ModuleId module) const noexcept;

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    MachineArt& art;
    std::vector<model::Unit> units;
    juce::Point<float> mouse { -1.0f, -1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AddModuleMenu)
};

} // namespace shufflefx::gui
