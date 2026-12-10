#pragma once

#include "core/Colour.h"
#include "core/Distributions.h"
#include "core/Seed.h"

#include <juce_core/juce_core.h>

#include <cstdint>

/** The Recipe is what a seed means: which modules are active, in what order, with which values.

    Two rules shape the representation (docs/DECISIONS.md D-09):

    - Every parameter is stored as a **quantised integer index**, never as a value. Nothing here is a
      float, so the same seed produces the same bytes under MSVC and clang. The conversion to Hz, dB and
      milliseconds happens once, later, in the applier.
    - Parameters are described by a static table rather than by bespoke fields per module. That keeps the
      dump, the golden comparison and the modified-seed delta generic, and adding a parameter is a table
      row instead of code in four places. */
namespace shufflefx
{

enum class ModuleId : std::uint8_t
{
    time, gate, filter, character, distortion, noise, space, modulation, delay, reverb, pitch,
    grain, tone, lofi, motion,      ///< the colour modules (D-142): 24 colouring effects in four groups
    glue
};

inline constexpr int numModules = 16;
inline constexpr int numEffectModules = 15;      ///< everything except Glue, which is always on

/** Only one module per class may be active, with Raum as the documented exception (DESIGN.md 7.3).
    Noise sits in its own class Textur: it adds a layer rather than shaping the existing sound (D-45). */
enum class ModuleClass : std::uint8_t { zeit, dynamik, ton, dreck, textur, bewegung, raum, hoehe, farbe, none };

/** Raum and Farbe may hold several modules at once (DESIGN.md 7.3, D-142): Delay and Reverb, and the four
    colour modules, which are one group per kind of colour rather than competitors. */
constexpr bool classAllowsSeveral (ModuleClass c) noexcept
{
    return c == ModuleClass::raum || c == ModuleClass::farbe || c == ModuleClass::none;
}

struct ModuleInfo
{
    const char* id;            ///< stable identifier, also the string fed to subSeed()
    const char* displayName;
    ModuleClass moduleClass;
    std::uint32_t cost;        ///< Time overrides this from its slots (D-39)
};

inline constexpr ModuleInfo moduleInfo[numModules] =
{
    { "time",       "Time",       ModuleClass::zeit,     30 },
    { "gate",       "Gate",       ModuleClass::dynamik,  25 },
    { "filter",     "Filter",     ModuleClass::ton,      20 },
    { "character",  "Character",  ModuleClass::dreck,    20 },
    { "distortion", "Distortion", ModuleClass::dreck,    30 },
    { "noise",      "Noise",      ModuleClass::textur,   20 },
    { "space",      "Space",      ModuleClass::bewegung, 15 },
    { "modulation", "Modulation", ModuleClass::bewegung, 20 },
    { "delay",      "Delay",      ModuleClass::raum,     20 },
    { "reverb",     "Reverb",     ModuleClass::raum,     25 },
    { "pitch",      "Pitch",      ModuleClass::hoehe,    30 },
    { "grain",      "Grain",      ModuleClass::farbe,    20 },
    { "tone",       "Tone",       ModuleClass::farbe,    20 },
    { "lofi",       "Lo-Fi",      ModuleClass::farbe,    20 },
    { "motion",     "Motion",     ModuleClass::farbe,    20 },
    { "glue",       "Glue",       ModuleClass::none,      0 }
};

inline constexpr const ModuleInfo& info (ModuleId m) noexcept
{
    return moduleInfo[static_cast<int> (m)];
}

/** The class as it is written on screen. The enum is already in the project's own vocabulary, so this is a
    spelling rather than a translation - and it lives next to the table it names so the GUI does not grow a
    second list of the same eight words. */
inline const char* className (ModuleClass c) noexcept
{
    switch (c)
    {
        case ModuleClass::zeit:     return "Zeit";
        case ModuleClass::dynamik:  return "Dynamik";
        case ModuleClass::ton:      return "Ton";
        case ModuleClass::dreck:    return "Dreck";
        case ModuleClass::textur:   return "Textur";
        case ModuleClass::bewegung: return "Bewegung";
        case ModuleClass::raum:     return "Raum";
        case ModuleClass::hoehe:    return juce::CharPointer_UTF8 ("Höhe");
        case ModuleClass::farbe:    return "Farbe";
        case ModuleClass::none:     return "";
    }

    return "";
}

// ---------------------------------------------------------------------------------------------------------
// Parameters
// ---------------------------------------------------------------------------------------------------------

enum class ParamKind : std::uint8_t
{
    choice,    ///< one of a labelled list, drawn by weight
    ranged     ///< a quantised index over [minimum, maximum]
};

enum class Mapping : std::uint8_t { linear, logarithmic };

inline constexpr std::uint16_t rangedSteps = 1024;    ///< 10 bits, the resolution the delta format assumes

struct ParamSpec
{
    const char* name;
    ParamKind kind;
    std::uint16_t steps;                ///< choice: number of options; ranged: always rangedSteps
    dist::Shape shape;                  ///< ranged only
    Mapping mapping;                    ///< ranged only
    double minimum;                     ///< ranged only, may be overridden per recipe (see paramRange)
    double maximum;
    const std::uint32_t* weights;       ///< choice only, one entry per option
    const char* const* labels;          ///< choice only
    const char* unit;
};

/** Fifteen, and the ceiling is sixteen because `docs/SEED_FORMAT.md` spends **4 bits on the parameter id**
    (D-127). Modulation is the module that decides it: ten parameters plus the five of a shaper is fifteen,
    and a sixth shaper parameter would not fit. That is why Duty and Steps are constants for the seven
    shapers added in version 5 rather than rolled values - see `shaperDuty` below. */
inline constexpr int maxParamsPerModule = 15;

/** A ranged spec. */
constexpr ParamSpec ranged (const char* name, dist::Shape shape, Mapping mapping,
                            double minimum, double maximum, const char* unit = "")
{
    return { name, ParamKind::ranged, rangedSteps, shape, mapping, minimum, maximum, nullptr, nullptr, unit };
}

/** A choice spec. `weights` and `labels` must both have `steps` entries. */
constexpr ParamSpec choice (const char* name, std::uint16_t steps,
                            const std::uint32_t* weights, const char* const* labels)
{
    return { name, ParamKind::choice, steps, dist::Shape::uniform, Mapping::linear, 0.0, 0.0,
             weights, labels, "" };
}

// --- shared option lists -----------------------------------------------------------------------------

/** The rates of every synced shaper. **The last three - one, two and four bars - are reachable by hand only**
    (D-134): their weight is zero, so the generator never draws them, a weighted choice over the longer list
    takes exactly the path it took over the eight, and every seed sounds as it did. The generator's own rate
    arithmetic (relatedness, the TapeStop exclusion) stays on the first `numGeneratorRates`. */
inline constexpr const char* rateLabels[] = { "1/4", "1/8", "1/2", "1/16", "1/4D", "1/8D", "1/4T", "1/8T",
                                              "1 bar", "2 bars", "4 bars" };
inline constexpr std::uint32_t rateWeights[] = { 30, 30, 12, 12, 5, 5, 3, 3, 0, 0, 0 };
inline constexpr int numRates = 11;
inline constexpr int numGeneratorRates = 8;

/** Period of each rate in 1/16 notes, used by the "no rate shorter than 1/8" exclusion and by the
    doubling and halving in DESIGN.md 7.5. Dotted is 1.5x, triplet is 2/3. Stored in 1/48 notes so every
    value stays a whole number: 1/4 = 12, 1/8 = 6, 1/2 = 24, 1/16 = 3, 1/4D = 18, 1/8D = 9, 1/4T = 8,
    1/8T = 4. One, two and four bars are 48, 96 and 192. */
inline constexpr std::uint32_t ratePeriod48[] = { 12, 6, 24, 3, 18, 9, 8, 4, 48, 96, 192 };

/** Cycle length of a rate option in quarter notes. One quarter is 12 units of 1/48 (see ratePeriod48). */
constexpr double rateInQuarters (int rateIndex) noexcept
{
    return static_cast<double> (ratePeriod48[rateIndex]) / 12.0;
}

inline constexpr const char* shapeLabels[] =
    { "RampDown", "RampUp", "Pulse", "Sine", "Staircase", "DoubleHit", "Offbeat", "Swing" };
inline constexpr int numShapes = 8;

// Per-module shape weights (DESIGN.md 6, D-35).
inline constexpr std::uint32_t gateShapeWeights[]   = { 30,  8, 18,  6,  4, 14, 14,  6 };
inline constexpr std::uint32_t filterShapeWeights[] = { 12, 18,  4, 26, 14,  2,  4, 20 };
inline constexpr std::uint32_t spaceShapeWeights[]  = {  4,  4,  6, 30,  4,  4, 20, 28 };

/** The shape weights for the seven shapers added in version 5 (D-127, DSP_NOTES 17).

    One table for all seven, unlike Gate, Filter and Space, which each have their own. Those three modulate
    three very different things - a gain on the dB axis, a cutoff, a stereo position - and each wants its
    own preferences. The seven new ones all modulate *how much of an effect is present*, so they want the
    same thing: mostly smooth motion, with a rhythmic figure often enough to be worth having.

    Sine and Swing lead because a wet path that breathes is what this is for; Pulse and Offbeat are the
    rhythmic pair and sit at half that; DoubleHit and the ramps are the accents; Staircase is rare because
    four fixed steps on a mix is a stutter, and stuttering is the Time module's job. */
inline constexpr std::uint32_t moduleShapeWeights[] = { 10, 8, 14, 26, 3, 9, 12, 18 };

/** Duty and Steps are not rolled for those seven: the delta format has no room (see `maxParamsPerModule`).
    A symmetric pulse and a four-step staircase, and a rolled duty is what the **Gate** is for - it keeps
    all eight of its parameters. */
inline constexpr double shaperDuty = 0.5;
inline constexpr int shaperSteps = 4;

/** Two percent of the cycle, baked in. Without it a Pulse on a mix or a drive has a corner, and a corner
    on a gain is a click - which is the reason Gate carries a rolled Smooth (D-81). The seven new shapers
    have no Smooth parameter, so the corner is taken off for them. */
inline constexpr double shaperSmooth = 0.02;

inline constexpr const char* onOffLabels[] = { "off", "on" };
inline constexpr const char* stepsLabels[] = { "3", "4" };

/** Bit depth and decimation are whole numbers: fractional values sit between the characteristic ones
    without adding anything, and fractional decimation would need interpolation in the audio path (D-54). */
inline constexpr const char* bitsLabels[] = { "6", "7", "8", "9", "10", "11", "12" };
inline constexpr const char* downsampleLabels[] = { "2", "3", "4", "5", "6", "7", "8" };
inline constexpr std::uint32_t sevenEvenWeights[] = { 1, 1, 1, 1, 1, 1, 1 };

/** Panning gains nothing from fast rates except restlessness, so Space keeps 1/2, 1/4 and 1/8 (F-7). */
inline constexpr std::uint32_t spaceRateWeights[] = { 30, 30, 12, 0, 0, 0, 0, 0, 0, 0, 0 };
inline constexpr std::uint32_t evenWeights[] = { 50, 50 };

// --- per-module parameter tables (DESIGN.md 5.2) -------------------------------------------------------
// Time is not here: its slots need their own structure (see TimeRecipe below). Glue has no rolled
// parameter at all since Width became a performance control (D-08).

inline constexpr const char* gatePhaseLabels[] = { "0%", "25%", "50%", "75%" };
inline constexpr std::uint32_t gatePhaseWeights[] = { 60, 15, 15, 10 };

inline constexpr ParamSpec gateParams[] =
{
    choice ("Shape", numShapes, gateShapeWeights, shapeLabels),
    choice ("Rate",  numRates,  rateWeights,      rateLabels),
    ranged ("Depth",  dist::Shape::centred,    Mapping::linear, 0.35, 0.85, "%"),
    choice ("Phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Smooth", dist::Shape::centred,    Mapping::linear, 0.05, 0.40, "%"),
    ranged ("Mix",    dist::Shape::highBiased, Mapping::linear, 0.60, 1.00, "%"),
    ranged ("Curve",  dist::Shape::centred,    Mapping::linear, 0.60, 1.80, ""),
    ranged ("Duty",   dist::Shape::centred,    Mapping::linear, 0.25, 0.60, "%"),
    choice ("Steps", 2, evenWeights, stepsLabels)
};

inline constexpr const char* filterTypeLabels[] = { "LP", "HP", "BP", "Notch" };
inline constexpr std::uint32_t filterTypeWeights[] = { 45, 35, 20, 0 };

/** Notch is set by hand and never rolled: weight 0 leaves every draw as it was (D-135). The generator and
    an older modified seed know the first three. */
inline constexpr int numFilterTypes = 4;
inline constexpr int numGeneratorFilterTypes = 3;

inline constexpr ParamSpec filterParams[] =
{
    choice ("Type", numFilterTypes, filterTypeWeights, filterTypeLabels),
    // The cutoff range depends on the type; paramRange() supplies it (DESIGN.md 5.2 Filter).
    ranged ("Cutoff",    dist::Shape::centred,   Mapping::logarithmic, 800.0, 8000.0, "Hz"),
    ranged ("Resonance", dist::Shape::lowBiased, Mapping::linear,        0.70,   2.50, "Q"),
    ranged ("Sweep",     dist::Shape::centred,   Mapping::linear,        0.00,   0.40, "%"),
    choice ("Shape", numShapes, filterShapeWeights, shapeLabels),
    choice ("Rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, ""),
    ranged ("Duty",  dist::Shape::centred, Mapping::linear, 0.25, 0.60, "%"),
    choice ("Steps", 2, evenWeights, stepsLabels),
    // How much of the pure band-pass reaches the output; the rest is the input reconstructed from the
    // filter's own three outputs (D-73). Only the band-pass reads it - a low-pass and a high-pass can
    // already be mild through their cutoff, a band-pass cannot. Drawn for every type so the table stays
    // generic and the purpose of a parameter index never depends on another parameter.
    ranged ("BP blend", dist::Shape::centred, Mapping::logarithmic, 0.35, 1.00, "%")
};

/** Index of the band-pass blend in filterParams. Named because the applier, the generator's intensity
    formula and the filter module all have to agree on it. */
inline constexpr int filterBlendIndex = 9;

inline constexpr const char* characterTypeLabels[] = { "Tape", "Tube", "SoftClip", "Downsample" };
inline constexpr std::uint32_t characterTypeWeights[] = { 45, 30, 15, 10 };

inline constexpr ParamSpec characterParams[] =
{
    choice ("Type", 4, characterTypeWeights, characterTypeLabels),
    ranged ("Drive", dist::Shape::centred, Mapping::linear,  1.0,  8.0, "dB"),
    ranged ("Tone",  dist::Shape::centred, Mapping::linear, -3.0,  3.0, ""),
    ranged ("Age",   dist::Shape::centred, Mapping::linear,  0.00, 0.40, "%"),
    ranged ("Mix",   dist::Shape::centred, Mapping::linear,  0.30, 0.70, "%"),

    // The shaper (D-127, DSP_NOTES 17). It moves **Mix**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.20, 0.50, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

inline constexpr const char* distortionTypeLabels[] = { "HardClip", "Foldback", "Waveshaper", "Bitcrush", "RingMod" };
inline constexpr std::uint32_t distortionTypeWeights[] = { 25, 25, 20, 20, 10 };
inline constexpr const char* prePostLabels[] = { "pre", "post" };

inline constexpr ParamSpec distortionParams[] =
{
    choice ("Type", 5, distortionTypeWeights, distortionTypeLabels),
    ranged ("Drive", dist::Shape::centred, Mapping::linear,  4.0, 18.0, "dB"),
    choice ("Bits", 7, sevenEvenWeights, bitsLabels),
    choice ("Rate", 7, sevenEvenWeights, downsampleLabels),
    // No relation to host tempo: the generator does not know it and must not depend on it (D-41).
    ranged ("Freq",  dist::Shape::uniform, Mapping::logarithmic, 40.0, 400.0, "Hz"),
    ranged ("Tone",  dist::Shape::centred, Mapping::linear, -6.0,  3.0, ""),
    choice ("Filter", 2, evenWeights, prePostLabels),
    ranged ("Mix",   dist::Shape::centred, Mapping::linear,  0.20, 0.55, "%"),

    // The shaper (D-127, DSP_NOTES 17). It moves **Drive**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.15, 0.35, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

inline constexpr const char* noiseTypeLabels[] = { "Vinyl", "TapeHiss", "Pink", "StaticBurst", "Radio" };
inline constexpr std::uint32_t noiseTypeWeights[] = { 35, 25, 15, 15, 10 };

inline constexpr ParamSpec noiseParams[] =
{
    choice ("Type", 5, noiseTypeWeights, noiseTypeLabels),
    ranged ("Level",   dist::Shape::centred, Mapping::linear,     -40.0, -24.0, "dBFS"),
    ranged ("Follow",  dist::Shape::centred, Mapping::linear,       0.50,  1.00, "%"),
    ranged ("Tone",    dist::Shape::centred, Mapping::linear,      -6.0,   6.0, ""),
    ranged ("Density", dist::Shape::centred, Mapping::logarithmic,  0.20,  3.00, "/s"),
    // No Mix: noise is added, not blended (DESIGN.md 5.2). Damping lowers Level instead (D-11), and the
    // shaper below moves Level for the same reason - there is nothing else on this module to move.

    // The shaper (D-127, DSP_NOTES 17). It moves **Level**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.20, 0.50, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

inline constexpr ParamSpec spaceParams[] =
{
    choice ("Shape", numShapes, spaceShapeWeights, shapeLabels),
    choice ("Rate",  numRates,  spaceRateWeights,  rateLabels),
    ranged ("Width",   dist::Shape::centred, Mapping::linear, 1.00, 1.40, "%"),
    ranged ("Pan amt", dist::Shape::centred, Mapping::linear, 0.10, 0.45, "%"),
    ranged ("Phase",   dist::Shape::uniform, Mapping::linear, 0.00, 1.00, "%"),
    ranged ("Mix",     dist::Shape::centred, Mapping::linear, 0.40, 1.00, "%"),
    ranged ("Curve",   dist::Shape::centred, Mapping::linear, 0.60, 1.80, ""),
    ranged ("Duty",    dist::Shape::centred, Mapping::linear, 0.25, 0.60, "%"),
    choice ("Steps", 2, evenWeights, stepsLabels)
};

inline constexpr const char* modulationTypeLabels[] = { "Chorus", "Phaser", "Flanger" };
inline constexpr std::uint32_t modulationTypeWeights[] = { 50, 30, 20 };
inline constexpr const char* syncLabels[] = { "synced", "free" };
inline constexpr const char* modRateLabels[] = { "1/1", "1/2", "2/1", "4/1", "8/1" };
inline constexpr std::uint32_t modRateWeights[] = { 34, 33, 33, 0, 0 };

/** Four and eight bars are set by hand and never rolled (D-135). */
inline constexpr int numModRates = 5;
inline constexpr int numGeneratorModRates = 3;
inline constexpr double modRateBars[] = { 1.0, 0.5, 2.0, 4.0, 8.0 };

/** Chorus voice count and phaser stage count. DESIGN 5.2 says "2-3 Stimmen" and "4-8 Allpass-Stufen"
    without saying whether they are rolled or fixed. They are rolled, so they belong in the recipe: a
    quantity that varies and is not in the recipe is neither reproducible from a seed nor editable in the
    panel (D-86). Stages are the even counts only - an odd one puts a notch where its pair should be. */
inline constexpr const char* voiceLabels[] = { "2", "3" };
inline constexpr const char* stageLabels[] = { "4", "6", "8" };
inline constexpr std::uint32_t stageWeights[] = { 40, 35, 25 };

inline constexpr ParamSpec modulationParams[] =
{
    choice ("Type", 3, modulationTypeWeights, modulationTypeLabels),
    choice ("Sync", 2, evenWeights, syncLabels),
    choice ("Rate sync", numModRates, modRateWeights, modRateLabels),
    ranged ("Rate free", dist::Shape::centred, Mapping::logarithmic, 0.10, 2.00, "Hz"),
    ranged ("Depth",     dist::Shape::centred, Mapping::linear,      0.15, 0.50, "%"),
    ranged ("Feedback",  dist::Shape::centred, Mapping::linear,      0.00, 0.30, "%"),
    ranged ("Spread",    dist::Shape::centred, Mapping::linear,      0.00, 1.00, "%"),
    ranged ("Mix",       dist::Shape::centred, Mapping::linear,      0.25, 0.55, "%"),
    choice ("Voices", 2, evenWeights, voiceLabels),
    choice ("Stages", 3, stageWeights, stageLabels),

    // The shaper (D-127, DSP_NOTES 17). It moves **Depth**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.15, 0.40, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

inline constexpr const char* delayTimeLabels[] = { "1/8", "1/4", "1/8D", "1/16", "3/16", "1/2", "1/8T", "1/4T", "1/4D" };
inline constexpr std::uint32_t delayTimeWeights[] = { 30, 25, 20, 10, 10, 5, 0, 0, 0 };

/** The two triplets and the dotted quarter are set by hand and never rolled (D-135). None is longer than
    the half note the delay line is sized for. */
inline constexpr int numDelayTimes = 9;
inline constexpr int numGeneratorDelayTimes = 6;

/** Each delay time as a length in quarter notes, in the order of delayTimeLabels. A dotted eighth and
    three sixteenths are the same length; they are separate options because they are different intentions,
    and because the weights differ. */
inline constexpr double delayTimeQuarters[] = { 0.5, 1.0, 0.75, 0.25, 0.75, 2.0, 1.0 / 3.0, 2.0 / 3.0, 1.5 };

/** Swing as a fraction, from the quantised index. The range is 0 to 18 percent (DESIGN.md 4.3). */
constexpr double swingFraction (std::uint16_t quantised) noexcept
{
    return static_cast<double> (quantised) / (rangedSteps - 1) * 0.18;
}

inline constexpr ParamSpec delayParams[] =
{
    choice ("Time", numDelayTimes, delayTimeWeights, delayTimeLabels),
    ranged ("Feedback", dist::Shape::centred, Mapping::linear,        0.15,   0.50, "%"),
    ranged ("Lo cut",   dist::Shape::centred, Mapping::logarithmic,  80.0,  300.0, "Hz"),
    ranged ("Hi cut",   dist::Shape::centred, Mapping::logarithmic, 3000.0, 9000.0, "Hz"),
    choice ("Ping pong", 2, evenWeights, onOffLabels),
    ranged ("Mix",      dist::Shape::centred, Mapping::linear,        0.12,   0.35, "%"),

    // The shaper (D-127, DSP_NOTES 17). It moves **Mix**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.15, 0.40, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

inline constexpr const char* reverbTypeLabels[] = { "Room", "Plate", "Hall" };
inline constexpr std::uint32_t reverbTypeWeights[] = { 40, 35, 25 };

inline constexpr ParamSpec reverbParams[] =
{
    choice ("Type", 3, reverbTypeWeights, reverbTypeLabels),
    ranged ("Size",     dist::Shape::centred, Mapping::linear, 0.30, 0.80, "%"),
    // Decay and Predelay both depend on the type; paramRange() supplies the range.
    ranged ("Decay",    dist::Shape::centred, Mapping::linear, 0.60, 1.80, "s"),
    ranged ("Damping",  dist::Shape::centred, Mapping::linear, 0.30, 0.70, "%"),
    ranged ("Predelay", dist::Shape::centred, Mapping::linear, 0.0, 40.0, "ms"),
    ranged ("Mix",      dist::Shape::centred, Mapping::linear, 0.08, 0.30, "%"),

    // The shaper (D-127, DSP_NOTES 17). It moves **Mix**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.15, 0.40, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};

/** Pitch (docs/DSP_NOTES.md 16, D-121). **Not in `paramTable()` yet** - that switch is keyed by `ModuleId`,
    and `ModuleId::pitch` makes the chain twelve modules long and changes the draw in every recipe. It goes
    in with the collected bump as point 1b (`docs/GOLDEN_REGEN.md` section 10); the table is here so that
    the bump is a case label and a weight row rather than a design session.

    **The weights, and the one place the proposal did not add up.** Read literally - "0 at 30 %, plus or
    minus 5 and plus or minus 7 at 15 % each, plus or minus 3 and plus or minus 4 at 10 % each" - the sum is
    130 %. Read as pairs it is 80 % with 20 % left for the rest, which is the reading that works and keeps
    the intent: nothing most often, fifths and fourths next, thirds after, the rest rare. Rounded to whole
    numbers with both halves of every pair equal, the pairs land on 16 rather than 15. */
inline constexpr const char* semitoneLabels[] =
    { "-7", "-6", "-5", "-4", "-3", "-2", "-1", "0", "+1", "+2", "+3", "+4", "+5", "+6", "+7" };

inline constexpr std::uint32_t semitoneWeights[] =
    {   8,    3,    8,    5,    5,    3,    3,  30,    3,    3,    5,    5,    8,    3,    8 };

inline constexpr int numSemitones = 15;

inline constexpr ParamSpec pitchParams[] =
{
    choice ("Semitones", numSemitones, semitoneWeights, semitoneLabels),
    // Drawn independently of the interval: nothing ties the two together, and a recipe with zero semitones
    // and twelve cents is exactly the detuning case (D-121). The centre of the range cannot be drawn - the
    // quantised index has an even number of steps around it - so a rate of exactly 1.0 never comes from the
    // generator, only from an override.
    ranged ("Detune", dist::Shape::centred, Mapping::linear, -25.0, 25.0, "ct"),
    ranged ("Mix",    dist::Shape::centred, Mapping::linear,   0.20, 0.60, "%"),

    // The shaper (D-127, DSP_NOTES 17). It moves **Mix**; Depth is the excursion, so Depth 0
    // leaves the value exactly where it was and the other four wait for someone to turn it up.
    choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels),
    choice ("Shape rate",  numRates,  rateWeights,        rateLabels),
    ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.15, 0.40, "%"),
    choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels),
    ranged ("Shape curve", dist::Shape::centred, Mapping::linear, 0.60, 1.80, "")
};


// --- the colour modules (D-142, DSP_NOTES 18) ----------------------------------------------------------
//
// Four modules, one per kind of colour, each with a Type that picks one of its effects - the same shape as
// Distortion or Reverb. The 24 effects of the former colour layer (D-141) are spread over them. Every module
// has the same table: three macros whose meaning depends on the type (see `colourMacroName`), a mix, a curve
// on A or B, and the key the tonal effects are tuned to. The spec weights of Type are even; the generator
// draws it with the mode's weights from `colourFxInfo` instead, which is where the mode's colour lives.

inline constexpr ColourFx grainTypes[]  = { ColourFx::freeze, ColourFx::smear, ColourFx::scatter, ColourFx::cloud, ColourFx::chop };
inline constexpr ColourFx toneTypes[]   = { ColourFx::vowel, ColourFx::vocoder, ColourFx::resonator, ColourFx::ring,
                                            ColourFx::shift, ColourFx::sub, ColourFx::octaver };
inline constexpr ColourFx lofiTypes[]   = { ColourFx::crush, ColourFx::radio, ColourFx::phone, ColourFx::warble,
                                            ColourFx::fold, ColourFx::multiband, ColourFx::exciter };
inline constexpr ColourFx motionTypes[] = { ColourFx::ensemble, ColourFx::jet, ColourFx::shimmer, ColourFx::gated, ColourFx::pump };

inline constexpr const char* grainTypeLabels[]  = { "Freeze", "Smear", "Scatter", "Cloud", "Chop" };
inline constexpr const char* toneTypeLabels[]   = { "Vowel", "Vocoder", "Resonator", "Ring", "Shift", "Sub", "Octaver" };
inline constexpr const char* lofiTypeLabels[]   = { "Crush", "Radio", "Phone", "Warble", "Fold", "Multiband", "Exciter" };
inline constexpr const char* motionTypeLabels[] = { "Ensemble", "Jet", "Shimmer", "Gated", "Pump" };
inline constexpr std::uint32_t colourTypeEvenWeights[] = { 1, 1, 1, 1, 1, 1, 1 };

inline constexpr const char* keyLabels[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
inline constexpr std::uint32_t keyWeights[] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
inline constexpr const char* scaleLabels[] = { "major", "minor" };
inline constexpr const char* targetLabels[] = { "A", "B" };
inline constexpr std::uint32_t targetWeights[] = { 60, 40 };

/** Indices in every colour table. Named because the generator, the applier, the module and the panel all
    read them. */
namespace colourParam
{
    inline constexpr int type = 0, a = 1, b = 2, c = 3, mix = 4, shape = 5, rate = 6, depth = 7, phase = 8,
                         target = 9, key = 10, scale = 11;
    inline constexpr int count = 12;
}

#define SHUFFLEFX_COLOUR_TABLE(labels, n) \
    { choice ("Type", n, colourTypeEvenWeights, labels), \
      ranged ("A",   dist::Shape::centred, Mapping::linear, 0.0, 1.0, "%"), \
      ranged ("B",   dist::Shape::uniform, Mapping::linear, 0.0, 1.0, "%"), \
      ranged ("C",   dist::Shape::uniform, Mapping::linear, 0.0, 1.0, "%"), \
      ranged ("Mix", dist::Shape::centred, Mapping::linear, 0.0, 1.0, "%"), \
      choice ("Shape",       numShapes, moduleShapeWeights, shapeLabels), \
      choice ("Shape rate",  numRates,  rateWeights,        rateLabels), \
      ranged ("Shape depth", dist::Shape::centred, Mapping::linear, 0.0, 1.0, "%"), \
      choice ("Shape phase", 4, gatePhaseWeights, gatePhaseLabels), \
      choice ("Target", 2, targetWeights, targetLabels), \
      choice ("Key", 12, keyWeights, keyLabels), \
      choice ("Scale", 2, evenWeights, scaleLabels) }

inline constexpr ParamSpec grainParams[]  = SHUFFLEFX_COLOUR_TABLE (grainTypeLabels, 5);
inline constexpr ParamSpec toneParams[]   = SHUFFLEFX_COLOUR_TABLE (toneTypeLabels, 7);
inline constexpr ParamSpec lofiParams[]   = SHUFFLEFX_COLOUR_TABLE (lofiTypeLabels, 7);
inline constexpr ParamSpec motionParams[] = SHUFFLEFX_COLOUR_TABLE (motionTypeLabels, 5);

#undef SHUFFLEFX_COLOUR_TABLE

constexpr bool isColourModule (ModuleId m) noexcept
{
    return m == ModuleId::grain || m == ModuleId::tone || m == ModuleId::lofi || m == ModuleId::motion;
}

struct ColourTypes
{
    const ColourFx* types;
    int count;
};

constexpr ColourTypes colourTypesOf (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::grain:  return { grainTypes, 5 };
        case ModuleId::tone:   return { toneTypes, 7 };
        case ModuleId::lofi:   return { lofiTypes, 7 };
        case ModuleId::motion: return { motionTypes, 5 };
        default: break;
    }

    return { nullptr, 0 };
}

/** The effect a colour module plays for a type index (clamped). */
constexpr ColourFx colourFxFor (ModuleId m, int typeIndex) noexcept
{
    const auto t = colourTypesOf (m);

    if (t.count == 0)
        return ColourFx::freeze;

    return t.types[typeIndex < 0 ? 0 : (typeIndex >= t.count ? t.count - 1 : typeIndex)];
}

struct ParamTable
{
    const ParamSpec* specs;
    int count;
};

inline constexpr ParamTable paramTable (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::time:       return { nullptr, 0 };                                  // slots instead
        case ModuleId::gate:       return { gateParams,       9 };
        case ModuleId::filter:     return { filterParams,    10 };
        case ModuleId::character:  return { characterParams,  10 };
        case ModuleId::distortion: return { distortionParams, 13 };
        case ModuleId::noise:      return { noiseParams,      10 };
        case ModuleId::space:      return { spaceParams,      9 };
        case ModuleId::modulation: return { modulationParams, 15 };
        case ModuleId::delay:      return { delayParams,      11 };
        case ModuleId::reverb:     return { reverbParams,     11 };
        case ModuleId::pitch:      return { pitchParams,      8 };
        case ModuleId::grain:      return { grainParams,  colourParam::count };
        case ModuleId::tone:       return { toneParams,   colourParam::count };
        case ModuleId::lofi:       return { lofiParams,   colourParam::count };
        case ModuleId::motion:     return { motionParams, colourParam::count };
        case ModuleId::glue:       return { nullptr, 0 };                                  // D-08
    }

    return { nullptr, 0 };
}

/** Where a module's shaper block starts, or -1 (D-127).

    The five entries always sit at the **end** of the table and always in the same order - Shape, Rate,
    Depth, Phase, Curve - so one index locates all of them. Appending rather than inserting is deliberate:
    every other parameter keeps the index it had in version 4, which keeps `mixParamIndex`, the couplings
    and every stored override pointing at the same thing.

    Gate, Filter and Space are **not** here. Their shapers are older than this block and woven into their
    own parameters - Gate's Depth is its Depth, Filter's is Sweep - and giving them a second one would mean
    two curves on one module. */
inline constexpr int shaperBaseIndex (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::character:  return 5;
        case ModuleId::distortion: return 8;
        case ModuleId::noise:      return 5;
        case ModuleId::modulation: return 10;
        case ModuleId::delay:      return 6;
        case ModuleId::reverb:     return 6;
        case ModuleId::pitch:      return 3;

        case ModuleId::time: case ModuleId::gate: case ModuleId::filter:
        case ModuleId::space: case ModuleId::glue:
        // The colour modules carry their own curve, which moves A or B rather than a depth (D-142).
        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            break;
    }

    return -1;
}

/** Offsets inside the block, so nothing reads `base + 2` and hopes. */
enum class ShaperParam { shape = 0, rate = 1, depth = 2, phase = 3, curve = 4 };

inline constexpr int shaperParamIndex (ModuleId m, ShaperParam which) noexcept
{
    const auto base = shaperBaseIndex (m);
    return base < 0 ? -1 : base + static_cast<int> (which);
}

/** Whether the curve moves the module's **Mix** rather than a parameter inside the module (D-127).

    Four of the seven do, and none of them can carry it themselves: modules never blend dry and wet, the
    chain does (CLAUDE.md, Modul-Grenzen). So `ModuleChain` applies those four and the module applies the
    other three. The split lives here, next to the tables, because it is a fact about the tables. */
inline constexpr bool shaperMovesMix (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::delay: case ModuleId::reverb: case ModuleId::pitch: case ModuleId::character:
            return true;

        case ModuleId::distortion:   // Drive, inside the oversampled loop
        case ModuleId::noise:        // Level, and in the linear gain rather than in dBFS - see DSP_NOTES 17
        case ModuleId::modulation:   // Depth, and only when the module is synced
        case ModuleId::time: case ModuleId::gate: case ModuleId::filter:
        case ModuleId::space: case ModuleId::glue:
        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            break;
    }

    return false;
}

// ---------------------------------------------------------------------------------------------------------
// Time slots (DESIGN.md 5.2 Time, D-15, D-39, D-40)
// ---------------------------------------------------------------------------------------------------------

enum class TimeMode : std::uint8_t { repeat, stutter, reverse, halfSpeed, tapeStop, scratch };

inline constexpr const char* timeModeLabels[] = { "Repeat", "Stutter", "Reverse", "HalfSpeed", "TapeStop", "Scratch" };
inline constexpr std::uint32_t timeModeWeights[] = { 32, 22, 18, 12, 10, 6 };
inline constexpr int numTimeModes = 6;

/** Slot positions as beats in a 4/4 bar, weighted towards the end of the bar. */
inline constexpr double timePositions[] = { 3.0, 3.5, 3.75, 4.0, 4.5, 4.75 };
inline constexpr std::uint32_t timePositionWeights[] = { 10, 16, 14, 20, 22, 18 };
inline constexpr int numTimePositions = 6;

/** Lengths in units of 1/48 of a whole note, per mode. One beat (a quarter note) is 12 units, a 4/4 bar
    is 48. The same unit is used by ratePeriod48 above, so rates and lengths are directly comparable. */
inline constexpr std::uint32_t repeatLengths[]   = { 3, 6, 12 };          // 1/16, 1/8, 1/4
inline constexpr std::uint32_t reverseLengths[]  = { 12, 24 };            // 1/4, 1/2
inline constexpr std::uint32_t tapeStopLengths[] = { 12, 24, 48 };        // 1/4, 1/2, 1/1
inline constexpr std::uint32_t scratchLengths[]  = { 3, 6 };              // 1/16, 1/8

inline constexpr const char* everyLabels[] = { "1 bar", "2 bars", "4 bars" };
inline constexpr std::uint32_t everyWeights[] = { 40, 40, 20 };
inline constexpr std::uint32_t everyValues[] = { 1, 2, 4 };

struct TimeSlot
{
    std::uint8_t  mode = 0;         ///< TimeMode
    std::uint8_t  position = 0;     ///< index into timePositions
    std::uint8_t  length = 0;       ///< index into the length list for this mode
    std::uint8_t  every = 0;        ///< index into everyValues
    std::uint16_t speed = 0;        ///< quantised
    std::uint16_t smooth = 0;       ///< quantised, 2-15 ms

    bool operator== (const TimeSlot&) const = default;
};

/** Number of options for a mode's length list. */
constexpr int timeLengthCount (TimeMode mode) noexcept
{
    switch (mode)
    {
        case TimeMode::repeat:
        case TimeMode::stutter:   return 3;
        case TimeMode::reverse:
        case TimeMode::halfSpeed: return 2;
        case TimeMode::tapeStop:  return 3;
        case TimeMode::scratch:   return 2;
    }

    return 1;
}

constexpr std::uint32_t timeLength48 (TimeMode mode, int index) noexcept
{
    switch (mode)
    {
        case TimeMode::repeat:
        case TimeMode::stutter:   return repeatLengths[index];
        case TimeMode::reverse:
        case TimeMode::halfSpeed: return reverseLengths[index];
        case TimeMode::tapeStop:  return tapeStopLengths[index];
        case TimeMode::scratch:   return scratchLengths[index];
    }

    return 0;
}

/** TapeStop and Scratch are the expensive behaviours (DESIGN.md 5). */
constexpr std::uint32_t timeModeCost (TimeMode mode) noexcept
{
    return (mode == TimeMode::tapeStop || mode == TimeMode::scratch) ? 45u : 30u;
}

// ---------------------------------------------------------------------------------------------------------
// The recipe
// ---------------------------------------------------------------------------------------------------------

struct ModuleRecipe
{
    bool active = false;
    std::uint16_t params[maxParamsPerModule] = {};

    /** A value the user set, which the seed cannot express (DESIGN.md 10.1, D-114).

        The quantised index spans the range the **generator** draws from, and the panel's slider reaches
        further than that on purpose. A value outside the drawn range therefore has no index, so it is kept
        as what it is. `paramValue` returns it in place of the resolved index, which means every reader -
        the engine, the applier, the panel, the dump - sees the edited value without being told about
        overrides.

        **The generator never writes these.** A recipe that comes out of `RecipeGenerator::generate` has
        none, which is what keeps "the same seed gives the same bytes" true; the edits are put in by
        `overrides::applyTo` on a copy, and only that copy goes to the engine. */
    bool hasEdit[maxParamsPerModule] = {};
    double edited[maxParamsPerModule] = {};

    bool operator== (const ModuleRecipe& o) const noexcept
    {
        // Written out rather than defaulted, because `edited` is a double and a defaulted comparison on
        // doubles is what -Wfloat-equal warns about. Exact is right here: two recipes are the same recipe
        // only if the user set the same number, not a nearby one.
        if (active != o.active)
            return false;

        for (int i = 0; i < maxParamsPerModule; ++i)
            if (params[i] != o.params[i] || hasEdit[i] != o.hasEdit[i]
                || (hasEdit[i] && ! juce::exactlyEqual (edited[i], o.edited[i])))
                return false;

        return true;
    }

    bool operator!= (const ModuleRecipe& o) const noexcept { return ! (*this == o); }
};

struct Recipe
{
    std::uint32_t seed = 0;
    Mode mode = Mode::subtle;
    int generatorVersion = currentGeneratorVersion;

    std::uint16_t swing = 0;                  ///< quantised over 0 to 18 percent
    ModuleRecipe modules[numModules] = {};

    std::uint8_t slotCount = 0;               ///< Time only, 0 to 2
    TimeSlot slots[2] = {};

    std::uint8_t order[numModules] = {};      ///< active modules in chain order, Glue always last
    std::uint8_t orderLength = 0;

    bool distPreFilter = false;
    bool delayPreReverb = false;

    /** True when the contrast rule was skipped because nothing could reach 35 percent (D-37). */
    bool contrastSkipped = false;

    /** Set when a deep RampDown gate lets the delay fill the gaps: the same quantised index then maps to
        the wider range 12 to 45 percent, which is exactly the linear rescale D-12 asks for. */
    bool delayMixExtended = false;

    std::uint32_t budgetUsed = 0;

    bool isActive (ModuleId m) const noexcept { return modules[static_cast<int> (m)].active; }

    std::uint16_t param (ModuleId m, int index) const noexcept
    {
        return modules[static_cast<int> (m)].params[index];
    }

    bool operator== (const Recipe& o) const noexcept
    {
        // Also written out: `Recipe` holds a `ModuleRecipe`, whose comparison is no longer defaultable.
        if (seed != o.seed || mode != o.mode || generatorVersion != o.generatorVersion
            || swing != o.swing || slotCount != o.slotCount || orderLength != o.orderLength
            || distPreFilter != o.distPreFilter || delayPreReverb != o.delayPreReverb
            || contrastSkipped != o.contrastSkipped || delayMixExtended != o.delayMixExtended
            || budgetUsed != o.budgetUsed)
            return false;

        for (int i = 0; i < numModules; ++i)
            if (modules[i] != o.modules[i] || order[i] != o.order[i])
                return false;

        return slots[0] == o.slots[0] && slots[1] == o.slots[1];
    }

    bool operator!= (const Recipe& o) const noexcept { return ! (*this == o); }
};

/** The cost of Time for this recipe, which depends on the slots that were drawn (D-39). */
std::uint32_t timeCost (const Recipe& recipe) noexcept;

/** Range for a ranged parameter. Most come straight from the spec; Filter cutoff and Reverb decay and
    predelay depend on another parameter of the same module. */
struct Range { double minimum, maximum; };

Range paramRange (const Recipe& recipe, ModuleId module, int index) noexcept;

/** Turns a quantised index into the value it stands for. The only place integers become doubles. */
double paramValue (const Recipe& recipe, ModuleId module, int index) noexcept;

/** Human-readable value, used by the dump and by the GUI. */
juce::String paramText (const Recipe& recipe, ModuleId module, int index);

/** The same formatting for a value that does not come from the recipe - an override the user set, which
    the panel has to show in the same units as the rolled one. For a choice, `value` is the option index.

    Two functions rather than one with a default, because the panel must not be able to ask for the rolled
    text by accident when an override exists: the two calls read differently at the call site. */
juce::String paramText (ModuleId module, int index, double value);

} // namespace shufflefx
