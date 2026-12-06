#pragma once

#include "core/Seed.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace shufflefx::gui
{

/** The header (DESIGN.md 12.1, handoff 1): logo, seed LCD with the SEEDS key, undo and redo, the style
    switch, ALLE LÖSEN and SHUFFLE. Everything is drawn here and hit-tested against the same rectangles. */
class HeaderBar final : public juce::Component
{
public:
    enum class Button { seeds, undo, redo, unlockAll, shuffle };

    HeaderBar();

    void setSeedText (const juce::String& text);
    void setEdited (bool edited);
    void setMode (Mode mode);
    void setUndoState (bool canUndo, bool canRedo);
    void setLockedCount (int count);
    void setSeedsOpen (bool open);
    void setShufflePending (bool pending);

    std::function<void (Button)> onPress;
    std::function<void (Mode)> onModeChosen;

    // --- geometry --------------------------------------------------------------------------------------
    juce::Rectangle<int> logoBounds() const noexcept;
    juce::Rectangle<int> seedBounds() const noexcept;       ///< the LCD
    juce::Rectangle<int> buttonBounds (Button button) const noexcept;
    juce::Rectangle<int> styleBounds (Mode mode) const noexcept;
    juce::Rectangle<int> styleFrame() const noexcept;

    bool isEnabled (Button button) const noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void layoutItems();

    juce::String seedText;
    bool edited = false, undoOn = false, redoOn = false, seedsOpen = false, pending = false;
    Mode mode = Mode::rhythmic;
    int lockedCount = 0;

    juce::Rectangle<int> logo, seed, seeds, undo, redo, styles, unlock, shuffle;
    std::array<juce::Rectangle<int>, 4> styleKeys {};

    juce::Point<int> mouse { -1, -1 };
    bool shuffleDown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HeaderBar)
};

} // namespace shufflefx::gui
