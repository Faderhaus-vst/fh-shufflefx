#include "gui/ModulePanel.h"

#include "core/Overrides.h"
#include "gui/Paint.h"
#include "i18n/PbI18n.h"

#include <utility>

namespace shufflefx::gui
{

namespace col = theme::colour;
namespace size = theme::size;

namespace
{

constexpr float left = 62.0f, leftWidth = 200.0f;          // symbol, name, keys
constexpr float middle = 292.0f, middleWidth = 688.0f;     // sliders
constexpr float right = 1010.0f, rightWidth = 232.0f;      // shape
constexpr float gap = 34.0f, thumbWidth = 18.0f;
constexpr int numShapeKeys = 8;

} // namespace

ModulePanel::ModulePanel (MachineArt& pictures) : art (pictures)
{
    setSize (size::windowWidth, size::windowHeight);
}

void ModulePanel::setModule (const model::Unit& newUnit, std::vector<model::Field> newFields, const Recipe& playing)
{
    unit = newUnit;
    fields = std::move (newFields);
    rows.clear();

    for (int i = 0; i < static_cast<int> (fields.size()); ++i)
        if (! fields[static_cast<size_t> (i)].blank && fields[static_cast<size_t> (i)].key != "Shape")
            rows.push_back (i);

    const auto index = model::indexOfParam (unit.module, "Shape");
    shape = index >= 0 ? static_cast<int> (playing.param (unit.module, index)) : -1;
    steps = model::timeSteps (playing);
    repaint();
}

// --- geometry ------------------------------------------------------------------------------------------

juce::Rectangle<float> ModulePanel::panelBounds() const noexcept { return { 34.0f, 130.0f, 1236.0f, 522.0f }; }

juce::Rectangle<float> ModulePanel::keyBounds (Key key) const noexcept
{
    const auto at = [] (int column, int row) -> juce::Rectangle<float>
    {
        return { left + 18.0f + static_cast<float> (column) * 86.0f, 420.0f + static_cast<float> (row) * 42.0f, 78.0f, 32.0f };
    };

    switch (key)
    {
        case Key::hold:   return at (0, 0);
        case Key::bypass: return at (1, 0);
        case Key::reroll: return at (0, 1);
        case Key::reset:  return at (1, 1);
        case Key::close:  return { right + rightWidth - 112.0f, 156.0f, 112.0f, 30.0f };
    }

    return {};
}

juce::Rectangle<float> ModulePanel::fieldBounds (int field) const noexcept
{
    // Two columns as long as they fit, three for a Time with two slots.
    const auto count = getFieldCount();
    const auto columns = count > 12 ? 3 : 2;
    const auto perColumn = juce::jmax (1, (count + columns - 1) / columns);
    const auto pitch = juce::jmin (79.0f, 462.0f / static_cast<float> (perColumn));
    const auto width = (middleWidth - gap * static_cast<float> (columns - 1)) / static_cast<float> (columns);

    return { middle + static_cast<float> (field % columns) * (width + gap), 160.0f + static_cast<float> (field / columns) * pitch, width, 49.0f };
}

juce::Rectangle<float> ModulePanel::trackBounds (int field) const noexcept
{
    return fieldBounds (field).withTrimmedTop (19.0f);
}

juce::Rectangle<float> ModulePanel::displayBounds() const noexcept { return { right, 200.0f, rightWidth, 190.0f }; }

juce::Rectangle<float> ModulePanel::shapeBounds (int key) const noexcept
{
    return { right + static_cast<float> (key % 4) * 59.5f, 404.0f + static_cast<float> (key / 4) * 54.0f, 53.5f, 46.0f };
}

juce::Rectangle<float> ModulePanel::stepBounds (int step) const noexcept
{
    // Four beats under each other, a sixteenth is a key.
    return { right + 12.0f + static_cast<float> (step % 4) * 53.0f, 212.0f + static_cast<float> (step / 4) * 43.0f, 49.0f, 37.0f };
}

bool ModulePanel::hitTest (int x, int y)
{
    juce::ignoreUnused (x);
    return y >= 126 && y < 660;
}

int ModulePanel::fieldAt (juce::Point<float> position) const noexcept
{
    for (int i = 0; i < getFieldCount(); ++i)
        if (trackBounds (i).expanded (2.0f, 0.0f).contains (position))
            return i;

    return -1;
}

// --- painting ------------------------------------------------------------------------------------------

void ModulePanel::paint (juce::Graphics& g)
{
    art.setScale (g.getInternalContext().getPhysicalPixelScaleFactor());
    paint::paper (g, panelBounds());

    const auto keyFont = theme::condensedFont (size::fontKey);
    const auto lift = [&] (juce::Rectangle<float> area)
    {
        if (area.contains (mouse))
        {
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRoundedRectangle (area.reduced (3.0f), size::cornerKey - 2.0f);
        }
    };

    // Who it is.
    art.drawSymbol (g, unit.module, { left + 16.0f, 152.0f }, 168.0f, unit.bypassed ? 0.45f : 1.0f);
    paint::text (g, juce::String (info (unit.module).displayName).toUpperCase(), { left, 326.0f, leftWidth, 36.0f },
                 theme::condensedFont (size::fontName, theme::Weight::extraBold), col::ink, 1.0f);
    paint::text (g, model::moduleDescription (unit.module), { left, 368.0f, leftWidth, 20.0f }, theme::condensedFont (size::fontHold), col::inkSoft, 0.5f);

    const auto hold = keyBounds (Key::hold);
    art.draw (g, unit.locked ? Sprite::holdOn : Sprite::holdOff, hold.getPosition());
    lift (hold);
    paint::text (g, "HOLD", hold, theme::condensedFont (size::fontHold, theme::Weight::extraBold), unit.locked ? col::onCyan : col::text, 0.8f);

    for (const auto& [key, label] : { std::pair<Key, juce::String> { Key::bypass, unit.bypassed ? pb::tr ("machine.muted") : juce::String ("BYPASS") },
                                      { Key::reroll, pb::tr ("panel.spin") }, { Key::reset, "RESET" } })
    {
        const auto area = keyBounds (key);
        art.draw (g, Sprite::utility, area.getPosition());
        lift (area.withHeight (30.0f));
        paint::text (g, label, area.withHeight (30.0f).reduced (6.0f, 0.0f), keyFont, col::text, 0.8f);
    }

    const auto close = keyBounds (Key::close);
    art.draw (g, Sprite::wide, close.getPosition());
    lift (close);
    paint::text (g, pb::tr ("panel.close"), close, keyFont, col::text, 0.8f);

    // Its values.
    for (int i = 0; i < getFieldCount(); ++i)
    {
        const auto& field = getField (i);
        const auto area = fieldBounds (i);
        const auto track = trackBounds (i);
        const auto groove = juce::Rectangle<float> (track.getX(), track.getY() + 10.0f, track.getWidth(), 10.0f);

        // The thumb never leaves the groove, so its middle runs over a little less than the whole width.
        const auto at = [&] (double position) { return track.getX() + thumbWidth * 0.5f + static_cast<float> (position) * (track.getWidth() - thumbWidth); };

        const auto valueFont = theme::monoFont (size::fontKey, true);
        paint::text (g, field.reading, area.withHeight (18.0f).withLeft (area.getCentreX()), valueFont, field.edited ? col::inkEdited : col::ink, 0.0f,
                     juce::Justification::centredRight);
        paint::text (g, field.label, area.withHeight (18.0f).withWidth (area.getWidth() * 0.62f), theme::condensedFont (size::fontBody), col::ink, 1.0f,
                     juce::Justification::centredLeft);

        g.setColour (col::slotLip);
        g.fillRoundedRectangle (groove.translated (0.0f, 1.0f), 5.0f);
        g.setColour (col::slot);
        g.fillRoundedRectangle (groove, 5.0f);

        const auto bar = [&] (double from, double to, juce::Colour colour)
        {
            const auto a = at (juce::jmin (from, to)), b = at (juce::jmax (from, to));
            g.setColour (colour);
            g.fillRoundedRectangle (a - 2.0f, groove.getY() + 2.0f, b - a + 4.0f, 6.0f, 3.0f);
        };

        bar (field.bandFrom, field.bandTo, col::slotBand);
        bar (field.origin, field.effective, field.edited ? col::cyan : col::slotFill);
        paint::sliderThumb (g, juce::Rectangle<float> (thumbWidth, 26.0f).withCentre ({ at (field.position), groove.getCentreY() }));
    }

    // Its rhythm.
    if (hasShape() || hasSteps())
    {
        const auto display = displayBounds();
        g.setColour (col::display);
        g.fillRoundedRectangle (display, size::cornerCard);

        if (hasSteps())
        {
            for (int k = 0; k < 16; ++k)
            {
                const auto step = stepBounds (k);
                const auto free = model::positionForStep (k) >= 0;
                g.setColour (steps[static_cast<size_t> (k)] ? col::amber : (free && step.contains (mouse) ? col::slotBand : col::segOff));
                g.fillRoundedRectangle (step, size::cornerSmall);

                if (free)
                {
                    g.setColour (col::gold);
                    g.drawRoundedRectangle (step.reduced (0.5f), size::cornerSmall, 1.0f);
                }
            }

            paint::text (g, pb::tr ("panel.steps"), { right, 398.0f, rightWidth, 20.0f }, theme::condensedFont (size::fontKey), col::ink, 0.6f);
        }
        else
        {
            g.setColour (col::grid);

            for (int i = 1; i < 4; ++i)
                g.fillRect (display.getX() + display.getWidth() * 0.25f * static_cast<float> (i), display.getY() + 8.0f, 1.0f, display.getHeight() - 16.0f);

            paint::shapeTrace (g, shape, display.reduced (6.0f, 18.0f), col::amber, 3.0f, 4);

            for (int k = 0; k < numShapeKeys; ++k)
            {
                const auto key = shapeBounds (k);
                const auto ink = paint::paperKey (g, key, key.contains (mouse), k == shape);
                paint::shapeTrace (g, k, key.reduced (9.0f, 14.0f), ink, 2.2f, 1);
            }

            paint::text (g, model::shapeName (shape), { right, 512.0f, rightWidth, 20.0f }, theme::condensedFont (size::fontBody), col::ink, 1.0f);
        }

        g.setColour (col::gold);
        g.drawRoundedRectangle (display.reduced (1.0f), size::cornerCard, 2.0f);
    }
}

// --- the hand -----------------------------------------------------------------------------------------

void ModulePanel::mouseMove (const juce::MouseEvent& event)
{
    mouse = event.position;
    repaint (panelBounds().getSmallestIntegerContainer());
}

void ModulePanel::setFromMouse (juce::Point<float> position)
{
    if (! juce::isPositiveAndBelow (dragging, getFieldCount()) || onParamChanged == nullptr)
        return;

    const auto track = trackBounds (dragging);
    const auto field = getField (dragging);
    onParamChanged (unit.module, field.key,
                    model::valueAt (field, (position.x - track.getX() - thumbWidth * 0.5f) / (track.getWidth() - thumbWidth)));
}

void ModulePanel::mouseDown (const juce::MouseEvent& event)
{
    const auto at = event.position;
    const auto module = unit.module;
    dragging = -1;

    if (event.mods.isPopupMenu())
        return;

    if (! panelBounds().contains (at) || keyBounds (Key::close).contains (at))
    {
        if (onClose != nullptr)
            onClose();

        return;
    }

    for (const auto& [key, callback] : { std::pair<Key, std::function<void (ModuleId)>*> { Key::hold, &onToggleHold }, { Key::bypass, &onToggleBypass },
                                         { Key::reroll, &onReroll }, { Key::reset, &onReset } })
        if (keyBounds (key).contains (at))
        {
            if (*callback != nullptr)
                (*callback) (module);

            return;
        }

    const auto choose = [this, module] (const juce::String& name, double value)
    {
        if (onParamChanged != nullptr)
            onParamChanged (module, name, value);

        if (onEditFinished != nullptr)
            onEditFinished();
    };

    if (hasSteps())
        for (int k = 0; k < 16; ++k)
            if (stepBounds (k).contains (at))
            {
                if (const auto position = model::positionForStep (k); position >= 0)
                    choose (slotKey (0, "position"), position);

                return;
            }

    if (hasShape())
        for (int k = 0; k < numShapeKeys; ++k)
            if (shapeBounds (k).contains (at))
            {
                choose ("Shape", k);
                return;
            }

    if ((dragging = fieldAt (at)) >= 0)
        setFromMouse (at);
}

void ModulePanel::mouseDrag (const juce::MouseEvent& event)
{
    if (dragging >= 0)
        setFromMouse (event.position);
}

void ModulePanel::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (dragging, -1) >= 0 && onEditFinished != nullptr)
        onEditFinished();
}

void ModulePanel::mouseDoubleClick (const juce::MouseEvent& event)
{
    if (const auto field = fieldAt (event.position); field >= 0 && onParamReset != nullptr)
    {
        dragging = -1;
        onParamReset (unit.module, juce::String (getField (field).key));
    }
}

} // namespace shufflefx::gui
