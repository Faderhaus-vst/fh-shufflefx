#pragma once

#include "core/Seed.h"

#include <cstdint>

/** The 24 colouring effects (D-141, D-142, DSP_NOTES 18).

    Since D-142 they are not a layer of their own any more: they are played by the four colour modules
    (Grain, Tone, Lo-Fi, Motion - see `Recipe.h`), which sit in the chain like every other module and can be
    moved, removed, locked and edited. This file keeps what belongs to the effects themselves: their names,
    their family, the draw weight per mode, the names of their three macros, and the mode's colour profile -
    how strong and how moving a colour module comes out of the generator. Integer-quantised like the rest
    of the recipe (D-09). */
namespace shufflefx
{

enum class ColourFx : std::uint8_t
{
    freeze, smear, scatter, cloud, chop, vowel, vocoder, resonator, ring, shift, crush, radio, phone,
    warble, fold, multiband, exciter, sub, octaver, ensemble, jet, shimmer, gated, pump
};

inline constexpr int numColourFx = 24;

/** Effects that compete for the same place: only one per family in a layer (like DESIGN 7.3 classes). */
enum class ColourFamily : std::uint8_t
{
    spectral, grain, formant, tonal, lofi, tape, drive, harmonic, octave, motion, space, dynamics
};

inline constexpr int numColourFamilies = 12;

struct ColourFxInfo
{
    const char* id;            ///< stable identifier, also fed to subSeed / the runtime hash
    const char* name;          ///< shown on screen (English; the German label lives in i18n)
    ColourFamily family;
    std::uint8_t chainRank;    ///< where it sits in the layer when the mode keeps a musical order
    /** Draw weights per mode: Subtle, Rhythmic, Dirty, Chaos. 0 = never. */
    std::uint32_t weights[4];
    /** Names of the three macro parameters, for the panel and the dump. */
    const char* paramA;
    const char* paramB;
    const char* paramC;
};

inline constexpr ColourFxInfo colourFxInfo[numColourFx] =
{
    // id           name         family                   rank   S   R   D   C     A            B            C
    { "freeze",    "Freeze",    ColourFamily::spectral,   8, {  2,  4,  4, 14 }, "Freeze",    "Drift",     "Length" },
    { "smear",     "Smear",     ColourFamily::spectral,   8, {  6,  3,  4, 12 }, "Smear",     "Blur",      "Tilt"   },
    { "scatter",   "Scatter",   ColourFamily::grain,      0, {  2, 12,  6, 14 }, "Density",   "Pitch",     "Grain"  },
    { "cloud",     "Cloud",     ColourFamily::grain,      0, {  6,  4,  3, 12 }, "Density",   "Pitch",     "Grain"  },
    { "chop",      "Chop",      ColourFamily::grain,      0, {  0, 16,  8, 12 }, "Chance",    "Mood",      "Slice"  },
    { "vowel",     "Vowel",     ColourFamily::formant,    2, { 10,  8,  6, 10 }, "Focus",     "Formant",   "Vowel"  },
    { "vocoder",   "Vocoder",   ColourFamily::formant,    2, {  3,  6,  6, 12 }, "Voice",     "Chord",     "Release"},
    { "resonator", "Resonator", ColourFamily::tonal,      3, { 10,  8,  6, 10 }, "Ring",      "Bright",    "Chord"  },
    { "ring",      "Ring",      ColourFamily::tonal,      3, {  1,  6, 10, 10 }, "Depth",     "Shape",     "Octave" },
    { "shift",     "Shift",     ColourFamily::tonal,      3, {  3,  6,  6, 12 }, "Shift",     "Feedback",  "Spread" },
    { "crush",     "Crush",     ColourFamily::lofi,       6, {  0,  6, 14, 10 }, "Rate",      "Bits",      "Tone"   },
    { "radio",     "Radio",     ColourFamily::lofi,       6, {  6,  4, 12,  8 }, "Drive",     "Wobble",    "Band"   },
    { "phone",     "Phone",     ColourFamily::lofi,       6, {  2,  4, 10,  8 }, "Drive",     "Narrow",    "Grit"   },
    { "warble",    "Warble",    ColourFamily::tape,       7, { 12,  5,  8,  8 }, "Wow",       "Flutter",   "Speed"  },
    { "fold",      "Fold",      ColourFamily::drive,      5, {  0,  4, 14, 10 }, "Drive",     "Bias",      "Tone"   },
    { "multiband", "Multiband", ColourFamily::drive,      5, {  2,  4, 14,  8 }, "Drive",     "Tilt",      "Split"  },
    { "exciter",   "Exciter",   ColourFamily::harmonic,   4, { 14,  6,  8,  4 }, "Amount",    "Freq",      "Odd"    },
    { "sub",       "Sub",       ColourFamily::octave,     1, { 10,  8, 10,  6 }, "Level",     "Cutoff",    "Track"  },
    { "octaver",   "Octaver",   ColourFamily::octave,     1, {  4,  6,  8, 12 }, "Up",        "Down",      "Grain"  },
    { "ensemble",  "Ensemble",  ColourFamily::motion,     9, { 14,  6,  4,  6 }, "Depth",     "Width",     "Speed"  },
    { "jet",       "Jet",       ColourFamily::motion,     9, {  4, 10,  8, 12 }, "Feedback",  "Kind",      "Sweep"  },
    { "shimmer",   "Shimmer",   ColourFamily::space,     10, { 12,  4,  3, 10 }, "Decay",     "Shimmer",   "Size"   },
    { "gated",     "Gated",     ColourFamily::space,     10, {  2, 12,  6,  8 }, "Density",   "Gate",      "Size"   },
    { "pump",      "Pump",      ColourFamily::dynamics,  11, {  4, 16,  6,  8 }, "Depth",     "Curve",     "Rate"   }
};

inline constexpr const ColourFxInfo& info (ColourFx fx) noexcept
{
    return colourFxInfo[static_cast<int> (fx)];
}

enum class ColourScale : std::uint8_t { major, minor };

/** What the mode means for colour (DESIGN.md 5.3). One row per mode, written out so it can be tuned. */
struct ColourModeProfile
{
    double intensityMin, intensityMax;   ///< range parameter A is drawn from
    double mixMin, mixMax;
    std::uint32_t lfoPercent;  ///< chance an effect is modulated
    double lfoDepthMin, lfoDepthMax;
};

const ColourModeProfile& colourProfileFor (Mode mode) noexcept;

namespace colour
{

/** Quantised index to 0..1. */
constexpr double unit (std::uint16_t quantised) noexcept
{
    return static_cast<double> (quantised) / 1023.0;
}

/** The fundamental of a key note in a given octave, as MIDI-style equal temperament (A4 = 440). */
double noteHz (int pitchClass, int octave) noexcept;

/** Semitone offsets of a chord on the root, in the layer's scale. `kind` 0..3: fifth, triad, seventh,
    octave stack. Returns the number of notes written (at most 4). */
int chordIntervals (ColourScale scale, int kind, int* out) noexcept;

/** The name of macro A, B or C (`which` 0..2) for an effect, as the panel labels it. */
const char* macroName (ColourFx fx, int which) noexcept;

} // namespace colour
} // namespace shufflefx
