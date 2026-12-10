#pragma once

#include "persist/Favorites.h"
#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace shufflefx::gui
{

/** The SEEDS popover (DESIGN.md 12.5, handoff 6): a seed field with LADEN, SEED KOPIEREN and ALS FAVORIT,
    and two tabs - the history (the last 50 seeds of every instance) and the favourites - with a star on
    every row.

    It covers the whole window while it is open: a press outside the popover closes it, and nothing under
    it reacts to that press. */
class SeedMenu final : public juce::Component
{
public:
    SeedMenu();

    /** Where the popover sits, in this component's (the window's) coordinates. */
    void setAnchor (juce::Point<int> topLeft);

    void setSeedText (const juce::String& plain, const juce::String& modified);
    void setHistory (const juce::StringArray& seeds);
    void setFavorites (const std::vector<persist::Favorites::Entry>& entries);

    /** Shows the field's text, so it can be pasted over (DESIGN.md 12.5). */
    void prepareToShow();

    /** Load a seed. Returns false when it does not parse: the field turns red and keeps the text. */
    std::function<bool (const juce::String&)> onLoad;

    /** Load a row of the favourites tab: the whole entry, because it may carry the chain with its locks
        (D-140). Without it the row loads its seed string through `onLoad`. */
    std::function<bool (const persist::Favorites::Entry&)> onLoadFavorite;
    std::function<void()> onCopy;
    std::function<void (const juce::String& seedText)> onToggleFavorite;

    /** Keep the chain as it stands as a favourite under the name in the name field (D-134). An empty name
        means the seed itself. */
    std::function<void (const juce::String& name)> onSaveFavorite;

    /** Write a preset file, or read one (D-134). The name is the name field's text. */
    std::function<void (const juce::String& name)> onExport;
    std::function<void()> onImport;
    std::function<void()> onDismiss;

    static constexpr int width = 304;
    static constexpr int listHeight = 232;
    static constexpr int rowHeight = 28;
    static constexpr int maxRows = 50;

    enum class Tab { history, favorites };
    void setTab (Tab tab);

    /** The name field, for the editor to read and the tests to fill. */
    juce::TextEditor& getNameField() noexcept { return nameField; }
    Tab getTab() const noexcept { return tab; }

    // --- geometry, in this component's coordinates --------------------------------------------------------
    juce::Rectangle<int> panelBounds() const noexcept;
    juce::Rectangle<int> fieldBounds() const noexcept;
    juce::Rectangle<int> loadBounds() const noexcept;
    juce::Rectangle<int> copyBounds() const noexcept;
    juce::Rectangle<int> nameBounds() const noexcept;
    juce::Rectangle<int> saveBounds() const noexcept;
    juce::Rectangle<int> exportBounds() const noexcept;
    juce::Rectangle<int> importBounds() const noexcept;
    juce::Rectangle<int> tabBounds (Tab which) const noexcept;
    juce::Rectangle<int> listBounds() const noexcept;
    juce::Rectangle<int> rowBounds (int row) const noexcept;
    juce::Rectangle<int> starBounds (int row) const noexcept;

    int getRowCount() const noexcept;
    juce::String getRowSeed (int row) const;
    bool isInvalid() const noexcept { return invalid; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void load (const juce::String& text);
    bool isFavorite (const juce::String& seedText) const;

    struct CopyTimer final : juce::Timer
    {
        std::function<void()> done;
        void timerCallback() override { stopTimer(); if (done) done(); }
    };

    juce::Point<int> anchor { 156, 50 };
    juce::String plainSeed, modifiedSeed;
    juce::StringArray history;
    std::vector<persist::Favorites::Entry> favorites;
    Tab tab = Tab::history;
    int scroll = 0;
    bool invalid = false, copied = false;
    juce::Point<int> mouse { -1, -1 };

    juce::TextEditor field, nameField;
    CopyTimer copyTimer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeedMenu)
};

} // namespace shufflefx::gui
