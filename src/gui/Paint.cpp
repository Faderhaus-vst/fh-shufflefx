#include "gui/Paint.h"

#include "dsp/Shapes.h"

namespace shufflefx::gui::paint
{

namespace col = theme::colour;

namespace
{

constexpr float pi = juce::MathConstants<float>::pi;

juce::Path rounded (juce::Rectangle<float> area, float radius)
{
    juce::Path path;
    path.addRoundedRectangle (area, radius);
    return path;
}

void fillVertical (juce::Graphics& g, const juce::Path& path, juce::Rectangle<float> area,
                   std::initializer_list<std::pair<double, juce::Colour>> stops)
{
    juce::ColourGradient gradient;
    gradient.point1 = { area.getX(), area.getY() };
    gradient.point2 = { area.getX(), area.getBottom() };
    gradient.isRadial = false;

    for (const auto& stop : stops)
        gradient.addColour (stop.first, stop.second);

    g.setGradientFill (gradient);
    g.fillPath (path);
}

/** A radial ground, centred at (`cx`, `cy`) as fractions of `area`, reaching `reach` of the wider side. */
void fillRadial (juce::Graphics& g, const juce::Path& path, juce::Rectangle<float> area, float cx, float cy,
                 float reach, juce::Colour inner, juce::Colour outer)
{
    const auto centre = juce::Point<float> (area.getX() + area.getWidth() * cx, area.getY() + area.getHeight() * cy);
    const auto radius = juce::jmax (area.getWidth(), area.getHeight()) * reach;

    g.setGradientFill (juce::ColourGradient (inner, centre, outer, centre.translated (radius, 0.0f), true));
    g.fillPath (path);
}

juce::Path svg (const char* data)
{
    return juce::Drawable::parseSVGPath (data);
}

} // namespace

// --- surfaces ------------------------------------------------------------------------------------------

void innerShadow (juce::Graphics& g, juce::Rectangle<float> area, float radius, float alpha, float depth)
{
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (rounded (area, radius));
    g.setGradientFill (juce::ColourGradient (col::black.withAlpha (alpha), 0.0f, area.getY(),
                                             col::black.withAlpha (0.0f), 0.0f, area.getY() + depth, false));
    g.fillRect (area.withHeight (depth));
}

void plate (juce::Graphics& g, juce::Rectangle<float> area, PlateKind kind)
{
    const auto radius = theme::size::cornerPlate;
    const auto shape = rounded (area, radius);

    // 1. Drop shadows: a tight dark one and a wide soft one.
    juce::DropShadow (col::black.withAlpha (0.85f), 2, { 0, 2 }).drawForPath (g, shape);

    if (kind == PlateKind::strip)
        juce::DropShadow (col::black.withAlpha (0.40f), 8, { 0, 4 }).drawForPath (g, shape);
    else if (kind == PlateKind::open)
        juce::DropShadow (col::black.withAlpha (0.50f), 16, { 0, 8 }).drawForPath (g, shape);
    else
        juce::DropShadow (col::black.withAlpha (0.45f), 12, { 0, 6 }).drawForPath (g, shape);

    // 2. The plate.
    if (kind == PlateKind::strip)
        fillVertical (g, shape, area, { { 0.0, col::stripTop }, { 0.2, col::plateMid2 }, { 1.0, col::plateBottom } });
    else if (kind == PlateKind::unit)
        fillVertical (g, shape, area, { { 0.0, col::plateTop }, { 0.07, col::plateMid1 },
                                        { 0.55, col::plateMid2 }, { 1.0, col::plateBottom } });
    else
        fillVertical (g, shape, area, { { 0.0, col::plateTop }, { 0.03, col::plateMid1 },
                                        { 0.45, col::plateMid2 }, { 1.0, col::plateBottom } });

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (shape);

    // 3. Gloss: a soft vertical band of light across the width.
    if (kind != PlateKind::strip)
    {
        juce::ColourGradient gloss (juce::Colours::white.withAlpha (0.0f), area.getX(), 0.0f,
                                    juce::Colours::white.withAlpha (0.0f), area.getRight(), 0.0f, false);
        gloss.addColour (0.38, juce::Colours::white.withAlpha (kind == PlateKind::open ? 0.035f : 0.04f));
        gloss.addColour (0.62, juce::Colours::white.withAlpha (0.0f));
        g.setGradientFill (gloss);
        g.fillRect (area);
    }

    // 4. Brushed lines: every 4 px a light line with a dark one under it.
    for (auto y = area.getBottom() - 1.0f; y > area.getY(); y -= 4.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.022f));
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        g.setColour (col::black.withAlpha (0.04f));
        g.fillRect (area.getX(), y - 1.0f, area.getWidth(), 1.0f);
    }

    // 5. Bevel: light above and left, dark below and right.
    g.setColour (juce::Colours::white.withAlpha (kind == PlateKind::strip ? 0.14f : 0.16f));
    g.fillRect (area.getX(), area.getY(), area.getWidth(), 1.0f);
    g.setColour (col::black.withAlpha (0.5f));
    g.fillRect (area.getX(), area.getBottom() - (kind == PlateKind::strip ? 1.0f : 2.0f), area.getWidth(),
                kind == PlateKind::strip ? 1.0f : 2.0f);

    if (kind != PlateKind::strip)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (area.getX(), area.getY(), 1.0f, area.getHeight());
        g.setColour (col::black.withAlpha (0.4f));
        g.fillRect (area.getRight() - 1.0f, area.getY(), 1.0f, area.getHeight());
    }
}

void groove (juce::Graphics& g, float x, float centreY, float height)
{
    g.setColour (col::grooveDark);
    g.fillRect (x, centreY - height * 0.5f, 1.0f, height);
    g.setColour (col::grooveLight);
    g.fillRect (x + 1.0f, centreY - height * 0.5f, 1.0f, height);
}

void rail (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto shape = rounded (area, 2.0f);

    juce::ColourGradient gradient (col::railLight, area.getX(), 0.0f, col::railDark, area.getRight(), 0.0f, false);
    gradient.addColour (0.45, col::railMid);
    g.setGradientFill (gradient);
    g.fillPath (shape);

    g.setColour (col::railHole);

    for (auto y = area.getY() + 8.0f; y < area.getBottom() - 2.0f; y += 16.0f)
        g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre ({ area.getCentreX(), y }));

    g.setColour (col::railEdge);
    g.drawRoundedRectangle (area.reduced (0.5f), 2.0f, 1.0f);
}

void screw (juce::Graphics& g, juce::Point<float> centre, float angleRadians, float diameter)
{
    const auto scale = diameter / 9.0f;

    g.setColour (col::black.withAlpha (0.55f));
    g.fillEllipse (juce::Rectangle<float> (9.2f * scale, 9.2f * scale).withCentre (centre.translated (0.0f, 0.6f * scale)));

    const auto head = juce::Rectangle<float> (8.8f * scale, 8.8f * scale).withCentre (centre);
    const auto focus = juce::Point<float> (head.getX() + head.getWidth() * 0.35f, head.getY() + head.getHeight() * 0.3f);

    juce::ColourGradient metal (col::screwLight, focus, col::screwDark, focus.translated (head.getWidth() * 0.8f, 0.0f), true);
    metal.addColour (0.5, col::screwMid);
    g.setGradientFill (metal);
    g.fillEllipse (head);

    g.setColour (col::edgeDark);
    g.drawEllipse (head, 0.5f);

    const auto reach = 2.4f * scale;
    const auto dx = std::cos (angleRadians) * reach, dy = std::sin (angleRadians) * reach;

    g.setColour (col::screwSlot);
    g.drawLine (centre.x - dx, centre.y - dy, centre.x + dx, centre.y + dy, 1.1f * scale);
}

void displayGround (juce::Graphics& g, juce::Rectangle<float> area, bool lcd, float radius)
{
    const auto shape = rounded (area, radius);

    // The lip below: one light pixel that makes the glass sit in the plate.
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (area.translated (0.0f, 1.0f), radius);

    if (lcd)
        fillRadial (g, shape, area, 0.5f, 1.2f, 0.7f, col::lcdIn, col::lcdOut);
    else
        fillRadial (g, shape, area, 0.5f, 0.4f, 0.75f, col::displayIn, col::displayOut);

    innerShadow (g, area, radius, 0.9f, lcd ? 6.0f : 8.0f);

    g.setColour (col::black);
    g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.0f);
}

void displayGlass (juce::Graphics& g, juce::Rectangle<float> area, bool lcd, float radius)
{
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (rounded (area, radius));

    // Scan lines every 3 px.
    g.setColour (lcd ? col::amber.withAlpha (0.035f) : juce::Colours::white.withAlpha (0.025f));

    for (auto y = area.getBottom() - 1.0f; y > area.getY(); y -= 3.0f)
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);

    // The glass itself, diagonal, always the last layer.
    const auto reach = juce::jmax (area.getWidth(), area.getHeight()) * 0.45f;
    juce::ColourGradient glass (juce::Colours::white.withAlpha (lcd ? 0.09f : 0.08f), area.getX(), area.getY(),
                                juce::Colours::white.withAlpha (0.0f), area.getX() + reach * 0.4f,
                                area.getY() + reach, false);
    g.setGradientFill (glass);
    g.fillRect (area);
}

// --- controls ------------------------------------------------------------------------------------------

float knobAngle (float position) noexcept
{
    return (-135.0f + 270.0f * juce::jlimit (0.0f, 1.0f, position)) * pi / 180.0f;
}

namespace
{

void arc (juce::Graphics& g, juce::Point<float> c, float r, float from, float to, float width,
          juce::Colour colour, bool roundCaps)
{
    const auto a = juce::jmin (from, to), b = juce::jmax (from, to);

    if (b - a < 0.004f)
        return;

    juce::Path path;
    path.addCentredArc (c.x, c.y, r, r, 0.0f, knobAngle (a), knobAngle (b), true);
    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved,
                                              roundCaps ? juce::PathStrokeType::rounded
                                                        : juce::PathStrokeType::butt));
}

juce::Point<float> polar (juce::Point<float> c, float r, float angle)
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

/** Skirt, knurl, cap, gloss and pointer, in units of `s` (1 = the 44 px knob's own pixels). */
void knobBody (juce::Graphics& g, juce::Point<float> c, float s, float skirt, float knurlFrom, int knurlCount,
               float cap, juce::Rectangle<float> gloss, float pointerFrom, float pointerTo, float angle,
               float shadowOffset, float groove, float pointer, float knurlWidth, float knurlAlpha)
{
    g.setColour (col::black.withAlpha (0.55f));
    g.fillEllipse (juce::Rectangle<float> (2.0f * (skirt + 0.1f * s), 2.0f * (skirt + 0.1f * s))
                       .withCentre (c.translated (0.0f, shadowOffset)));

    const auto skirtBox = juce::Rectangle<float> (2.0f * skirt, 2.0f * skirt).withCentre (c);
    juce::ColourGradient skirtFill (col::skirtTop, 0.0f, skirtBox.getY(), col::skirtBottom, 0.0f, skirtBox.getBottom(), false);
    skirtFill.addColour (0.45, col::skirtMid);
    g.setGradientFill (skirtFill);
    g.fillEllipse (skirtBox);

    g.setColour (col::edgeDark.withAlpha (knurlAlpha));

    for (int i = 0; i < knurlCount; ++i)
    {
        const auto a = static_cast<float> (i) / static_cast<float> (knurlCount) * 2.0f * pi;
        const auto p1 = polar (c, knurlFrom, a), p2 = polar (c, skirt, a);
        g.drawLine (p1.x, p1.y, p2.x, p2.y, knurlWidth);
    }

    const auto capBox = juce::Rectangle<float> (2.0f * cap, 2.0f * cap).withCentre (c);
    const auto focus = juce::Point<float> (capBox.getX() + capBox.getWidth() * 0.4f, capBox.getY() + capBox.getHeight() * 0.3f);
    juce::ColourGradient capFill (col::capLight, focus, col::capDark, focus.translated (capBox.getWidth() * 0.85f, 0.0f), true);
    capFill.addColour (0.55, col::capMid);
    g.setGradientFill (capFill);
    g.fillEllipse (capBox);
    g.setColour (col::edgeDark.withAlpha (0.7f));
    g.drawEllipse (capBox, 0.8f * s);

    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillEllipse (gloss);

    const auto p1 = polar (c, pointerFrom, angle), p2 = polar (c, pointerTo, angle);
    juce::Path line;
    line.startNewSubPath (p1);
    line.lineTo (p2);

    g.setColour (col::black.withAlpha (0.55f));
    g.strokePath (line, juce::PathStrokeType (groove, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (col::text);
    g.strokePath (line, juce::PathStrokeType (pointer, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace

void knob (juce::Graphics& g, juce::Rectangle<float> box, const KnobLook& look)
{
    const auto c = box.getCentre();

    arc (g, c, 18.5f, 0.0f, 1.0f, 5.0f, col::knobTrack, true);

    if (look.showRange)
        arc (g, c, 18.5f, look.rangeFrom, look.rangeTo, 5.0f, col::amber.withAlpha (0.28f), false);

    arc (g, c, 18.5f, look.origin, look.value, 2.5f, look.muted ? col::muted : col::amber, true);

    knobBody (g, c, 1.0f, 13.5f, 10.6f, 28, 10.2f,
              juce::Rectangle<float> (10.0f, 4.8f).withCentre ({ box.getX() + 19.5f, box.getY() + 17.6f }),
              3.0f, 9.5f, knobAngle (look.value), 2.0f, 3.4f, 1.6f, 0.8f, 0.6f);

    if (look.manual)
    {
        const auto dot = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ box.getRight() + 0.5f, box.getY() + 1.5f });
        g.setColour (col::cyan.withAlpha (0.35f));
        g.fillEllipse (dot.expanded (2.0f));
        g.setColour (col::cyan);
        g.fillEllipse (dot);
    }
}

void bigKnob (juce::Graphics& g, juce::Rectangle<float> box, float value)
{
    juce::Graphics::ScopedSaveState save (g);

    const auto s = box.getWidth() / 128.0f;
    g.addTransform (juce::AffineTransform::scale (s).translated (box.getX(), box.getY()));

    const auto c = juce::Point<float> (64.0f, 64.0f);

    for (int k = 0; k <= 30; ++k)
    {
        const auto t = static_cast<float> (k) / 30.0f;
        const auto a = knobAngle (t);
        const auto p1 = polar (c, 57.5f, a), p2 = polar (c, 62.0f, a);

        juce::Path tick;
        tick.startNewSubPath (p1);
        tick.lineTo (p2);
        g.setColour (t <= value + 0.001f ? col::amber : col::lineMid);
        g.strokePath (tick, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    arc (g, c, 52.0f, 0.0f, 1.0f, 6.0f, col::knobTrack, true);
    arc (g, c, 52.0f, 0.0f, value, 9.0f, col::amber.withAlpha (0.25f), true);
    arc (g, c, 52.0f, 0.0f, value, 4.0f, col::amberLight, true);

    knobBody (g, c, 1.0f, 43.0f, 35.0f, 64, 34.0f, juce::Rectangle<float> (34.0f, 14.0f).withCentre ({ 56.0f, 47.0f }),
              12.0f, 30.0f, knobAngle (value), 6.0f, 5.0f, 2.6f, 1.1f, 0.55f);

    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.drawEllipse (juce::Rectangle<float> (50.0f, 50.0f).withCentre (c), 1.0f);
}

void led (juce::Graphics& g, juce::Point<float> centre, float diameter, juce::Colour colour, bool on)
{
    const auto box = juce::Rectangle<float> (diameter, diameter).withCentre (centre);

    if (on)
    {
        // A soft halo (box-shadow 8 px and 16 px at 40 %): radial, fading to nothing.
        const auto halo = box.expanded (diameter * 0.9f);
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), centre, colour.withAlpha (0.0f),
                                                 centre.translated (halo.getWidth() * 0.5f, 0.0f), true));
        g.fillEllipse (halo);
    }

    g.setColour (col::ledOuter);
    g.fillEllipse (box.expanded (2.5f));
    g.setColour (col::ledRing);
    g.fillEllipse (box.expanded (1.5f));

    const auto focus = juce::Point<float> (box.getX() + diameter * 0.35f, box.getY() + diameter * 0.3f);
    juce::ColourGradient fill;
    fill.isRadial = true;
    fill.point1 = focus;
    fill.point2 = focus.translated (diameter * 0.8f, 0.0f);

    if (on)
    {
        fill.addColour (0.0, juce::Colours::white);
        fill.addColour (0.12, juce::Colours::white);
        fill.addColour (0.45, colour);
        fill.addColour (0.72, colour);
        fill.addColour (1.0, colour.darker (0.8f));
    }
    else
    {
        fill.addColour (0.0, col::ledOffLight);
        fill.addColour (0.1, col::ledOffLight);
        fill.addColour (0.55, col::ledOffMid);
        fill.addColour (1.0, col::ledOffDark);
    }

    g.setGradientFill (fill);
    g.fillEllipse (box);
}

juce::Colour key (juce::Graphics& g, juce::Rectangle<float> area, const KeyLook& look, float radius)
{
    const auto shape = rounded (area, radius);
    auto iconColour = look.icon;

    juce::Graphics::ScopedSaveState save (g);

    if (look.disabled)
        g.beginTransparencyLayer (0.35f);

    switch (look.kind)
    {
        case KeyLook::Kind::raised:
        {
            juce::DropShadow (col::black.withAlpha (0.75f), 2, { 0, 1 }).drawForPath (g, shape);
            fillVertical (g, shape, area, { { 0.0, look.hover ? col::keyHoverTop : col::keyTop },
                                            { 1.0, look.hover ? col::keyHoverBottom : col::keyBottom } });
            g.setColour (juce::Colours::white.withAlpha (0.15f));
            g.fillRect (area.reduced (radius * 0.5f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
            g.setColour (col::black.withAlpha (0.35f));
            g.fillRect (area.reduced (radius * 0.5f, 0.0f).withY (area.getBottom() - 2.0f).withHeight (1.0f));
            g.setColour (col::edgeDark);
            g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.0f);

            if (look.hover)
                iconColour = col::text;
            break;
        }

        case KeyLook::Kind::pressed:
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (area.translated (0.0f, 1.0f), radius);
            fillVertical (g, shape, area, { { 0.0, col::keyDownTop }, { 1.0, col::keyDownBottom } });
            innerShadow (g, area, radius, 0.9f, 5.0f);
            g.setColour (col::keyDownRim);
            g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.0f);
            iconColour = col::textDim;
            break;
        }

        case KeyLook::Kind::locked:
        {
            g.setColour (col::cyan.withAlpha (0.18f));
            g.fillRoundedRectangle (area.expanded (4.0f), radius + 4.0f);
            g.setColour (col::cyan.withAlpha (0.2f));
            g.fillRoundedRectangle (area.expanded (2.0f), radius + 2.0f);
            fillVertical (g, shape, area, { { 0.0, col::cyanTop }, { 1.0, col::cyanBottom } });
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.fillRect (area.reduced (radius * 0.5f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
            g.setColour (col::cyanRim);
            g.drawRoundedRectangle (area.reduced (0.5f), radius, 1.0f);
            iconColour = col::cyanIcon;
            break;
        }

        case KeyLook::Kind::autoLock:
        {
            g.setColour (col::cyan.withAlpha (0.1f));
            g.fillRoundedRectangle (area.expanded (2.0f), radius + 2.0f);
            fillVertical (g, shape, area, { { 0.0, col::autoTop }, { 1.0, col::autoBottom } });
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (area.reduced (radius * 0.5f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
            dashedRect (g, area.reduced (0.5f), radius, col::cyan, 3.0f, 2.0f);
            iconColour = col::cyan;
            break;
        }
    }

    if (look.disabled)
        g.endTransparencyLayer();

    return look.disabled ? iconColour.withMultipliedAlpha (0.35f) : iconColour;
}

void shuffleKey (juce::Graphics& g, juce::Rectangle<float> area, bool hover, bool down)
{
    const auto radius = theme::size::cornerMedium;
    const auto body = down ? area.translated (0.0f, 2.0f) : area;

    // Glow, metal frame (1 px light ring outside a 3 px dark one), then the rim below.
    g.setColour (col::amberDark.withAlpha (hover ? 0.22f : 0.14f));
    g.fillRoundedRectangle (area.expanded (9.0f).translated (0.0f, 4.0f), radius + 9.0f);
    g.setColour (col::shuffleFrame);
    g.fillRoundedRectangle (area.expanded (4.0f), radius + 4.0f);
    g.setColour (col::edgeDark);
    g.fillRoundedRectangle (area.expanded (3.0f), radius + 3.0f);

    if (! down)
    {
        g.setColour (col::amberRim);
        g.fillRoundedRectangle (area.translated (0.0f, 2.0f), radius);
    }

    const auto shape = rounded (body, radius);
    fillVertical (g, shape, body, { { 0.0, hover ? col::amberHoverTop : col::amberTop },
                                    { 1.0, hover ? col::amberHoverBottom : col::amberDark } });

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (shape);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.fillRect (body.withHeight (1.0f));
    g.setColour (col::black.withAlpha (0.18f));
    g.fillRect (body.withTop (body.getBottom() - 2.0f));
}

void segment (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, bool lit, bool glow)
{
    if (lit)
    {
        if (glow)
        {
            g.setColour (colour.withAlpha (0.3f));
            g.fillRoundedRectangle (area.expanded (2.0f), 2.0f);
        }

        g.setColour (colour);
        g.fillRoundedRectangle (area, 1.0f);
        return;
    }

    g.setColour (col::segOff);
    g.fillRoundedRectangle (area, 1.0f);
    g.setColour (col::black.withAlpha (0.8f));
    g.fillRect (area.withHeight (1.0f));
}

void slider (juce::Graphics& g, juce::Rectangle<float> area, const SliderLook& look)
{
    const auto w = area.getWidth();
    const auto x = [&] (float t) { return area.getX() + juce::jlimit (0.0f, 1.0f, t) * w; };

    // The random range: a band with two amber edges.
    const auto band = juce::Rectangle<float>::leftTopRightBottom (x (look.bandFrom), area.getY() + 1.0f,
                                                                  x (look.bandTo), area.getY() + 17.0f);
    g.setColour (col::amber.withAlpha (0.13f));
    g.fillRect (band);
    g.setColour (col::amber.withAlpha (0.8f));
    g.fillRect (band.withWidth (1.0f));
    g.fillRect (band.withLeft (band.getRight() - 1.0f));

    // Track, 6 high, sunk in.
    const auto track = juce::Rectangle<float> (area.getX(), area.getY() + 6.0f, w, 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (track.translated (0.0f, 1.0f), 3.0f);
    g.setColour (col::keyDownRim);
    g.fillRoundedRectangle (track, 3.0f);
    innerShadow (g, track, 3.0f, 1.0f, 2.0f);

    // Fill from the origin.
    const auto from = x (juce::jmin (look.origin, look.value)), to = x (juce::jmax (look.origin, look.value));
    g.setColour (look.muted ? col::muted : col::amber);
    g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (from, area.getY() + 7.0f, to, area.getY() + 11.0f), 2.0f);

    // The fader cap, 12 x 20.
    const auto cap = juce::Rectangle<float> (12.0f, 20.0f).withCentre ({ x (look.value), area.getY() + 9.0f });
    juce::DropShadow (col::black.withAlpha (0.85f), 3, { 0, 2 }).drawForRectangle (g, cap.toNearestInt());

    juce::ColourGradient metal (col::faderTop, 0.0f, cap.getY(), col::faderBottom, 0.0f, cap.getBottom(), false);
    metal.addColour (0.42, col::faderMid);
    metal.addColour (0.46, col::faderGroove);
    metal.addColour (0.54, col::faderGroove);
    metal.addColour (0.58, col::faderMid);
    g.setGradientFill (metal);
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (juce::Colours::white);
    g.fillRect (cap.reduced (2.0f, 0.0f).withTrimmedTop (1.0f).withHeight (1.0f));
    g.setColour (col::edgeDark);
    g.drawRoundedRectangle (cap.reduced (0.5f), 2.0f, 1.0f);

    if (look.manual)
    {
        const auto dot = juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ x (look.value), area.getY() - 4.5f });
        g.setColour (col::cyan.withAlpha (0.35f));
        g.fillEllipse (dot.expanded (2.0f));
        g.setColour (col::cyan);
        g.fillEllipse (dot);
    }
}

void dashedRect (juce::Graphics& g, juce::Rectangle<float> area, float radius, juce::Colour colour, float dash, float gap)
{
    juce::Path outline;
    outline.addRoundedRectangle (area, radius);

    juce::Path dashed;
    const float lengths[] = { dash, gap };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, lengths, 2);

    g.setColour (colour);
    g.fillPath (dashed);
}

float tagWidth (const juce::String& text)
{
    return theme::trackedWidth (theme::monoFont (theme::size::fontTag, true), text, 0.8f) + 10.0f;
}

void tag (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, TagKind kind)
{
    auto textColour = col::textValue;

    switch (kind)
    {
        case TagKind::muted:
            g.setColour (col::line);
            g.fillRoundedRectangle (area, 3.0f);
            break;
        case TagKind::locked:
            g.setColour (col::cyan);
            g.fillRoundedRectangle (area, 3.0f);
            textColour = col::cyanText;
            break;
        case TagKind::autoLock:
            dashedRect (g, area.reduced (0.5f), 3.0f, col::cyan, 2.0f, 2.0f);
            textColour = col::cyan;
            break;
        case TagKind::plain:
            g.setColour (col::line);
            g.fillRoundedRectangle (area, 2.0f);
            textColour = col::light;
            break;
        case TagKind::edit:
            g.setColour (col::amber);
            g.fillRoundedRectangle (area, 2.0f);
            textColour = col::textOnAmber;
            break;
    }

    g.setColour (textColour);
    g.setFont (theme::monoFont (kind == TagKind::plain || kind == TagKind::edit ? 7.5f : theme::size::fontTag, true));
    theme::drawTracked (g, text, area, 0.8f, juce::Justification::horizontallyCentred);
}

// --- icons ---------------------------------------------------------------------------------------------

namespace
{

juce::Path iconPath (Icon which, bool& fillDots)
{
    fillDots = false;
    juce::Path path;

    switch (which)
    {
        case Icon::chevronDown: return svg ("M7 10l5 5 5-5");
        case Icon::chevronUp:   return svg ("M7 14l5-5 5 5");
        case Icon::undo:        return svg ("M9 14L4 9l5-5 M4 9h10.5a5.5 5.5 0 0 1 0 11H11");
        case Icon::redo:        return svg ("M15 14l5-5-5-5 M20 9H9.5a5.5 5.5 0 0 0 0 11H13");
        case Icon::lockClosed:
            path.addRoundedRectangle (5.0f, 10.5f, 14.0f, 10.0f, 2.0f);
            path.addPath (svg ("M8 10.5V7.5a4 4 0 0 1 8 0v3"));
            return path;
        case Icon::lockOpen:
            path.addRoundedRectangle (5.0f, 10.5f, 14.0f, 10.0f, 2.0f);
            path.addPath (svg ("M8 10.5V7.5a4 4 0 0 1 7.6-1.8"));
            return path;
        case Icon::power:       return svg ("M12 3.5v8 M7 6.8a7 7 0 1 0 10 0");
        case Icon::dice:
            path.addRoundedRectangle (3.5f, 3.5f, 17.0f, 17.0f, 4.0f);
            fillDots = true;
            return path;
        case Icon::diceTwo:
            path.addRoundedRectangle (4.0f, 4.0f, 16.0f, 16.0f, 3.5f);
            fillDots = true;
            return path;
        case Icon::cross:       return svg ("M7 7l10 10 M17 7L7 17");
        case Icon::plus:        return svg ("M12 5v14 M5 12h14");
        case Icon::reset:       return svg ("M4.5 12a7.5 7.5 0 1 0 2.2-5.3 M4 4v4.5h4.5");
        case Icon::copy:
            path.addRoundedRectangle (8.0f, 8.0f, 12.0f, 12.0f, 2.0f);
            path.addPath (svg ("M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"));
            return path;
        case Icon::star:
            return svg ("M12 3.5l2.6 5.4 5.9.8-4.3 4.1 1 5.8L12 16.8l-5.2 2.8 1-5.8-4.3-4.1 5.9-.8z");
    }

    return path;
}

} // namespace

void icon (juce::Graphics& g, Icon which, juce::Rectangle<float> area, float size, juce::Colour colour,
           float stroke, bool filled)
{
    bool dots = false;
    auto path = iconPath (which, dots);

    const auto box = juce::Rectangle<float> (size, size).withCentre (area.getCentre());
    const auto scale = size / 24.0f;
    const auto transform = juce::AffineTransform::scale (scale).translated (box.getX(), box.getY());

    path.applyTransform (transform);
    g.setColour (colour);

    if (filled)
        g.fillPath (path);

    g.strokePath (path, juce::PathStrokeType (stroke * scale, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    if (dots)
    {
        const auto dot = [&] (float x, float y, float r)
        {
            g.fillEllipse (juce::Rectangle<float> (2.0f * r * scale, 2.0f * r * scale)
                               .withCentre ({ box.getX() + x * scale, box.getY() + y * scale }));
        };

        if (which == Icon::dice)
        {
            dot (8.5f, 8.5f, 1.6f);
            dot (12.0f, 12.0f, 1.6f);
            dot (15.5f, 15.5f, 1.6f);
        }
        else
        {
            dot (9.0f, 9.0f, 1.5f);
            dot (15.0f, 15.0f, 1.5f);
        }
    }
}

void grip (juce::Graphics& g, juce::Point<float> centre)
{
    g.setColour (col::grip);

    for (const auto y : { -5.0f, 0.0f, 5.0f })
        for (const auto x : { -2.0f, 2.0f })
            g.fillEllipse (juce::Rectangle<float> (2.6f, 2.6f).withCentre (centre.translated (x, y)));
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
