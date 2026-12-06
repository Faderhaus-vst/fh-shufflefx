#include "gui/HeaderBar.h"
#include "i18n/PbI18n.h"

#include "gui/ModuleModel.h"
#include "gui/Paint.h"

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

constexpr int sidePadding = 16;
constexpr int gap = 10;

constexpr Mode modes[] = { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos };

int textWidth (const juce::Font& font, const juce::String& text, float tracking)
{
    return juce::roundToInt (std::ceil (theme::trackedWidth (font, text, tracking)));
}

juce::String unlockText() { return pb::tr ("header.unlockAll"); }

} // namespace

HeaderBar::HeaderBar()
{
    setInterceptsMouseClicks (true, false);
}

void HeaderBar::setSeedText (const juce::String& text) { seedText = text; repaint(); }
void HeaderBar::setEdited (bool isEdited) { edited = isEdited; repaint(); }
void HeaderBar::setMode (Mode newMode) { mode = newMode; repaint(); }
void HeaderBar::setUndoState (bool canUndo, bool canRedo) { undoOn = canUndo; redoOn = canRedo; repaint(); }
void HeaderBar::setLockedCount (int count) { lockedCount = count; repaint(); }
void HeaderBar::setSeedsOpen (bool open) { seedsOpen = open; repaint(); }
void HeaderBar::setShufflePending (bool isPending)
{
    if (pending != isPending)
    {
        pending = isPending;
        repaint();
    }
}

void HeaderBar::resized()
{
    layoutItems();
}

void HeaderBar::layoutItems()
{
    const auto h = getHeight();
    const auto centred = [h] (int x, int width, int height) { return juce::Rectangle<int> (x, (h - height) / 2, width, height); };

    // From the left: logo 130, the LCD 150 joined to SEEDS, then undo and redo.
    auto x = sidePadding;
    logo = centred (x, 130, 40);
    x += 130 + gap;

    seed = centred (x, 150, 34);
    x += 150;

    const auto keyFont = theme::condensedFont (theme::size::fontButton, theme::Weight::bold);
    const auto seedsWidth = 12 + textWidth (keyFont, "SEEDS", 1.6f) + 5 + 12 + 10;
    seeds = centred (x, seedsWidth, 34);
    x += seedsWidth + gap;

    undo = centred (x, 30, 30);
    redo = centred (x + 34, 30, 30);

    // From the right: SHUFFLE, ALLE LÖSEN, then the style switch.
    auto right = getWidth() - sidePadding;

    const auto shuffleFont = theme::condensedFont (16.0f, theme::Weight::extraBold);
    const auto shuffleWidth = 12 + 18 + 8 + textWidth (shuffleFont, "SHUFFLE", 2.56f) + 16;
    shuffle = centred (right - shuffleWidth - 4, shuffleWidth, 38);   // 4 px metal frame outside
    right = shuffle.getX() - 4 - gap;

    const auto unlockWidth = 10 + 14 + 6 + textWidth (keyFont, unlockText(), 1.6f) + 10;
    unlock = centred (right - unlockWidth, unlockWidth, 30);
    right = unlock.getX() - gap;

    auto widths = std::array<int, 4> {};
    auto total = 2 * 3 + 4;   // gaps between keys plus the 2 px padding on both sides

    for (size_t i = 0; i < 4; ++i)
    {
        widths[i] = 16 + textWidth (keyFont, model::modeLabel (modes[i]), 1.38f);
        total += widths[i];
    }

    styles = centred (right - total - 2, total + 2, 34);   // 1 px border on both sides

    auto keyX = styles.getX() + 3;

    for (size_t i = 0; i < 4; ++i)
    {
        styleKeys[i] = centred (keyX, widths[i], 28);
        keyX += widths[i] + 2;
    }
}

juce::Rectangle<int> HeaderBar::logoBounds() const noexcept { return logo; }
juce::Rectangle<int> HeaderBar::seedBounds() const noexcept { return seed; }
juce::Rectangle<int> HeaderBar::styleFrame() const noexcept { return styles; }

juce::Rectangle<int> HeaderBar::styleBounds (Mode which) const noexcept
{
    return styleKeys[static_cast<size_t> (which)];
}

juce::Rectangle<int> HeaderBar::buttonBounds (Button button) const noexcept
{
    switch (button)
    {
        case Button::seeds:     return seeds;
        case Button::undo:      return undo;
        case Button::redo:      return redo;
        case Button::unlockAll: return unlock;
        case Button::shuffle:   return shuffle;
    }

    return {};
}

bool HeaderBar::isEnabled (Button button) const noexcept
{
    switch (button)
    {
        case Button::undo:      return undoOn;
        case Button::redo:      return redoOn;
        case Button::unlockAll: return lockedCount > 0;
        case Button::seeds:
        case Button::shuffle:   return true;
    }

    return true;
}

void HeaderBar::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();

    // Ground: a dark brushed bar with a light top edge and a shadow below.
    g.setGradientFill (juce::ColourGradient (col::headerTop, 0.0f, 0.0f, col::headerBottom, 0.0f, area.getBottom(), false));
    g.fillRect (area);

    for (auto y = area.getBottom() - 1.0f; y > 0.0f; y -= 4.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.018f));
        g.fillRect (0.0f, y, area.getWidth(), 1.0f);
    }

    g.setColour (juce::Colours::white.withAlpha (0.1f));
    g.fillRect (0.0f, 0.0f, area.getWidth(), 1.0f);
    g.setColour (col::keyDownRim);
    g.fillRect (0.0f, area.getBottom() - 1.0f, area.getWidth(), 1.0f);

    // --- logo ---
    {
        const auto box = logo.toFloat();
        const auto font = theme::condensedFont (theme::size::fontLogo, theme::Weight::extraBold);
        g.setFont (font);

        const auto tracking = 1.15f;
        const auto line = box.withHeight (24.0f).translated (0.0f, 2.0f);
        auto x = line.getX();

        const auto part = [&] (const juce::String& text, juce::Colour colour)
        {
            g.setColour (colour);
            theme::drawTracked (g, text, line.withX (x), tracking, juce::Justification::left);
            x += theme::trackedWidth (font, text, tracking) + tracking;
        };

        part ("SHUFFLE", col::text);
        part ("//", col::amber);
        part ("FX", col::text);

        g.setColour (col::textDim);
        g.setFont (theme::monoFont (8.0f));
        theme::drawTracked (g, pb::tr ("header.subtitle"), box.withTrimmedTop (27.0f).withHeight (10.0f), 1.9f,
                            juce::Justification::left);
    }

    // --- seed LCD, joined to SEEDS ---
    {
        const auto box = seed.toFloat();
        juce::Path lcdShape;
        lcdShape.addRoundedRectangle (box.getX(), box.getY(), box.getWidth(), box.getHeight(), 5.0f, 5.0f,
                                      true, false, true, false);

        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (box.translated (0.0f, 1.0f).withTrimmedLeft (4.0f));
        juce::ColourGradient ground (col::lcdIn, box.getCentreX(), box.getY() + box.getHeight() * 1.2f,
                                     col::lcdOut, box.getCentreX() + box.getWidth() * 0.7f,
                                     box.getY() + box.getHeight() * 1.2f, true);
        g.setGradientFill (ground);
        g.fillPath (lcdShape);
        paint::innerShadow (g, box, 5.0f, 0.9f, 6.0f);
        g.setColour (col::black);
        g.strokePath (lcdShape, juce::PathStrokeType (1.0f));

        g.setColour (col::lcdLabel);
        g.setFont (theme::monoFont (7.5f));
        theme::drawTracked (g, "SEED", { box.getX() + 10.0f, box.getY() + 6.0f, 60.0f, 9.0f }, 1.5f,
                            juce::Justification::left);

        const auto seedArea = juce::Rectangle<float> (box.getX() + 10.0f, box.getY() + 14.0f, box.getWidth() - 20.0f, 16.0f);
        g.setFont (theme::monoFont (theme::size::fontSeed));
        g.setColour (col::amber.withAlpha (0.25f));
        theme::drawTracked (g, seedText, seedArea.translated (0.0f, 0.5f).expanded (0.5f, 0.0f), 0.84f, juce::Justification::left);
        g.setColour (col::amber);
        theme::drawTracked (g, seedText, seedArea, 0.84f, juce::Justification::left);

        if (edited)
            paint::tag (g, { box.getRight() - 32.0f, box.getCentreY() - 6.0f, 24.0f, 12.0f }, "EDIT", paint::TagKind::edit);

        paint::displayGlass (g, box, true, 5.0f);
    }

    const auto keyFont = theme::condensedFont (theme::size::fontButton, theme::Weight::bold);
    const auto hovered = [this] (juce::Rectangle<int> r) { return r.contains (mouse); };

    // SEEDS
    {
        const auto box = seeds.toFloat();
        paint::KeyLook look;
        look.kind = seedsOpen ? paint::KeyLook::Kind::pressed : paint::KeyLook::Kind::raised;
        look.hover = hovered (seeds) && ! seedsOpen;
        paint::key (g, box, look, 5.0f);

        g.setColour (col::textValue);
        g.setFont (keyFont);
        theme::drawTracked (g, "SEEDS", box.withTrimmedLeft (12.0f), 1.6f, juce::Justification::left);
        paint::icon (g, paint::Icon::chevronDown, box.withTrimmedLeft (box.getWidth() - 22.0f).withWidth (12.0f), 12.0f,
                     col::textValue, 2.4f);
    }

    // undo, redo
    for (const auto button : { Button::undo, Button::redo })
    {
        const auto box = buttonBounds (button).toFloat();
        paint::KeyLook look;
        look.disabled = ! isEnabled (button);
        look.hover = ! look.disabled && hovered (buttonBounds (button));
        const auto ink = paint::key (g, box, look, 5.0f);
        paint::icon (g, button == Button::undo ? paint::Icon::undo : paint::Icon::redo, box, 16.0f, ink, 2.0f);
    }

    // style switch
    {
        const auto frame = styles.toFloat();
        g.setColour (col::segOff);
        g.fillRoundedRectangle (frame, 6.0f);
        g.setColour (col::lineDim);
        g.drawRoundedRectangle (frame.reduced (0.5f), 6.0f, 1.0f);

        for (size_t i = 0; i < 4; ++i)
        {
            const auto box = styleKeys[i].toFloat();
            const auto on = modes[i] == mode;

            if (on)
            {
                g.setColour (col::black);
                g.fillRoundedRectangle (box.translated (0.0f, 1.0f), 4.0f);
                g.setGradientFill (juce::ColourGradient (col::styleOnTop, 0.0f, box.getY(), col::styleOnBottom, 0.0f, box.getBottom(), false));
                g.fillRoundedRectangle (box, 4.0f);
                g.setColour (col::lineMid);
                g.fillRect (box.reduced (2.0f, 0.0f).withHeight (1.0f));
            }

            g.setColour (on ? col::amber : (hovered (styleKeys[i]) ? col::text : col::label));
            g.setFont (keyFont);
            theme::drawTracked (g, model::modeLabel (modes[i]), box, 1.38f, juce::Justification::horizontallyCentred);
        }
    }

    // ALLE LÖSEN
    {
        const auto box = unlock.toFloat();
        const auto active = lockedCount > 0;
        paint::KeyLook look;
        look.hover = active && hovered (unlock);

        juce::Graphics::ScopedSaveState save (g);

        if (! active)
            g.beginTransparencyLayer (0.45f);

        paint::key (g, box, look, 5.0f);
        const auto ink = active ? col::cyan : col::label;
        paint::icon (g, paint::Icon::lockOpen, box.withWidth (24.0f).translated (7.0f, 0.0f), 14.0f, ink, 2.0f);
        g.setColour (ink);
        g.setFont (keyFont);
        theme::drawTracked (g, unlockText(), box.withTrimmedLeft (30.0f), 1.6f, juce::Justification::left);

        if (! active)
            g.endTransparencyLayer();
    }

    // SHUFFLE
    {
        const auto box = shuffle.toFloat();
        const auto down = shuffleDown && hovered (shuffle);
        paint::shuffleKey (g, box, hovered (shuffle) || pending, down);

        const auto face = down ? box.translated (0.0f, 2.0f) : box;
        paint::icon (g, paint::Icon::dice, face.withWidth (18.0f).translated (12.0f, 0.0f), 18.0f, col::textOnAmber, 2.2f);
        g.setColour (col::textOnAmber);
        g.setFont (theme::condensedFont (16.0f, theme::Weight::extraBold));
        theme::drawTracked (g, "SHUFFLE", face.withTrimmedLeft (38.0f), 2.56f, juce::Justification::left);
    }
}

void HeaderBar::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.getPosition();
    repaint();
}

void HeaderBar::mouseExit (const juce::MouseEvent&)
{
    mouse = { -1, -1 };
    repaint();
}

void HeaderBar::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.getPosition();

    for (size_t i = 0; i < 4; ++i)
        if (styleKeys[i].contains (at))
        {
            if (onModeChosen != nullptr && modes[i] != mode)
                onModeChosen (modes[i]);

            return;
        }

    if (shuffle.contains (at))
    {
        shuffleDown = true;
        repaint();
        return;
    }

    // The LCD itself opens the menu too: it is the thing that shows the seed.
    if (seed.contains (at) && onPress != nullptr)
    {
        onPress (Button::seeds);
        return;
    }

    for (const auto button : { Button::seeds, Button::undo, Button::redo, Button::unlockAll })
        if (buttonBounds (button).contains (at))
        {
            // A disabled key reports nothing: undo with an empty stack, ALLE LÖSEN with nothing locked.
            if (isEnabled (button) && onPress != nullptr)
                onPress (button);

            return;
        }
}

void HeaderBar::mouseUp (const juce::MouseEvent& event)
{
    if (! shuffleDown)
        return;

    shuffleDown = false;
    repaint();

    if (shuffle.contains (event.getPosition()) && onPress != nullptr)
        onPress (Button::shuffle);
}

} // namespace shufflefx::gui
