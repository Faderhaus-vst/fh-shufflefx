#pragma once

#include "gui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

/** What is drawn rather than photographed: arcs, icons, traces, the paper panels (DESIGN.md 12, D-145). The
    pictures come from `MachineArt`. Nothing here knows about modules or parameters. */
namespace shufflefx::gui::paint
{

/** The angle of a knob position, clockwise from twelve o'clock. Shared by the drawing and the tests. */
float knobAngle (float position) noexcept;

/** The arc of a knob from `from` to `to` (positions, 0 to 1) around `centre`. */
void knobArc (juce::Graphics& g, juce::Point<float> centre, float radius, float from, float to,
              juce::Colour colour, float thickness);

/** The line on a knob cap: `length` long, its outer end `outer` from the centre. */
void knobPointer (juce::Graphics& g, juce::Point<float> centre, float position, float outer, float length,
                  float width, juce::Colour colour);

/** A segment of a wet or level row, with a little light around it when it is on. */
void segment (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour, bool lit);

/** Text with letter spacing, made narrower when it does not fit. */
void text (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area, const juce::Font& font,
           juce::Colour colour, float tracking = 0.0f, juce::Justification justification = juce::Justification::centred);

/** The same with a glow behind it, for what shines through the glass. */
void glowText (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area, const juce::Font& font,
               float tracking, juce::Justification justification);

/** A paper panel in its gold frame: open module, add menu, seeds. */
void paper (juce::Graphics& g, juce::Rectangle<float> area);

/** A dark key on paper. Returns the colour of its caption. */
juce::Colour paperKey (juce::Graphics& g, juce::Rectangle<float> area, bool hover, bool lit = false);

/** The thumb of a slider on paper, 18 x 26. */
void sliderThumb (juce::Graphics& g, juce::Rectangle<float> area);

// --- icons (drawn, never glyphs: CLAUDE.md, GUI) ---------------------------------------------------------

enum class Icon { undo, redo, power, spin, cross, plus, copy, star };

/** Strokes (or fills) `icon` into a square of `size` centred in `area`. The paths are on a 24 unit grid;
    `stroke` is in that grid's units, so it scales with the icon. */
void icon (juce::Graphics& g, Icon which, juce::Rectangle<float> area, float size, juce::Colour colour,
           float stroke = 3.0f, bool filled = false);

/** A rhythm shape, `cycles` of it, in `area`. */
void shapeTrace (juce::Graphics& g, int shape, juce::Rectangle<float> area, juce::Colour colour,
                 float thickness, int cycles);

} // namespace shufflefx::gui::paint
