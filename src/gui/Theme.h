#pragma once

#include <juce_graphics/juce_graphics.h>

/** Colour, type and size tokens of the slot machine (DESIGN.md 12, D-145).

    All GUI code reads from here; no colour or size literals in component code (CLAUDE.md, GUI). The values
    are those of the approved draft. The machine itself is a picture (`assets/machine`); these are the colours
    of what is drawn on it. */
namespace shufflefx::theme
{

namespace colour
{
    inline const juce::Colour black      { 0xff000000 };
    inline const juce::Colour bg         { 0xff07080a };   ///< behind the machine

    // --- text on the machine ------------------------------------------------------------------------------
    inline const juce::Colour text       { 0xfff3efe6 };   ///< values, key captions
    inline const juce::Colour textMaster { 0xffe9e6df };   ///< names on the console
    inline const juce::Colour label      { 0xffd6d2ca };   ///< knob names
    inline const juce::Colour textDim    { 0xffb9b6b0 };
    inline const juce::Colour textHost   { 0xfff0dfd6 };   ///< on the red paint
    inline const juce::Colour textOff    { 0xff9a968f };   ///< the icon of a dark lamp
    inline const juce::Colour lcdLabel   { 0xffd9a85a };

    // --- light --------------------------------------------------------------------------------------------
    inline const juce::Colour amber      { 0xffffb224 };   ///< values, arcs, digits
    inline const juce::Colour amberValue { 0xffffc766 };
    inline const juce::Colour amberGlow  { 0xffff9614 };
    inline const juce::Colour amberDim   { 0xff7a5218 };   ///< the range the machine rolls from
    inline const juce::Colour glowRing   { 0xffffc044 };   ///< the two slow reels at the end of a long spin
    inline const juce::Colour glowInner  { 0xffffaa28 };
    inline const juce::Colour cyan       { 0xff4cd4e0 };   ///< **only** hold and hand changes
    inline const juce::Colour cyanText   { 0xff7fe9f2 };
    inline const juce::Colour clip       { 0xffff5a36 };
    inline const juce::Colour danger     { 0xffb3210f };

    // --- unlit --------------------------------------------------------------------------------------------
    inline const juce::Colour segOff     { 0xff2a2520 };
    inline const juce::Colour knobTrack  { 0xff08080a };
    inline const juce::Colour grid       { 0xff3a2a12 };
    inline const juce::Colour scopeIn    { 0xff85817b };
    inline const juce::Colour display    { 0xff0b0806 };

    // --- captions on lit keys -----------------------------------------------------------------------------
    inline const juce::Colour onAmber    { 0xff2a1002 };
    inline const juce::Colour onAmberLip { 0xffffdca0 };
    inline const juce::Colour onCyan     { 0xff04252a };
    inline const juce::Colour onLamp     { 0xff5a1a00 };
    inline const juce::Colour modeOff    { 0xfff6dcb8 };
    inline const juce::Colour pointer    { 0xff17181b };
    inline const juce::Colour pointerRed { 0xfffff3dc };
    inline const juce::Colour shuffleTop { 0xffffebaa };
    inline const juce::Colour shuffleLow { 0xffbe2800 };
    inline const juce::Colour shuffleOff { 0xb01a0c04 };   // over the lit key: INSTANT is off
    inline const juce::Colour lampOn     { 0xfffff6d8 };
    inline const juce::Colour lampOff    { 0xff1c0d05 };

    // --- the reels ----------------------------------------------------------------------------------------
    inline const juce::Colour ink        { 0xff2a1410 };   ///< printed on the reels and on paper
    inline const juce::Colour reelShade  { 0xff0c0402 };
    inline const juce::Colour reelLight  { 0xfffff0d2 };
    inline const juce::Colour glueText   { 0xffffffff };
    inline const juce::Colour glueSub    { 0xfff3eee4 };
    inline const juce::Colour tagDark    { 0xff24262b };

    // --- the paper panels (open module, add menu, seeds) --------------------------------------------------
    inline const juce::Colour paperTop    { 0xffefe3c8 };
    inline const juce::Colour paperBottom { 0xffd9c8a2 };
    inline const juce::Colour paperLip    { 0xfff7edd6 };
    inline const juce::Colour gold        { 0xffa5701f };
    inline const juce::Colour card        { 0xfffbf4e2 };
    inline const juce::Colour cardHover   { 0xffffffff };
    inline const juce::Colour cardEdge    { 0xffc4a262 };
    inline const juce::Colour cardFoot    { 0xffa5894f };
    inline const juce::Colour inkSoft     { 0xff5a3a22 };
    inline const juce::Colour inkEdited   { 0xff00606b };  ///< a value set by hand, on paper
    inline const juce::Colour slot        { 0xff241a12 };  ///< slider grooves and dark keys on paper
    inline const juce::Colour slotHover   { 0xff3a2b1f };
    inline const juce::Colour slotBand    { 0xff5e4015 };
    inline const juce::Colour slotFill    { 0xffffa51f };
    inline const juce::Colour slotLip     { 0xfffff6de };
    inline const juce::Colour keyCream    { 0xfff3dfb4 };
    inline const juce::Colour thumbDark   { 0xff6d7076 };
    inline const juce::Colour thumbMid    { 0xffb9bcc2 };
    inline const juce::Colour thumbLight  { 0xfffbfbfc };
    inline const juce::Colour thumbEdge   { 0xff8d9096 };
} // namespace colour

namespace size
{
    // The machine is drawn on a fixed sheet and scaled as a whole (D-145).
    inline constexpr int windowWidth  = 1414;
    inline constexpr int windowHeight = 820;

    // Type scale in CSS pixels (the em size), as in the approved draft.
    inline constexpr float fontTiny     = 11.0f;
    inline constexpr float fontLabel    = 12.0f;
    inline constexpr float fontSmall    = 13.0f;
    inline constexpr float fontKey      = 14.0f;
    inline constexpr float fontBody     = 15.0f;
    inline constexpr float fontHold     = 16.0f;
    inline constexpr float fontMode     = 17.0f;
    inline constexpr float fontCard     = 18.0f;
    inline constexpr float fontReel     = 20.0f;
    inline constexpr float fontSeed     = 21.0f;
    inline constexpr float fontTitle    = 28.0f;
    inline constexpr float fontName     = 34.0f;
    inline constexpr float fontInstant  = 40.0f;
    inline constexpr float fontQuestion = 44.0f;

    inline constexpr float cornerSmall  = 4.0f;
    inline constexpr float cornerKey    = 7.0f;
    inline constexpr float cornerCard   = 10.0f;
    inline constexpr float cornerReel   = 12.0f;
    inline constexpr float cornerPaper  = 16.0f;
} // namespace size

/** A display string that is not pure ASCII.

    **`juce::String ("LÖSEN")` is wrong and looks right until it is drawn.** JUCE's `String (const char*)`
    reads its argument as ASCII, one character per byte, so the two bytes of an umlaut become two
    characters. Every label with an umlaut, a middle dot or anything else above 127 goes through here;
    `[encoding]` walks the sources and fails on a literal that does not. */
inline juce::String utf8 (const char* literal)
{
    return juce::String (juce::CharPointer_UTF8 (literal));
}

/** Capitals, umlauts included - `toUpperCase` leaves those to the runtime locale. */
inline juce::String upper (const juce::String& text)
{
    return text.toUpperCase().replace (utf8 ("ä"), utf8 ("Ä"))
                             .replace (utf8 ("ö"), utf8 ("Ö"))
                             .replace (utf8 ("ü"), utf8 ("Ü"));
}

/** The embedded families (D-23, D-133, D-145). Sizes are CSS pixels: the em size, not JUCE's ascent plus
    descent, so that 18 here is the 18 of the prototype. */
enum class Weight { semiBold, bold, extraBold };

juce::Font condensedFont (float cssPixels, Weight weight = Weight::bold);   ///< Barlow Condensed
juce::Font monoFont (float cssPixels, bool bold = false);                   ///< JetBrains Mono
juce::Font digitFont (float cssPixels);                                     ///< DSEG14, the counters

/** Draws `label` with extra pixels between the letters (`letter-spacing`). JUCE has no tracking of its own. */
void drawTracked (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area,
                  float tracking, juce::Justification justification);

/** The width `drawTracked` uses for `label` in `font`. */
float trackedWidth (const juce::Font& font, const juce::String& label, float tracking);

} // namespace shufflefx::theme
