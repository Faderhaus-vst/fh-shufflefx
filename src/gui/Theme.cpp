#include "gui/Theme.h"
#include "core/Recipe.h"

#include "ShuffleFXFonts.h"

#include <map>

namespace shufflefx::theme
{

namespace
{

/** The embedded faces, created once and held (D-23).

    **Deliberately never destroyed.** A `static std::map` of `Typeface::Ptr` is destroyed at process exit,
    after JUCE has shut down, and releasing a typeface then terminated the test runner with "mutex lock
    failed". A pointer that is allocated once and never freed has no destruction order to get wrong.

    A face that fails to load falls back to what the system has rather than to nothing. */
juce::Typeface::Ptr faceFor (const void* data, int size)
{
    static auto* const cache = new std::map<const void*, juce::Typeface::Ptr>();

    auto& entry = (*cache)[data];

    if (entry == nullptr)
        entry = juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));

    return entry;
}

/** CSS pixels are the em size; JUCE's "point height" is the same measure. */
juce::Font fontFor (juce::Typeface::Ptr face, float cssPixels)
{
    if (face == nullptr)
        return juce::Font (juce::FontOptions().withPointHeight (cssPixels));

    return juce::Font (juce::FontOptions (face).withPointHeight (cssPixels));
}

} // namespace

juce::Colour moduleColour (int moduleIndex) noexcept
{
    // TIME, GATE, FILTER, CHARACTER, DISTORTION, NOISE, SPACE, MODULATION, DELAY, REVERB, PITCH,
    // GRAIN, TONE, LO-FI, MOTION (the colour modules, D-142), GLUE
    static const juce::Colour colours[] =
    {
        juce::Colour (0xffffb224), juce::Colour (0xfff2e36b), juce::Colour (0xff5b8cff),
        juce::Colour (0xffd9a066), juce::Colour (0xffff6a3d), juce::Colour (0xffc9ccd2),
        juce::Colour (0xff9db0c8), juce::Colour (0xff7be0a0), juce::Colour (0xff3fb8a8),
        juce::Colour (0xffb48cff), juce::Colour (0xffff7eb6),
        juce::Colour (0xff8fd3ff), juce::Colour (0xffe6a8ff), juce::Colour (0xffc8b47a), juce::Colour (0xff5fe3d6),
        juce::Colour (0xffe8e2d0)
    };

    static_assert (std::size (colours) == numModules);
    return colours[juce::jlimit (0, numModules - 1, moduleIndex)];
}

juce::Font condensedFont (float cssPixels, Weight weight)
{
    switch (weight)
    {
        case Weight::semiBold:
            return fontFor (faceFor (fonts::BarlowCondensedSemiBold_ttf, fonts::BarlowCondensedSemiBold_ttfSize),
                            cssPixels);
        case Weight::bold:
            return fontFor (faceFor (fonts::BarlowCondensedBold_ttf, fonts::BarlowCondensedBold_ttfSize),
                            cssPixels);
        case Weight::extraBold:
            return fontFor (faceFor (fonts::BarlowCondensedExtraBold_ttf,
                                     fonts::BarlowCondensedExtraBold_ttfSize),
                            cssPixels);
    }

    return fontFor (nullptr, cssPixels);
}

juce::Font monoFont (float cssPixels, bool bold)
{
    return bold ? fontFor (faceFor (fonts::JetBrainsMonoBold_ttf, fonts::JetBrainsMonoBold_ttfSize), cssPixels)
                : fontFor (faceFor (fonts::JetBrainsMonoRegular_ttf, fonts::JetBrainsMonoRegular_ttfSize),
                           cssPixels);
}

juce::Font sansFont (float cssPixels)
{
    return fontFor (faceFor (fonts::ArchivoRegular_ttf, fonts::ArchivoRegular_ttfSize), cssPixels);
}

float trackedWidth (const juce::Font& font, const juce::String& label, float tracking)
{
    if (label.isEmpty())
        return 0.0f;

    auto total = 0.0f;

    for (int i = 0; i < label.length(); ++i)
        total += juce::GlyphArrangement::getStringWidth (font, label.substring (i, i + 1)) + tracking;

    return total - tracking;
}

void drawTracked (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area,
                  float tracking, juce::Justification justification)
{
    if (label.isEmpty())
        return;

    const auto font = g.getCurrentFont();
    const auto total = trackedWidth (font, label, tracking);

    auto x = area.getX();

    if (justification.testFlags (juce::Justification::horizontallyCentred))
        x = area.getCentreX() - total * 0.5f;
    else if (justification.testFlags (juce::Justification::right))
        x = area.getRight() - total;

    for (int i = 0; i < label.length(); ++i)
    {
        const auto glyph = label.substring (i, i + 1);
        const auto width = juce::GlyphArrangement::getStringWidth (font, glyph);

        g.drawText (glyph, juce::Rectangle<float> (x, area.getY(), width + 2.0f, area.getHeight()),
                    juce::Justification::centredLeft, false);

        x += width + tracking;
    }
}

} // namespace shufflefx::theme
