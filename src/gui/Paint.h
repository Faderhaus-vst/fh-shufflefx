#pragma once

#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** The drawing recipes of the rack (DESIGN.md 12.6, handoff section 4). One function per recipe, in the
    order the handoff paints the layers, so that every component draws a plate, a screw or a knob the same
    way. Nothing here knows about modules or parameters. */
namespace shufflefx::gui::paint
{

// --- surfaces ------------------------------------------------------------------------------------------

enum class PlateKind { unit, strip, open, master };

/** A front plate: drop shadows, the vertical gradient, the gloss, the brushed lines and the bevel. */
void plate (juce::Graphics& g, juce::Rectangle<float> area, PlateKind kind = PlateKind::unit);

/** The vertical groove between the name field, the knob zone and the key block: 2 x h. */
void groove (juce::Graphics& g, float x, float centreY, float height);

/** A rack rail, 10 wide, with a hole every 16 px. */
void rail (juce::Graphics& g, juce::Rectangle<float> area);

/** A 9 px (or `diameter`) screw, slot at `angleRadians`. */
void screw (juce::Graphics& g, juce::Point<float> centre, float angleRadians, float diameter = 9.0f);

/** A display or LCD background (radial ground, inner shadow, the 1 px lip below). Grid and content go on
    top; then `glass`, which is always the last layer. */
void displayGround (juce::Graphics& g, juce::Rectangle<float> area, bool lcd, float radius = 4.0f);
void displayGlass (juce::Graphics& g, juce::Rectangle<float> area, bool lcd, float radius = 4.0f);

/** A dark band that fades downwards from the top edge of `area` - the prototype's `inset 0 2px 8px #000`. */
void innerShadow (juce::Graphics& g, juce::Rectangle<float> area, float radius, float alpha, float depth);

// --- controls ------------------------------------------------------------------------------------------

/** A 44 px knob (handoff 4, "Drehregler"). Positions are 0..1 along the 270 degree sweep. */
struct KnobLook
{
    float value = 0.0f;
    float rangeFrom = 0.0f, rangeTo = 0.0f;
    bool showRange = false;
    float origin = 0.0f;
    bool muted = false;
    bool manual = false;   ///< hand-changed: the cyan dot (the value text is the caller's)
};

void knob (juce::Graphics& g, juce::Rectangle<float> box44, const KnobLook& look);

/** The Global Mix knob, drawn in the prototype's 128 unit space and scaled to `box`. */
void bigKnob (juce::Graphics& g, juce::Rectangle<float> box, float value);

/** The angle of a knob position, clockwise from twelve o'clock. Shared by the drawing and the tests. */
float knobAngle (float position) noexcept;

/** An LED (8 px, strip 7 px). */
void led (juce::Graphics& g, juce::Point<float> centre, float diameter, juce::Colour colour, bool on);

/** A square or text key. Returns the colour its icon or text is drawn in. */
struct KeyLook
{
    enum class Kind { raised, pressed, locked, autoLock } kind = Kind::raised;
    bool hover = false;
    bool disabled = false;
    juce::Colour icon = theme::colour::textIcon;   ///< for raised and pressed keys
};

juce::Colour key (juce::Graphics& g, juce::Rectangle<float> area, const KeyLook& look,
                  float radius = theme::size::cornerSmall);

/** The SHUFFLE key with its metal frame. */
void shuffleKey (juce::Graphics& g, juce::Rectangle<float> area, bool hover, bool down);

/** One segment of a wet, meter or budget row. */
void segment (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, bool lit,
              bool glow = true);

/** A slider of the open module (handoff 4): band, track, fill, fader cap and the cyan mark. */
struct SliderLook
{
    float value = 0.0f, origin = 0.0f;
    float bandFrom = 0.0f, bandTo = 1.0f;
    bool muted = false;
    bool manual = false;
};

void slider (juce::Graphics& g, juce::Rectangle<float> area18, const SliderLook& look);

/** A dashed rectangle outline (auto lock, the free slot). */
void dashedRect (juce::Graphics& g, juce::Rectangle<float> area, float radius, juce::Colour colour,
                 float dash = 4.0f, float gap = 3.0f);

/** A status tag: STUMM, GESPERRT, AUTO-LOCK, IN KETTE, EDIT. Returns its width. */
enum class TagKind { muted, locked, autoLock, plain, edit };
float tagWidth (const juce::String& text);
void tag (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& text, TagKind kind);

// --- icons (drawn, never glyphs: CLAUDE.md, GUI) ---------------------------------------------------------

enum class Icon
{
    chevronDown, chevronUp, undo, redo, lockClosed, lockOpen, power, dice, diceTwo, cross, plus, reset,
    copy, star
};

/** Strokes (or fills) `icon` into a square of `size` centred in `area`. The paths are on the prototype's
    24 unit grid; `stroke` is in that grid's units, so it scales with the icon. */
void icon (juce::Graphics& g, Icon which, juce::Rectangle<float> area, float size, juce::Colour colour,
           float stroke = 2.2f, bool filled = false);

/** The six dots of a grip. */
void grip (juce::Graphics& g, juce::Point<float> centre);

/** Shape icon for the shape keys: one shape, two cycles, in `area`. */
void shapeTrace (juce::Graphics& g, int shape, juce::Rectangle<float> area, juce::Colour colour,
                 float thickness, int cycles);

} // namespace shufflefx::gui::paint
