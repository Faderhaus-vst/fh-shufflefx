#include "gui/Paint.h"

#include "dsp/Shapes.h"

namespace shufflefx::gui::paint
{

namespace col = theme::colour;

float knobAngle (float position) noexcept
{
    return juce::degreesToRadians (-135.0f + 270.0f * juce::jlimit (0.0f, 1.0f, position));
}

void knobArc (juce::Graphics& g, juce::Point<float> centre, float radius, float from, float to, juce::Colour colour,
              float thickness)
{
    if (std::abs (to - from) < 0.004f)
        return;

    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, knobAngle (juce::jmin (from, to)),
                       knobAngle (juce::jmax (from, to)), true);
    g.setColour (colour);
    g.strokePath (arc, juce::PathStrokeType (thickness));
}

void knobPointer (juce::Graphics& g, juce::Point<float> centre, float position, float outer, float length, float width,
                  juce::Colour colour)
{
    juce::Path line;
    line.addRoundedRectangle (-width * 0.5f, -outer, width, length, width * 0.5f);
    line.applyTransform (juce::AffineTransform::rotation (knobAngle (position)).translated (centre));
    g.setColour (colour);
    g.fillPath (line);
}

void segment (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, bool lit)
{
    if (lit)
    {
        g.setColour (colour.withAlpha (0.22f));
        g.fillRoundedRectangle (area.expanded (1.5f), 3.0f);
    }

    g.setColour (lit ? colour : col::segOff);
    g.fillRoundedRectangle (area, 1.5f);
}

void text (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area, const juce::Font& font,
           juce::Colour colour, float tracking, juce::Justification justification)
{
    const auto width = theme::trackedWidth (font, label, tracking);
    const auto squeeze = width > area.getWidth() && width > 0.0f ? area.getWidth() / width : 1.0f;

    g.setColour (colour);
    g.setFont (squeeze < 1.0f ? font.withHorizontalScale (squeeze) : font);
    theme::drawTracked (g, label, area, tracking * squeeze, justification);
}

void glowText (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area, const juce::Font& font,
               float tracking, juce::Justification justification)
{
    for (const auto& offset : { juce::Point<float> { -1.5f, 0.0f }, { 1.5f, 0.0f }, { 0.0f, -1.5f }, { 0.0f, 1.5f },
                                { -3.0f, 0.0f }, { 3.0f, 0.0f }, { 0.0f, -3.0f }, { 0.0f, 3.0f } })
        text (g, label, area + offset, font, col::amberGlow.withAlpha (0.10f), tracking, justification);

    text (g, label, area, font, col::amber, tracking, justification);
}

void paper (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto radius = theme::size::cornerPaper;

    juce::Path outline;
    outline.addRoundedRectangle (area, radius);
    juce::DropShadow (col::black.withAlpha (0.7f), 40, { 0, 18 }).drawForPath (g, outline);

    g.setGradientFill (juce::ColourGradient::vertical (col::paperTop, area.getY(), col::paperBottom, area.getBottom()));
    g.fillPath (outline);
    g.setColour (col::gold);
    g.drawRoundedRectangle (area.reduced (4.0f), radius - 4.0f, 2.0f);
    g.setColour (col::paperLip);
    g.drawRoundedRectangle (area.reduced (1.5f), radius - 1.5f, 3.0f);
}

juce::Colour paperKey (juce::Graphics& g, juce::Rectangle<float> area, bool hover, bool lit)
{
    g.setColour (col::cardFoot);
    g.fillRoundedRectangle (area.translated (0.0f, 2.0f), theme::size::cornerKey);
    g.setColour (lit ? col::slotFill : (hover ? col::slotHover : col::slot));
    g.fillRoundedRectangle (area, theme::size::cornerKey);
    return lit ? col::onAmber : col::keyCream;
}

void sliderThumb (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (col::black.withAlpha (0.35f));
    g.fillRoundedRectangle (area.translated (0.0f, 2.5f).expanded (0.5f), 5.0f);

    juce::ColourGradient metal (col::thumbEdge, area.getX(), 0.0f, col::thumbDark, area.getRight(), 0.0f, false);
    metal.addColour (0.30, col::thumbLight);
    metal.addColour (0.55, col::thumbMid);
    g.setGradientFill (metal);
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (col::black.withAlpha (0.35f));
    g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);
}

namespace
{

juce::Path svg (const char* data)
{
    return juce::Drawable::parseSVGPath (data);
}

juce::Path iconPath (Icon which)
{
    switch (which)
    {
        case Icon::undo:  return svg ("M8 4L3 9l5 5 M3 9h11a6 6 0 0 1 0 12h-3");
        case Icon::redo:  return svg ("M16 4l5 5-5 5 M21 9H10a6 6 0 0 0 0 12h3");
        case Icon::power: return svg ("M12 3v9 M6.5 6.5a8 8 0 1 0 11 0");
        case Icon::spin:  return svg ("M20 12a8 8 0 1 1-2.5-5.8 M20 3v5h-5");
        case Icon::cross: return svg ("M5 5l14 14 M19 5L5 19");
        case Icon::plus:  return svg ("M12 4v16 M4 12h16");
        case Icon::copy:
        {
            juce::Path path;
            path.addRoundedRectangle (8.0f, 8.0f, 12.0f, 12.0f, 2.0f);
            path.addPath (svg ("M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"));
            return path;
        }
        case Icon::star:
            return svg ("M12 3.5l2.6 5.4 5.9.8-4.3 4.1 1 5.8L12 16.8l-5.2 2.8 1-5.8-4.3-4.1 5.9-.8z");
    }

    return {};
}

} // namespace

void icon (juce::Graphics& g, Icon which, juce::Rectangle<float> area, float size, juce::Colour colour, float stroke,
           bool filled)
{
    auto path = iconPath (which);
    const auto box = juce::Rectangle<float> (size, size).withCentre (area.getCentre());
    const auto scale = size / 24.0f;

    path.applyTransform (juce::AffineTransform::scale (scale).translated (box.getX(), box.getY()));
    g.setColour (colour);

    if (filled)
        g.fillPath (path);

    g.strokePath (path, juce::PathStrokeType (stroke * scale, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void shapeTrace (juce::Graphics& g, int shape, juce::Rectangle<float> area, juce::Colour colour, float thickness,
                 int cycles)
{
    juce::Path trace;
    constexpr int points = 60;

    for (int i = 0; i <= points; ++i)
    {
        const auto t = static_cast<double> (i) / points;
        const auto y = shapes::evaluate (static_cast<shapes::Shape> (juce::jlimit (0, 7, shape)),
                                         std::fmod (t * cycles, 1.0), 1.0, 0.5, 4);
        const auto px = area.getX() + static_cast<float> (t) * area.getWidth();
        const auto py = area.getBottom() - static_cast<float> (y) * area.getHeight();

        if (i == 0)
            trace.startNewSubPath (px, py);
        else
            trace.lineTo (px, py);
    }

    g.setColour (colour);
    g.strokePath (trace, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace shufflefx::gui::paint
