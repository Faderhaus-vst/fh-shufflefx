#include "gui/MasterSection.h"

#include "gui/Paint.h"

namespace shufflefx::gui
{

namespace col = theme::colour;

namespace
{

constexpr int inset = 14;
constexpr int titleY = 14;
constexpr int displayY = 38;
constexpr int meterY = 133;
constexpr int mixY = 168;
constexpr int mixSize = 118;
constexpr int lcdY = mixY + mixSize + 5;
constexpr int mixLabelY = lcdY + 22 + 5;
constexpr int gridY = mixLabelY + 14 + 11;
constexpr int cellWidth = 66;
constexpr int cellHeight = 69;
constexpr int rowGap = 8;

int indexOf (MasterSection::Control control) noexcept { return static_cast<int> (control); }

const char* labelOf (MasterSection::Control control) noexcept
{
    switch (control)
    {
        case MasterSection::Control::globalMix: return "GLOBAL MIX";
        case MasterSection::Control::amount:    return "AMOUNT";
        case MasterSection::Control::width:     return "WIDTH";
        case MasterSection::Control::inGain:    return "IN GAIN";
        case MasterSection::Control::outGain:   return "OUT GAIN";
    }

    return "";
}

} // namespace

MasterSection::MasterSection()
{
    setInterceptsMouseClicks (true, false);
}

void MasterSection::setControl (Control control, double normalised, double origin, const juce::String& text)
{
    auto& state = controls[static_cast<size_t> (indexOf (control))];

    if (juce::exactlyEqual (state.value, normalised) && juce::exactlyEqual (state.origin, origin) && state.text == text)
        return;

    state.value = juce::jlimit (0.0, 1.0, normalised);
    state.origin = origin;
    state.text = text;
    repaint();
}

void MasterSection::setSignal (const std::vector<float>& input, const std::vector<float>& output)
{
    signalIn = input;
    signalOut = output;
    repaint (displayBounds());
}

void MasterSection::setLevels (float left, float right)
{
    levelLeft = juce::jlimit (0.0f, 1.0f, left);
    levelRight = juce::jlimit (0.0f, 1.0f, right);
    repaint (meterBounds (0).getUnion (meterBounds (1)));
}

juce::Rectangle<int> MasterSection::displayBounds() const noexcept
{
    return { inset, displayY, getWidth() - 2 * inset, 84 };
}

juce::Rectangle<int> MasterSection::meterBounds (int channel) const noexcept
{
    return { inset + 2, meterY + channel * 14, getWidth() - 2 * inset - 4, 10 };
}

juce::Rectangle<int> MasterSection::mixLcdBounds() const noexcept
{
    return { (getWidth() - 76) / 2, lcdY, 76, 22 };
}

juce::Rectangle<int> MasterSection::knobBounds (Control control) const noexcept
{
    if (control == Control::globalMix)
        return { (getWidth() - mixSize) / 2, mixY, mixSize, mixSize };

    const auto index = indexOf (control) - 1;   // amount, width, in gain, out gain
    const auto column = index % 2, row = index / 2;
    const auto columnWidth = (getWidth() - 2 * inset) / 2;
    const auto cellX = inset + column * columnWidth + (columnWidth - cellWidth) / 2;
    const auto cellY = gridY + row * (cellHeight + rowGap);

    return { cellX + 11, cellY + 12, 44, 44 };
}

int MasterSection::controlAt (juce::Point<int> point) const noexcept
{
    for (int i = 0; i < numControls; ++i)
        if (knobBounds (static_cast<Control> (i)).contains (point))
            return i;

    return -1;
}

void MasterSection::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    paint::plate (g, area, paint::PlateKind::master);

    paint::screw (g, { 8.5f, 8.5f }, 0.0f);
    paint::screw (g, { area.getRight() - 8.5f, 8.5f }, juce::MathConstants<float>::pi * 0.25f);
    paint::screw (g, { 8.5f, area.getBottom() - 8.5f }, juce::MathConstants<float>::halfPi);
    paint::screw (g, { area.getRight() - 8.5f, area.getBottom() - 8.5f }, -juce::MathConstants<float>::pi * 0.25f);

    // --- title and legend ---
    const auto titleRow = juce::Rectangle<float> (inset + 4.0f, titleY, area.getWidth() - 2.0f * inset - 8.0f, 13.0f);
    g.setColour (col::text);
    g.setFont (theme::condensedFont (13.0f, theme::Weight::bold));
    theme::drawTracked (g, "MASTER", titleRow, 2.86f, juce::Justification::left);

    g.setFont (theme::monoFont (8.0f));

    const auto legend = [&] (float right, const juce::String& text, juce::Colour swatch)
    {
        const auto width = theme::trackedWidth (g.getCurrentFont(), text, 0.96f);
        g.setColour (col::textDim);
        theme::drawTracked (g, text, titleRow.withX (right - width).withWidth (width + 2.0f), 0.96f, juce::Justification::left);
        g.setColour (swatch);
        g.fillRect (right - width - 12.0f, titleRow.getCentreY() - 1.0f, 8.0f, 2.0f);
        return right - width - 12.0f - 8.0f;
    };

    const auto next = legend (titleRow.getRight(), "OUT", col::amber);
    legend (next, "IN", col::textDim);

    // --- signal display ---
    {
        const auto box = displayBounds().toFloat();
        paint::displayGround (g, box, false);

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (box.reduced (1.0f).toNearestInt());

        g.setColour (col::displayGrid);

        for (int i = 1; i < 4; ++i)
            g.fillRect (box.getX() + box.getWidth() * static_cast<float> (i) / 4.0f, box.getY(), 1.0f, box.getHeight());

        for (int i = 1; i < 4; ++i)
            g.fillRect (box.getX(), box.getY() + box.getHeight() * static_cast<float> (i) / 4.0f, box.getWidth(), 1.0f);

        const auto trace = [&box] (const std::vector<float>& points)
        {
            juce::Path path;
            const auto count = static_cast<int> (points.size());

            for (int i = 0; i < count; ++i)
            {
                const auto x = box.getX() + box.getWidth() * static_cast<float> (i) / static_cast<float> (juce::jmax (1, count - 1));
                const auto v = juce::jlimit (-1.0f, 1.0f, points[static_cast<size_t> (i)] * 1.4f);
                const auto y = box.getCentreY() - v * (box.getHeight() * 0.5f - 6.0f);

                if (i == 0)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }

            return path;
        };

        if (signalIn.size() > 1)
        {
            g.setColour (col::scopeIn);
            g.strokePath (trace (signalIn), juce::PathStrokeType (1.2f, juce::PathStrokeType::curved));
        }

        if (signalOut.size() > 1)
        {
            const auto out = trace (signalOut);
            g.setColour (col::amber.withAlpha (0.2f));
            g.strokePath (out, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved));
            g.setColour (col::amberLight);
            g.strokePath (out, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
        }

        g.setColour (col::textDim);
        g.setFont (theme::monoFont (8.0f));
        theme::drawTracked (g, "SIGNAL", { box.getX() + 7.0f, box.getY() + 5.0f, 60.0f, 10.0f }, 1.28f,
                            juce::Justification::left);

        paint::displayGlass (g, box, false);
    }

    // --- level meters ---
    for (int channel = 0; channel < 2; ++channel)
    {
        const auto row = meterBounds (channel).toFloat();
        g.setColour (col::textDim);
        g.setFont (theme::monoFont (8.0f));
        g.drawText (channel == 0 ? "L" : "R", row.withWidth (6.0f), juce::Justification::centredLeft, false);

        const auto bar = row.withTrimmedLeft (12.0f);
        const auto segmentWidth = (bar.getWidth() - 2.0f * (meterSegments - 1)) / meterSegments;
        const auto level = channel == 0 ? levelLeft : levelRight;
        const auto lit = juce::roundToInt (level * meterSegments);

        for (int k = 0; k < meterSegments; ++k)
        {
            const auto seg = juce::Rectangle<float> (bar.getX() + static_cast<float> (k) * (segmentWidth + 2.0f),
                                                     bar.getCentreY() - 2.5f, segmentWidth, 5.0f);
            paint::segment (g, seg, k >= meterSegments - 3 ? col::clip : col::amber, k < lit);
        }
    }

    // --- Global Mix ---
    {
        const auto& mix = controls[static_cast<size_t> (indexOf (Control::globalMix))];
        paint::bigKnob (g, knobBounds (Control::globalMix).toFloat(), static_cast<float> (mix.value));

        const auto lcd = mixLcdBounds().toFloat();
        paint::displayGround (g, lcd, true);

        const auto number = juce::String (juce::roundToInt (mix.value * 100.0));
        const auto numberFont = theme::monoFont (14.0f);
        const auto percentFont = theme::monoFont (9.0f);
        const auto numberWidth = juce::GlyphArrangement::getStringWidth (numberFont, number);
        const auto percentWidth = juce::GlyphArrangement::getStringWidth (percentFont, "%");
        const auto startX = lcd.getCentreX() - (numberWidth + 4.0f + percentWidth) * 0.5f;

        g.setFont (numberFont);
        g.setColour (col::amber.withAlpha (0.3f));
        g.drawText (number, juce::Rectangle<float> (startX - 0.5f, lcd.getY() + 1.0f, numberWidth + 2.0f, lcd.getHeight()), juce::Justification::centredLeft, false);
        g.setColour (col::amber);
        g.drawText (number, juce::Rectangle<float> (startX, lcd.getY() + 1.0f, numberWidth + 2.0f, lcd.getHeight()), juce::Justification::centredLeft, false);
        g.setFont (percentFont);
        g.setColour (col::lcdLabel);
        g.drawText ("%", juce::Rectangle<float> (startX + numberWidth + 4.0f, lcd.getY() + 3.0f, percentWidth + 2.0f, lcd.getHeight()), juce::Justification::centredLeft, false);

        paint::displayGlass (g, lcd, true);

        g.setColour (col::textValue);
        g.setFont (theme::condensedFont (12.0f, theme::Weight::semiBold));
        theme::drawTracked (g, "GLOBAL MIX", { 0.0f, static_cast<float> (mixLabelY), area.getWidth(), 14.0f }, 2.64f,
                            juce::Justification::horizontallyCentred);
    }

    // --- the four small knobs ---
    for (const auto control : { Control::amount, Control::width, Control::inGain, Control::outGain })
    {
        const auto& state = controls[static_cast<size_t> (indexOf (control))];
        const auto box = knobBounds (control).toFloat();

        g.setColour (col::label);
        g.setFont (theme::condensedFont (theme::size::fontLabel, theme::Weight::semiBold));
        theme::drawTracked (g, labelOf (control), box.withY (box.getY() - 12.0f).withHeight (11.0f).expanded (20.0f, 0.0f),
                            1.2f, juce::Justification::horizontallyCentred);

        paint::KnobLook look;
        look.value = static_cast<float> (state.value);
        look.origin = static_cast<float> (state.origin);
        paint::knob (g, box, look);

        g.setColour (col::textValue);
        g.setFont (theme::monoFont (theme::size::fontValue));
        g.drawText (state.text, box.withY (box.getBottom() + 1.0f).withHeight (12.0f).expanded (20.0f, 0.0f),
                    juce::Justification::centred, false);
    }
}

void MasterSection::mouseDown (const juce::MouseEvent& event)
{
    const auto index = controlAt (event.getPosition());

    if (index < 0)
        return;

    const auto control = static_cast<Control> (index);

    // Right click is the host's menu (automation, MIDI learn), not ours.
    if (event.mods.isPopupMenu())
    {
        if (onHostMenuRequested != nullptr)
            onHostMenuRequested (control);

        return;
    }

    dragging = index;
    dragValue = controls[static_cast<size_t> (index)].value;
    lastY = event.y;

    if (onGestureStart != nullptr)
        onGestureStart (control);
}

void MasterSection::mouseDrag (const juce::MouseEvent& event)
{
    if (dragging < 0)
        return;

    // Vertical only, up is more. The rate is read per step, so taking Shift up mid-drag does not jump.
    const auto travel = (dragging == indexOf (Control::globalMix) ? travelMix : travelSmall)
                      * (event.mods.isShiftDown() ? fineFactor : 1.0);

    dragValue = juce::jlimit (0.0, 1.0, dragValue - static_cast<double> (event.y - lastY) / travel);
    lastY = event.y;

    controls[static_cast<size_t> (dragging)].value = dragValue;
    repaint();

    if (onValueChange != nullptr)
        onValueChange (static_cast<Control> (dragging), dragValue);
}

void MasterSection::mouseUp (const juce::MouseEvent&)
{
    if (dragging < 0)
        return;

    const auto control = static_cast<Control> (dragging);
    dragging = -1;

    if (onGestureEnd != nullptr)
        onGestureEnd (control);
}

void MasterSection::mouseDoubleClick (const juce::MouseEvent& event)
{
    const auto index = controlAt (event.getPosition());

    if (index >= 0 && onDefaultRequested != nullptr)
        onDefaultRequested (static_cast<Control> (index));
}

} // namespace shufflefx::gui
