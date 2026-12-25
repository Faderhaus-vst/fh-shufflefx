#pragma once

#include "core/Recipe.h"

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <map>

namespace shufflefx::gui
{

/** The keys and knobs in `assets/machine/controls.png`. */
enum class Sprite
{
    holdOff, holdOn, holdSmallOff, holdSmallOn, modeOff, modeOn, utility, square, small, smallLit, wide, plus,
    shuffle, knobSmall, knobRed
};

/** The rendered pictures of the machine, at the size they are shown in (D-145).

    The files are twice to three times the size of the sheet. Drawing them small through the renderer would
    skip pixels, so each picture is averaged down once per display scale and then drawn one to one. The
    decoded originals are not kept, apart from the symbols, which are needed in several sizes. */
class MachineArt
{
public:
    /** Physical pixels per unit of the sheet. Everything already made is dropped when it changes. */
    void setScale (float physicalPixelsPerUnit);
    float getScale() const noexcept { return scale; }

    static constexpr int numLeverFrames = 9;

    /** The cabinet with `reels` reel windows (1 to 8), over the whole sheet. */
    const juce::Image& cabinet (int reels);

    void drawLever (juce::Graphics& g, int frame, juce::Rectangle<float> area);

    /** A key or knob with its top left corner at `at`. */
    void draw (juce::Graphics& g, Sprite sprite, juce::Point<float> at, float zoom = 1.0f, float opacity = 1.0f);
    static juce::Point<float> sizeOf (Sprite sprite) noexcept;

    void drawBulb (juce::Graphics& g, juce::Point<float> centre);

    /** The symbol of a module, `size` units square. */
    void drawSymbol (juce::Graphics& g, ModuleId module, juce::Point<float> at, float size, float opacity = 1.0f);

    /** One face of a reel: symbol and name on nothing, `width` units wide and `faceHeight` high. Always a
        software image, because the reel is composed from its rows. */
    const juce::Image& face (ModuleId module, float width);
    static constexpr float faceHeight = 134.0f;

private:
    const juce::Image& symbol (ModuleId module, float size);
    const juce::Image& cached (int key, const void* data, int bytes, float width, float height, bool forScreen = true);

    float scale = 1.0f;
    juce::Image symbolSheet;
    juce::Image cabinetImage;
    int cabinetReels = 0;
    std::map<int, juce::Image> pictures;
    std::map<std::pair<int, int>, juce::Image> symbols, faces;
};

/** `source` averaged down (or smoothed up) to exactly `width` x `height`. A software image. */
juce::Image resampled (const juce::Image& source, juce::Rectangle<int> area, int width, int height);

} // namespace shufflefx::gui
