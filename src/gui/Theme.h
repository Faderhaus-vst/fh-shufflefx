#pragma once

#include <juce_graphics/juce_graphics.h>

/** Colour, type and size tokens of the "Effekt-Rack" design (DESIGN.md 12, D-133).

    All GUI code reads from here; no colour or size literals in component code (CLAUDE.md, GUI). The values
    are the prototype's (`ShuffleFX_Prototyp_Main.dc.html`, kept with the handoff) - where the handoff text
    and the prototype disagree, the prototype wins, and so it does here.

    The corner radii and the 20 px icon grid still come from the shared design system of all own plugins
    (D-130). Colours and faces are ShuffleFX's own. */
namespace shufflefx::theme
{

namespace colour
{
    // --- surfaces ---------------------------------------------------------------------------------------
    inline const juce::Colour bg          { 0xff0c0d0f };   ///< window
    inline const juce::Colour rackTop     { 0xff050506 };   ///< rack interior, vertical gradient
    inline const juce::Colour rackMid     { 0xff0b0c0e };
    inline const juce::Colour rackBottom  { 0xff070809 };
    inline const juce::Colour rackEdge    { 0xff1c1e22 };

    inline const juce::Colour plateTop    { 0xff393c42 };   ///< front plate at 0 %
    inline const juce::Colour plateMid1   { 0xff2c2f34 };   ///< 7 %
    inline const juce::Colour plateMid2   { 0xff26282d };   ///< 55 %
    inline const juce::Colour plateBottom { 0xff1e2024 };   ///< 100 %
    inline const juce::Colour stripTop    { 0xff33363b };   ///< the 30 px strip

    inline const juce::Colour headerTop    { 0xff26282d };
    inline const juce::Colour headerBottom { 0xff17181b };
    inline const juce::Colour footer       { 0xff111214 };
    inline const juce::Colour footerLine   { 0xff1e2024 };

    inline const juce::Colour line      { 0xff3a3d44 };     ///< frames, inactive elements
    inline const juce::Colour lineDim   { 0xff2a2c31 };
    inline const juce::Colour lineMid   { 0xff4a4e57 };     ///< bar starts, ticks, LED outer ring
    inline const juce::Colour edgeDark  { 0xff0b0c0e };     ///< button rim, grooves
    inline const juce::Colour black     { 0xff000000 };
    inline const juce::Colour grooveDark  { 0xff131417 };
    inline const juce::Colour grooveLight { 0xff383b42 };
    inline const juce::Colour grooveLip   { 0xff34373e };

    inline const juce::Colour menu      { 0xff1c1e22 };     ///< popovers
    inline const juce::Colour menuRow   { 0xff202226 };
    inline const juce::Colour menuItem  { 0xff24262b };
    inline const juce::Colour menuItemOff { 0xff16171a };
    inline const juce::Colour menuLip   { 0xff2f3238 };
    inline const juce::Colour veil      { 0x8c040506 };     ///< 55 % behind the add menu
    inline const juce::Colour danger    { 0xffff5a36 };

    inline const juce::Colour displayIn   { 0xff0e1113 };   ///< signal and shape display, radial
    inline const juce::Colour displayOut  { 0xff050607 };
    inline const juce::Colour displayGrid { 0xff161a1c };
    inline const juce::Colour lcdIn       { 0xff2a1c06 };   ///< seed and mix LCD, radial from below
    inline const juce::Colour lcdOut      { 0xff120d05 };
    inline const juce::Colour lcdField    { 0xff140f06 };
    inline const juce::Colour lcdFrame    { 0xff6b5320 };
    inline const juce::Colour lcdLabel    { 0xffa3803f };
    inline const juce::Colour favRow      { 0xff2a2418 };

    inline const juce::Colour segOff      { 0xff0e0f11 };   ///< unlit segment
    inline const juce::Colour budgetOff   { 0xff24262b };

    // --- text -------------------------------------------------------------------------------------------
    inline const juce::Colour text      { 0xfff1f2f4 };     ///< names
    inline const juce::Colour textValue { 0xffe6e7ea };     ///< values
    inline const juce::Colour textIcon  { 0xffd5d8dd };     ///< icons on raised keys
    inline const juce::Colour label     { 0xffa3a8b1 };     ///< knob labels
    inline const juce::Colour textDim   { 0xff8a8f98 };     ///< side text, muted names
    inline const juce::Colour textOnAmber { 0xff1a1206 };
    inline const juce::Colour muted     { 0xff5d636d };     ///< arcs and fills of a muted module
    inline const juce::Colour scopeIn   { 0xff6b7079 };
    inline const juce::Colour grip      { 0xff6b7079 };
    inline const juce::Colour light     { 0xffc9ccd2 };

    // --- signal colours ---------------------------------------------------------------------------------
    inline const juce::Colour amber      { 0xffffb224 };    ///< values, random range, SHUFFLE, LCD text
    inline const juce::Colour amberDark  { 0xfff59e0b };
    inline const juce::Colour amberLight { 0xffffc24d };
    inline const juce::Colour amberTop   { 0xffffc65a };
    inline const juce::Colour amberHoverTop    { 0xffffd27a };
    inline const juce::Colour amberHoverBottom { 0xffffae2b };
    inline const juce::Colour amberRim   { 0xff8f5604 };
    inline const juce::Colour shuffleFrame { 0xff3e4148 };
    inline const juce::Colour cyan       { 0xff4cd4e0 };    ///< **only** locks and hand changes
    inline const juce::Colour cyanTop    { 0xff86edf4 };
    inline const juce::Colour cyanBottom { 0xff2fb6c3 };
    inline const juce::Colour cyanRim    { 0xff0b3b40 };
    inline const juce::Colour cyanText   { 0xff071214 };
    inline const juce::Colour cyanIcon   { 0xff06171a };
    inline const juce::Colour clip       { 0xffff5a36 };    ///< top three meter segments

    // --- keys -------------------------------------------------------------------------------------------
    inline const juce::Colour keyTop      { 0xff3b3e44 };
    inline const juce::Colour keyBottom   { 0xff24262b };
    inline const juce::Colour keyHoverTop { 0xff464a51 };
    inline const juce::Colour keyHoverBottom { 0xff2b2e33 };
    inline const juce::Colour keyDownTop  { 0xff121316 };
    inline const juce::Colour keyDownBottom { 0xff1d1f23 };
    inline const juce::Colour keyDownRim  { 0xff050506 };
    inline const juce::Colour autoTop     { 0xff22343a };
    inline const juce::Colour autoBottom  { 0xff152126 };
    inline const juce::Colour shapeKeyTop { 0xff34373d };
    inline const juce::Colour shapeKeyBottom { 0xff202227 };
    inline const juce::Colour styleOnTop  { 0xff363940 };
    inline const juce::Colour styleOnBottom { 0xff2a2d33 };
    inline const juce::Colour removedText { 0xff1a1c20 };

    // --- metal ------------------------------------------------------------------------------------------
    inline const juce::Colour railLight  { 0xff3e4147 };
    inline const juce::Colour railMid    { 0xff25272c };
    inline const juce::Colour railDark   { 0xff16171a };
    inline const juce::Colour railEdge   { 0xff0a0b0c };
    inline const juce::Colour railHole   { 0xff030304 };
    inline const juce::Colour screwLight { 0xff9a9ea6 };
    inline const juce::Colour screwMid   { 0xff55585f };
    inline const juce::Colour screwDark  { 0xff26282d };
    inline const juce::Colour screwSlot  { 0xff0e0f11 };
    inline const juce::Colour knobTrack  { 0xff08090a };
    inline const juce::Colour skirtTop   { 0xff666a72 };
    inline const juce::Colour skirtMid   { 0xff34373d };
    inline const juce::Colour skirtBottom { 0xff141518 };
    inline const juce::Colour capLight   { 0xff5a5e66 };
    inline const juce::Colour capMid     { 0xff2d3035 };
    inline const juce::Colour capDark    { 0xff1b1d21 };
    inline const juce::Colour faderTop   { 0xfff4f5f7 };
    inline const juce::Colour faderMid   { 0xffc4c8ce };
    inline const juce::Colour faderGroove { 0xff4f545c };
    inline const juce::Colour faderBottom { 0xff9da2aa };
    inline const juce::Colour ledRing    { 0xff0a0b0c };
    inline const juce::Colour ledOuter   { 0xff4a4d54 };
    inline const juce::Colour ledOffLight { 0xff6b7079 };
    inline const juce::Colour ledOffMid  { 0xff2f3237 };
    inline const juce::Colour ledOffDark { 0xff17181b };
    inline const juce::Colour ventLight  { 0xff17181b };
    inline const juce::Colour ventDark   { 0xff0f1012 };
    inline const juce::Colour ventEdge   { 0xff26282d };
    inline const juce::Colour stepOffTop { 0xff26282d };
    inline const juce::Colour stepOffBottom { 0xff141518 };
    inline const juce::Colour bigStepOffTop { 0xff2a2d32 };
    inline const juce::Colour stepWell   { 0xff07080a };
} // namespace colour

namespace size
{
    // Window (DESIGN.md 12, D-22): unchanged by the redesign.
    inline constexpr int windowWidth  = 960;
    inline constexpr int windowHeight = 626;

    // Type scale in CSS pixels (the em size, which is what the prototype's font-size means).
    inline constexpr float fontLogo      = 23.0f;
    inline constexpr float fontName      = 18.0f;
    inline constexpr float fontNameOpen  = 22.0f;
    inline constexpr float fontNameStrip = 14.0f;
    inline constexpr float fontLabel     = 10.0f;
    inline constexpr float fontValue     = 10.0f;
    inline constexpr float fontTag       = 8.0f;
    inline constexpr float fontFooter    = 9.5f;
    inline constexpr float fontSeed      = 14.0f;
    inline constexpr float fontButton    = 11.5f;

    // Corner radii. The shared design system's scale (D-130) starts at 4; the rack plates use the 3 px
    // the prototype draws, which is a plate edge rather than a control corner.
    inline constexpr float cornerPlate  = 3.0f;
    inline constexpr float cornerSmall  = 4.0f;
    inline constexpr float cornerMedium = 6.0f;

    inline constexpr float iconGrid   = 20.0f;   ///< drawn symbols sit on a 20 x 20 grid ...
    inline constexpr float iconStroke = 1.5f;    ///< ... with a 1.5 px outline (scaled with the icon)
} // namespace size

/** The colour of each module, which is its LED, its variant line, its wet segments and its shape trace.
    Indexed by `ModuleId`. */
juce::Colour moduleColour (int moduleIndex) noexcept;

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

/** The three embedded families (D-23, D-133). Sizes are CSS pixels: the em size, not JUCE's ascent plus
    descent, so that 18 here is the 18 of the prototype. */
enum class Weight { semiBold, bold, extraBold };

juce::Font condensedFont (float cssPixels, Weight weight = Weight::bold);   ///< Barlow Condensed
juce::Font monoFont (float cssPixels, bool bold = false);                   ///< JetBrains Mono
juce::Font sansFont (float cssPixels);                                      ///< Archivo, menu descriptions

/** Draws `label` with extra pixels between the letters (`letter-spacing`). JUCE has no tracking of its own. */
void drawTracked (juce::Graphics& g, const juce::String& label, juce::Rectangle<float> area,
                  float tracking, juce::Justification justification);

/** The width `drawTracked` uses for `label` in `font`. */
float trackedWidth (const juce::Font& font, const juce::String& label, float tracking);

/** The 20 x 20 icon cell centred in `area` (or smaller, if `area` is). */
inline juce::Rectangle<float> iconCell (juce::Rectangle<float> area)
{
    const auto side = juce::jmin (size::iconGrid, area.getWidth(), area.getHeight());
    return area.withSizeKeepingCentre (side, side);
}

} // namespace shufflefx::theme
