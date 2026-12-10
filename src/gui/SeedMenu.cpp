#include "gui/SeedMenu.h"
#include "i18n/PbI18n.h"

#include "core/SeedDelta.h"
#include "gui/ModuleModel.h"
#include "gui/Paint.h"

#include <optional>

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

constexpr int padding = 12;
constexpr int sectionGap = 10;

juce::String styleOf (const juce::String& seedText)
{
    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    if (delta::fromString (seedText, parsed, deltaResult) != seed::ParseResult::ok)
        return {};

    return model::modeLabel (seed::modeOf (parsed.seedValue));
}

} // namespace

SeedMenu::SeedMenu()
{
    setInterceptsMouseClicks (true, true);

    field.setFont (theme::monoFont (13.0f));
    field.setColour (juce::TextEditor::backgroundColourId, col::lcdField);
    field.setColour (juce::TextEditor::textColourId, col::amber);
    field.setColour (juce::TextEditor::outlineColourId, col::lcdFrame);
    field.setColour (juce::TextEditor::focusedOutlineColourId, col::amber);
    field.setColour (juce::TextEditor::highlightColourId, col::amber.withAlpha (0.3f));
    field.setColour (juce::CaretComponent::caretColourId, col::amber);
    field.setIndents (10, 8);
    field.setJustification (juce::Justification::centredLeft);
    field.setInputRestrictions (64);
    field.onReturnKey = [this] { load (field.getText()); };
    field.onTextChange = [this]
    {
        if (invalid)
        {
            invalid = false;
            field.setColour (juce::TextEditor::outlineColourId, col::lcdFrame);
            repaint();
        }
    };
    addAndMakeVisible (field);

    // The name for a favourite or a preset file. Plain text in the menu's own colours, not the LCD's amber.
    nameField.setFont (theme::monoFont (12.0f));
    nameField.setColour (juce::TextEditor::backgroundColourId, col::segOff);
    nameField.setColour (juce::TextEditor::textColourId, col::textValue);
    nameField.setColour (juce::TextEditor::outlineColourId, col::line);
    nameField.setColour (juce::TextEditor::focusedOutlineColourId, col::label);
    nameField.setColour (juce::TextEditor::highlightColourId, col::amber.withAlpha (0.3f));
    nameField.setColour (juce::CaretComponent::caretColourId, col::textValue);
    nameField.setIndents (10, 7);
    nameField.setJustification (juce::Justification::centredLeft);
    nameField.setInputRestrictions (48);
    nameField.setTextToShowWhenEmpty ("NAME", col::textDim);
    nameField.onReturnKey = [this]
    {
        if (onSaveFavorite != nullptr)
            onSaveFavorite (nameField.getText().trim());
    };
    addAndMakeVisible (nameField);

    copyTimer.done = [this] { copied = false; repaint(); };
}

void SeedMenu::setAnchor (juce::Point<int> topLeft)
{
    anchor = topLeft;
    resized();
    repaint();
}

void SeedMenu::setSeedText (const juce::String& plain, const juce::String& modified)
{
    plainSeed = plain;
    modifiedSeed = modified;
    repaint();
}

void SeedMenu::setHistory (const juce::StringArray& seeds)
{
    history = seeds;
    history.removeRange (maxRows, history.size());
    repaint();
}

void SeedMenu::setFavorites (const std::vector<persist::Favorites::Entry>& entries)
{
    favorites = entries;
    scroll = juce::jlimit (0, juce::jmax (0, getRowCount() * (rowHeight + 2) - listHeight), scroll);
    repaint();
}

void SeedMenu::prepareToShow()
{
    invalid = false;
    copied = false;
    scroll = 0;
    field.setColour (juce::TextEditor::outlineColourId, col::lcdFrame);
    field.setText (modifiedSeed.isNotEmpty() ? modifiedSeed : plainSeed, false);
    field.selectAll();
}

void SeedMenu::setTab (Tab which)
{
    tab = which;
    scroll = 0;
    repaint();
}

// --- geometry ------------------------------------------------------------------------------------------

juce::Rectangle<int> SeedMenu::panelBounds() const noexcept
{
    const auto height = padding + 10 + sectionGap + 32 + sectionGap + 30 + sectionGap + 30 + sectionGap + 31 + sectionGap
                      + listHeight + padding;
    return { anchor.x, anchor.y, width, height };
}

juce::Rectangle<int> SeedMenu::fieldBounds() const noexcept
{
    const auto p = panelBounds();
    return { p.getX() + padding, p.getY() + padding + 10 + sectionGap, width - 2 * padding - 6 - 62, 32 };
}

juce::Rectangle<int> SeedMenu::loadBounds() const noexcept
{
    const auto f = fieldBounds();
    return { f.getRight() + 6, f.getY(), 62, 32 };
}

juce::Rectangle<int> SeedMenu::nameBounds() const noexcept
{
    const auto f = fieldBounds();
    return { f.getX(), f.getBottom() + sectionGap, f.getWidth(), 30 };
}

juce::Rectangle<int> SeedMenu::saveBounds() const noexcept
{
    const auto n = nameBounds();
    return { n.getRight() + 6, n.getY(), 62, 30 };
}

juce::Rectangle<int> SeedMenu::copyBounds() const noexcept
{
    const auto n = nameBounds();
    const auto third = (width - 2 * padding - 12) / 3;
    return { n.getX(), n.getBottom() + sectionGap, third + 20, 30 };
}

juce::Rectangle<int> SeedMenu::exportBounds() const noexcept
{
    const auto c = copyBounds();
    const auto rest = (width - 2 * padding - 12 - c.getWidth()) / 2;
    return { c.getRight() + 6, c.getY(), rest, 30 };
}

juce::Rectangle<int> SeedMenu::importBounds() const noexcept
{
    const auto e = exportBounds();
    return e.withX (e.getRight() + 6);
}

juce::Rectangle<int> SeedMenu::tabBounds (Tab which) const noexcept
{
    const auto c = copyBounds();
    const auto half = (width - 2 * padding) / 2;
    return { c.getX() + (which == Tab::history ? 0 : half), c.getBottom() + sectionGap, half, 30 };
}

juce::Rectangle<int> SeedMenu::listBounds() const noexcept
{
    const auto t = tabBounds (Tab::history);
    return { t.getX(), t.getBottom() + 1 + sectionGap, width - 2 * padding, listHeight };
}

juce::Rectangle<int> SeedMenu::rowBounds (int row) const noexcept
{
    const auto list = listBounds();
    return { list.getX(), list.getY() + row * (rowHeight + 2) - scroll, list.getWidth() - 2, rowHeight };
}

juce::Rectangle<int> SeedMenu::starBounds (int row) const noexcept
{
    const auto r = rowBounds (row);
    return r.withLeft (r.getRight() - 28);
}

int SeedMenu::getRowCount() const noexcept
{
    return tab == Tab::history ? history.size() : static_cast<int> (favorites.size());
}

juce::String SeedMenu::getRowSeed (int row) const
{
    if (row < 0 || row >= getRowCount())
        return {};

    return tab == Tab::history ? history[row] : favorites[static_cast<size_t> (row)].seedString;
}

bool SeedMenu::isFavorite (const juce::String& seedText) const
{
    for (const auto& entry : favorites)
        if (entry.seedString == seedText)
            return true;

    return false;
}

void SeedMenu::resized()
{
    field.setBounds (fieldBounds());
    nameField.setBounds (nameBounds());
}

// --- painting ------------------------------------------------------------------------------------------

void SeedMenu::paint (juce::Graphics& g)
{
    const auto panel = panelBounds().toFloat();

    juce::DropShadow (col::black.withAlpha (0.7f), 40, { 0, 18 }).drawForRectangle (g, panel.toNearestInt());
    g.setColour (col::menu);
    g.fillRoundedRectangle (panel, theme::size::cornerMedium);
    g.setColour (col::menuLip);
    g.fillRect (panel.reduced (6.0f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
    g.setColour (col::line);
    g.drawRoundedRectangle (panel.reduced (0.5f), theme::size::cornerMedium, 1.0f);

    const auto buttonFont = theme::condensedFont (11.0f, theme::Weight::bold);

    g.setColour (col::label);
    g.setFont (theme::condensedFont (10.5f, theme::Weight::bold));
    theme::drawTracked (g, pb::tr ("seed.enter"),
                        { panel.getX() + padding, panel.getY() + padding, panel.getWidth() - 2.0f * padding, 10.0f }, 1.89f,
                        juce::Justification::left);

    if (invalid)
    {
        g.setColour (col::danger);
        g.setFont (theme::monoFont (8.0f));
        theme::drawTracked (g, pb::tr ("seed.invalid"), { panel.getX() + padding, panel.getY() + padding, panel.getWidth() - 2.0f * padding, 10.0f }, 0.8f,
                            juce::Justification::right);
    }

    // LADEN
    {
        const auto box = loadBounds().toFloat();
        g.setColour (box.contains (mouse.toFloat()) ? col::amberHoverTop : col::amber);
        g.fillRoundedRectangle (box, theme::size::cornerSmall);
        g.setColour (col::textOnAmber);
        g.setFont (theme::condensedFont (11.5f, theme::Weight::extraBold));
        theme::drawTracked (g, pb::tr ("seed.load"), box, 1.61f, juce::Justification::horizontallyCentred);
    }

    // A plain menu key: dark, framed, the label centred with an optional icon in front.
    const auto menuKey = [&] (juce::Rectangle<int> bounds, const juce::String& text, std::optional<paint::Icon> symbol,
                              juce::Colour ink, bool lit)
    {
        const auto box = bounds.toFloat();
        g.setColour (lit ? col::favRow : (box.contains (mouse.toFloat()) ? col::keyTop : col::menuItem));
        g.fillRoundedRectangle (box, theme::size::cornerSmall);
        g.setColour (lit ? col::lcdFrame : col::line);
        g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);

        const auto iconWidth = symbol.has_value() ? 19.0f : 0.0f;
        const auto w = iconWidth + theme::trackedWidth (buttonFont, text, 1.54f);
        const auto x = box.getCentreX() - w * 0.5f;

        if (symbol.has_value())
            paint::icon (g, *symbol, { x, box.getCentreY() - 6.5f, 13.0f, 13.0f }, 13.0f, ink, 2.0f, lit && *symbol == paint::Icon::star);

        g.setColour (ink);
        g.setFont (buttonFont);
        theme::drawTracked (g, text, { x + iconWidth, box.getY(), w + 2.0f, box.getHeight() }, 1.54f, juce::Justification::left);
    };

    // SPEICHERN keeps the chain as a favourite under the name; lit when the chain already is one.
    {
        const auto current = modifiedSeed.isNotEmpty() ? modifiedSeed : plainSeed;
        menuKey (saveBounds(), pb::tr ("seed.save"), std::nullopt, col::amber, isFavorite (current));
    }

    menuKey (copyBounds(), copied ? pb::tr ("seed.copied") : pb::tr ("seed.copy"), paint::Icon::copy, col::textValue, false);
    menuKey (exportBounds(), "EXPORT", std::nullopt, col::textValue, false);
    menuKey (importBounds(), "IMPORT", std::nullopt, col::textValue, false);

    // Tabs.
    {
        const auto line = tabBounds (Tab::history).toFloat();
        g.setColour (col::lineDim);
        g.fillRect (panel.getX() + padding, line.getBottom(), panel.getWidth() - 2.0f * padding, 1.0f);

        for (const auto which : { Tab::history, Tab::favorites })
        {
            const auto box = tabBounds (which).toFloat();
            const auto selected = which == tab;
            const auto text = which == Tab::history ? pb::tr ("seed.history", static_cast<int> (history.size()), maxRows)
                                                    : pb::tr ("seed.favorites", static_cast<int> (favorites.size()));

            g.setColour (selected ? col::text : col::textDim);
            g.setFont (buttonFont);
            theme::drawTracked (g, text, box, 1.54f, juce::Justification::horizontallyCentred);

            if (selected)
            {
                g.setColour (col::amber);
                g.fillRect (box.getX(), box.getBottom() - 1.0f, box.getWidth(), 2.0f);
            }
        }
    }

    // Rows.
    {
        const auto list = listBounds();
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (list);

        const auto current = modifiedSeed.isNotEmpty() ? modifiedSeed : plainSeed;

        for (int row = 0; row < getRowCount(); ++row)
        {
            const auto box = rowBounds (row).toFloat();

            if (! box.toNearestInt().intersects (list))
                continue;

            const auto seedText = getRowSeed (row);
            const auto isCurrent = seedText == current || seedText == plainSeed;
            const auto fav = tab == Tab::favorites || isFavorite (seedText);

            g.setColour (isCurrent ? col::favRow : (box.contains (mouse.toFloat()) ? col::menuItem : col::menuRow));
            g.fillRoundedRectangle (box, theme::size::cornerSmall);

            if (isCurrent)
            {
                g.setColour (col::lcdFrame);
                g.drawRoundedRectangle (box.reduced (0.5f), theme::size::cornerSmall, 1.0f);
            }

            const auto label = tab == Tab::favorites ? favorites[static_cast<size_t> (row)].name : seedText;

            g.setColour (isCurrent ? col::amber : col::textValue);
            g.setFont (theme::monoFont (11.5f));
            g.drawText (label, box.withTrimmedLeft (8.0f).withTrimmedRight (90.0f), juce::Justification::centredLeft, true);

            g.setColour (col::label);
            g.setFont (theme::condensedFont (10.0f, theme::Weight::semiBold));
            theme::drawTracked (g, styleOf (seedText), box.withTrimmedRight (36.0f), 1.4f, juce::Justification::right);

            paint::icon (g, paint::Icon::star, starBounds (row).toFloat(), 13.0f, fav ? col::amber : col::textDim, 2.0f, fav);
        }

        if (getRowCount() == 0)
        {
            g.setColour (col::label);
            g.setFont (theme::sansFont (12.0f));
            g.drawText (tab == Tab::favorites ? pb::tr ("seed.noFavorites") : pb::tr ("seed.noHistory"),
                        list.toFloat().withHeight (48.0f).reduced (8.0f, 0.0f), juce::Justification::centredLeft, true);
        }
    }
}

// --- mouse ---------------------------------------------------------------------------------------------

void SeedMenu::load (const juce::String& text)
{
    const auto trimmed = text.trim();

    if (trimmed.isEmpty() || onLoad == nullptr)
        return;

    if (! onLoad (trimmed))
    {
        invalid = true;
        field.setColour (juce::TextEditor::outlineColourId, col::danger);
        field.setColour (juce::TextEditor::focusedOutlineColourId, col::danger);
        repaint();
    }
}

void SeedMenu::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.getPosition();
    repaint (panelBounds());
}

void SeedMenu::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.getPosition();

    if (! panelBounds().contains (at))
    {
        if (onDismiss != nullptr)
            onDismiss();

        return;
    }

    if (loadBounds().contains (at))
    {
        load (field.getText());
        return;
    }

    if (copyBounds().contains (at))
    {
        if (onCopy != nullptr)
            onCopy();

        copied = true;
        copyTimer.startTimer (1200);
        repaint();
        return;
    }

    if (saveBounds().contains (at))
    {
        if (onSaveFavorite != nullptr)
            onSaveFavorite (nameField.getText().trim());

        return;
    }

    if (exportBounds().contains (at))
    {
        if (onExport != nullptr)
            onExport (nameField.getText().trim());

        return;
    }

    if (importBounds().contains (at))
    {
        if (onImport != nullptr)
            onImport();

        return;
    }

    for (const auto which : { Tab::history, Tab::favorites })
        if (tabBounds (which).contains (at))
        {
            setTab (which);
            return;
        }

    if (! listBounds().contains (at))
        return;

    for (int row = 0; row < getRowCount(); ++row)
    {
        if (! rowBounds (row).contains (at))
            continue;

        const auto seedText = getRowSeed (row);

        if (starBounds (row).contains (at))
        {
            if (onToggleFavorite != nullptr)
                onToggleFavorite (seedText);
        }
        else if (tab == Tab::favorites && onLoadFavorite != nullptr)
        {
            onLoadFavorite (favorites[static_cast<size_t> (row)]);
        }
        else
        {
            load (seedText);
        }

        return;
    }
}

void SeedMenu::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const auto content = getRowCount() * (rowHeight + 2);
    scroll = juce::jlimit (0, juce::jmax (0, content - listHeight), scroll - juce::roundToInt (wheel.deltaY * 120.0f));
    repaint (panelBounds());
}


} // namespace shufflefx::gui
