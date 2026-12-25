#include "core/RecipeGenerator.h"
#include "core/Hash.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace shufflefx
{

namespace
{

// Every decision gets its own purpose, so that adding a decision never shifts an existing one.
namespace purpose
{
    constexpr std::uint32_t swing          = 0x0001;
    // 0x0002 was the target count until version 8, 0x0006 the free selection until version 7.
    constexpr std::uint32_t order          = 0x0003;
    constexpr std::uint32_t distPreFilter  = 0x0004;
    constexpr std::uint32_t delayPreReverb = 0x0005;
    constexpr std::uint32_t slotCount      = 0x0010;
    constexpr std::uint32_t slotBase       = 0x0020;    // + slot * 16 + field
    constexpr std::uint32_t paramBase      = 0x0100;    // + parameter index
    constexpr std::uint32_t sweepIsZero    = 0x0200;
    constexpr std::uint32_t rateRelation   = 0x0300;    // + module index
    constexpr std::uint32_t rateDeviation  = 0x0310;    // once per recipe, not per module (D-127)
    constexpr std::uint32_t colourLfoOn    = 0x0400;    // colour modules: whether the curve moves (D-142)
    constexpr std::uint32_t colourRoot     = 0x0410;    // once per recipe: the key every tonal colour shares
    constexpr std::uint32_t colourScale    = 0x0411;
    constexpr std::uint32_t archetype      = 0x0500;    // once per recipe: which chain idea (D-143)
    constexpr std::uint32_t archetypeSlot  = 0x0510;    // + slot index: which module fills it
    constexpr std::uint32_t chaosSwap      = 0x0520;    // Chaos only: one neighbour swap in the order
    constexpr std::uint32_t reelCount      = 0x0530;    // once per recipe: how many modules (D-145)
    constexpr std::uint32_t archetypeCut   = 0x0531;    // which slots go when the chain is shorter than the idea
    constexpr std::uint32_t suggestion     = 0x10000;   // + round and chain length: RANDOM in the add menu
    constexpr std::uint32_t extraReel      = 0x0540;    // + reel index: the modules beyond the idea
}

constexpr const char* globalId = "global";

/** **The mode bits are stripped here, and that is D-119.**

    Every configuration draw goes through this function, so this is the one place that decides what a
    sub-seed is a function of. Until version 4 it was the whole 32-bit value including the two mode bits -
    which meant the mode dropdown, which rewrites exactly those two bits, changed every decision. The lower
    thirty bits stayed in the string and had no influence on the result: over 200 seeds, Subtle and Rhythmic
    shared a swing 40 times and a first module 18, which is what two independent draws look like.

    DESIGN 4.1 promises the opposite - "the same roll in a different character", the modes directly
    comparable - and now it is true: the same lower thirty bits give the same sequence of draws, and the
    mode changes only the weights and limits those draws are made against.

    **The runtime hash is not affected.** `hash(seed, moduleId, sampleIndex, channel)` in the noise module
    still takes the whole value: it is not a draw the modes should share, and changing it would move the
    audio without moving a recipe. */
Pcg32 rngFor (std::uint32_t seed, const char* moduleId, std::uint32_t p) noexcept
{
    return Pcg32 { subSeed (seed & 0x3FFFFFFFu, moduleId, p) };
}

/** Scales a quantised index towards the low end of its range. Every coupling in DESIGN.md 7.4 and every
    damping in 7.7 works this way: the index is the intensity, so scaling it lowers the parameter while
    keeping it inside the range the specification documents (D-48). */
std::uint16_t scaleIndex (std::uint16_t index, double factor) noexcept
{
    return static_cast<std::uint16_t> (std::lround (static_cast<double> (index) * factor));
}

/** Moves a quantised index down by a number of steps, never below zero. */
std::uint16_t offsetIndex (std::uint16_t index, int steps) noexcept
{
    const auto shifted = static_cast<int> (index) + steps;
    return static_cast<std::uint16_t> (std::clamp (shifted, 0, static_cast<int> (rangedSteps) - 1));
}

/** Normalised position of a ranged parameter in 0 to 1. */
/** A quantised 0..1 index squeezed into [lo, hi] of the same axis: how the mode's colour profile narrows A,
    Mix and the curve's depth of a colour module (D-142). */
std::uint16_t intoRange (std::uint16_t index, double lo, double hi) noexcept
{
    const auto unit = static_cast<double> (index) / static_cast<double> (rangedSteps - 1);
    const auto value = juce::jlimit (0.0, 1.0, lo + (hi - lo) * unit);
    return static_cast<std::uint16_t> (std::lround (value * (rangedSteps - 1)));
}

/** What makes a colour module a colour module of its mode (D-142). Runs after the table's own draws, in
    `generate` and in `drawModule` alike:

    - the **type** is drawn with the mode's weights from `colourFxInfo`, so Dirty reaches for Crush and Fold
      and Subtle for Exciter and Ensemble;
    - **A**, **Mix** and the curve's **depth** are squeezed into the mode's profile, and the curve is off as
      often as the profile says;
    - **Key** and **Scale** are one draw per recipe, so every tonal colour of a seed sits in the same key.

    Every decision has its own purpose and is shifted by the re-roll stride like the table's own draws, so a
    re-roll gives a different module of the same mode. */
void drawColourSpecifics (Recipe& recipe, std::uint32_t seed, ModuleId module, int reroll) noexcept;

/** Sweet spots (D-143, D-147): the window inside a range that a shuffle draws from, per mode. The ranges stay
    wider than that - a hand on the knob reaches every value. Until version 9 the windows only kept a chain
    safe and left most effects barely audible; now each has a floor as well, so an effect that is in the chain
    is heard. Subtle sits lowest, Chaos highest. What a strong setting breaks, the listening check sorts out.
    Runs after the draw, in `generate` and `drawModule`. */
void applySweetSpots (Recipe& recipe, ModuleId module) noexcept;

double normalised (const Recipe& recipe, ModuleId module, int index) noexcept
{
    return static_cast<double> (recipe.param (module, index)) / static_cast<double> (rangedSteps - 1);
}

int mixParamIndex (ModuleId module) noexcept;

/** What Delay and Reverb may add up to: a room around the sound in Subtle, a sound inside a room elsewhere. */
constexpr double wetBudgetOf (Mode mode) noexcept { return mode == Mode::subtle ? 0.45 : 0.80; }

/** A long chain is mixed drier per module (D-145). Four modules at full wet are a sound; eight are mud, and
    the autogain runs out of reach. From the fifth module on every drawn mix comes down a step, so the whole
    stays about as wet as four. Only what a seed draws: a hand on the knob reaches everything. */
void applyCrowding (Recipe& recipe, ModuleId module) noexcept
{
    auto count = 0;

    for (int i = 0; i < numEffectModules; ++i)
        if (recipe.modules[i].active)
            ++count;

    constexpr double carefulScale[] = { 1.0, 0.90, 0.80, 0.70, 0.60 };   // 4, 5, 6, 7, 8 modules
    constexpr double strongScale[] = { 1.0, 0.95, 0.90, 0.85, 0.80 };   // Dirty and Chaos stay wet (D-147)
    const auto step = std::clamp (count - 4, 0, 4);
    const auto factor = recipe.mode == Mode::subtle || recipe.mode == Mode::rhythmic ? carefulScale[step] : strongScale[step];

    if (step == 0 || module == ModuleId::glue)
        return;

    auto& params = recipe.modules[static_cast<int> (module)].params;

    if (const auto mix = mixParamIndex (module); mix >= 0)
        params[mix] = scaleIndex (params[mix], factor);

    // A gate or a closed filter among many other modules takes more level than the autogain may bring back.
    if (module == ModuleId::gate)
        params[2] = scaleIndex (params[2], 1.0 - 0.22 * step);
    else if (module == ModuleId::filter && params[0] == 0)
        params[1] = intoRange (params[1], 0.1 * step, 1.0);
    else if (module == ModuleId::filter && params[0] == 1)
        params[1] = scaleIndex (params[1], 1.0 - 0.1 * step);
}

/** A window per mode, as values on the parameter's own axis: Subtle, Rhythmic, Dirty, Chaos. */
struct Window
{
    double low[4], high[4];
};

void applySweetSpots (Recipe& recipe, ModuleId module) noexcept
{
    const auto mode = static_cast<int> (recipe.mode) & 3;
    auto& params = recipe.modules[static_cast<int> (module)].params;

    // From the whole range into the mode's window. For parameters on a linear axis with a fixed range.
    const auto into = [&] (int index, const Window& window)
    {
        const auto& spec = paramTable (module).specs[index];
        const auto unit = [&spec] (double value) { return (value - spec.minimum) / (spec.maximum - spec.minimum); };
        params[index] = intoRange (params[index], unit (window.low[mode]), unit (window.high[mode]));
    };

    // The same as shares of the range, for the logarithmic and the type-dependent ones.
    const auto intoShare = [&] (int index, const Window& window)
    {
        params[index] = intoRange (params[index], window.low[mode], window.high[mode]);
    };

    switch (module)
    {
        case ModuleId::gate:
            into (2, { { 0.35, 0.50, 0.45, 0.50 }, { 0.50, 0.85, 0.75, 0.85 } });    // depth
            into (5, { { 0.60, 0.85, 0.80, 0.85 }, { 0.80, 1.00, 1.00, 1.00 } });    // mix
            into (7, { { 0.40, 0.30, 0.30, 0.25 }, { 0.60, 0.60, 0.60, 0.55 } });    // duty: open long enough
            break;

        case ModuleId::filter:
            // Low-pass: how far it closes. High-pass: how far it opens. A band-pass sits anywhere.
            if (params[0] == 0)
                intoShare (1, { { 0.30, 0.00, 0.00, 0.00 }, { 0.80, 0.60, 0.55, 0.65 } });
            else if (params[0] == 1)
                intoShare (1, { { 0.20, 0.35, 0.30, 0.35 }, { 0.60, 0.95, 0.85, 1.00 } });

            into (2, { { 0.70, 1.20, 1.20, 1.40 }, { 1.60, 2.40, 2.40, 2.50 } });    // resonance

            // The sweep is what makes a filter an effect rather than a tone setting. Zero stays zero.
            if (params[3] > 0)
                into (3, { { 0.15, 0.45, 0.40, 0.50 }, { 0.40, 0.95, 0.85, 1.00 } });

            break;

        case ModuleId::character:
            into (1, { { 2.00, 4.00, 5.00, 4.50 }, { 5.00, 8.00, 8.00, 8.00 } });    // drive
            into (4, { { 0.35, 0.65, 0.75, 0.75 }, { 0.60, 0.95, 1.00, 1.00 } });    // mix
            break;

        case ModuleId::distortion:
            into (1, { { 4.00, 7.00, 10.0, 9.00 }, { 9.00, 15.0, 18.0, 18.0 } });    // drive
            into (7, { { 0.20, 0.45, 0.60, 0.60 }, { 0.40, 0.75, 0.90, 0.90 } });    // mix
            break;

        case ModuleId::space:
            into (3, { { 0.15, 0.45, 0.40, 0.50 }, { 0.40, 0.85, 0.80, 0.90 } });    // pan amount
            into (5, { { 0.50, 0.80, 0.80, 0.85 }, { 0.80, 1.00, 1.00, 1.00 } });    // mix
            break;

        case ModuleId::modulation:
            into (4, { { 0.25, 0.50, 0.50, 0.55 }, { 0.50, 0.80, 0.80, 0.85 } });    // depth
            into (5, { { 0.00, 0.30, 0.30, 0.35 }, { 0.30, 0.65, 0.65, 0.70 } });    // feedback
            into (7, { { 0.30, 0.50, 0.50, 0.55 }, { 0.50, 0.75, 0.75, 0.80 } });    // mix
            break;

        case ModuleId::delay:
            into (1, { { 0.18, 0.30, 0.30, 0.35 }, { 0.40, 0.58, 0.58, 0.62 } });    // feedback
            into (5, { { 0.16, 0.30, 0.28, 0.32 }, { 0.32, 0.50, 0.48, 0.55 } });    // mix
            break;

        case ModuleId::reverb:
            intoShare (2, { { 0.00, 0.10, 0.10, 0.15 }, { 0.65, 0.65, 0.70, 0.85 } });    // decay
            into (5, { { 0.14, 0.22, 0.24, 0.30 }, { 0.28, 0.45, 0.48, 0.60 } });         // mix
            break;

        case ModuleId::pitch:
            into (2, { { 0.25, 0.50, 0.60, 0.65 }, { 0.50, 0.90, 1.00, 1.00 } });    // mix
            break;

        // The colour modules take their windows from the mode's profile (`drawColourSpecifics`).
        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
        case ModuleId::noise: case ModuleId::time: case ModuleId::glue:
            break;
    }
}

void drawColourSpecifics (Recipe& recipe, std::uint32_t seed, ModuleId module, int reroll) noexcept
{
    if (! isColourModule (module))
        return;

    auto& target = recipe.modules[static_cast<int> (module)];
    const auto modeIndex = static_cast<int> (recipe.mode) & 3;
    const auto& profile = colourProfileFor (recipe.mode);
    const auto types = colourTypesOf (module);
    const auto stride = static_cast<std::uint32_t> (reroll) * RecipeGenerator::rerollStride;
    const auto* id = info (module).id;

    {
        std::uint32_t weights[8] = {};

        for (int i = 0; i < types.count; ++i)
            weights[i] = info (types.types[i]).weights[modeIndex];

        // A gate already cuts the sound in time; Gated and Pump on top would cut it twice and leave too
        // little for the autogain to bring back (D-143). Chaos may.
        if (module == ModuleId::motion && recipe.isActive (ModuleId::gate) && recipe.mode != Mode::chaos)
            weights[3] = weights[4] = 0;

        auto rng = rngFor (seed, id, purpose::paramBase + stride + colourParam::type);
        target.params[colourParam::type] = static_cast<std::uint16_t> (
            dist::weightedChoice (rng, weights, static_cast<std::uint32_t> (types.count)));
    }

    target.params[colourParam::a] = intoRange (target.params[colourParam::a], profile.intensityMin, profile.intensityMax);
    target.params[colourParam::mix] = intoRange (target.params[colourParam::mix], profile.mixMin, profile.mixMax);

    {
        auto rng = rngFor (seed, id, purpose::colourLfoOn + stride);
        target.params[colourParam::depth] = dist::drawBool (rng, profile.lfoPercent)
                                              ? intoRange (target.params[colourParam::depth],
                                                           profile.lfoDepthMin, profile.lfoDepthMax)
                                              : std::uint16_t { 0 };
    }

    {
        auto rng = rngFor (seed, globalId, purpose::colourRoot);
        target.params[colourParam::key] = static_cast<std::uint16_t> (rng.nextBelow (12));
    }
    {
        auto rng = rngFor (seed, globalId, purpose::colourScale);
        target.params[colourParam::scale] = static_cast<std::uint16_t> (dist::drawBool (rng, 50) ? 1 : 0);
    }
}

// --- rate helpers (DESIGN.md 7.5) ---------------------------------------------------------------------

enum class RateFamily { straight, dotted, triplet };

RateFamily familyOf (int rate) noexcept
{
    if (rate == 4 || rate == 5) return RateFamily::dotted;
    if (rate == 6 || rate == 7) return RateFamily::triplet;
    return RateFamily::straight;
}

/** The rate in the same family whose period is `numerator/denominator` of this one, or the original when
    the family has no such entry. Doubling and halving must not cross families. */
int relatedRate (int rate, int numerator, int denominator) noexcept
{
    const auto family = familyOf (rate);
    const auto target = ratePeriod48[rate] * static_cast<std::uint32_t> (numerator) / static_cast<std::uint32_t> (denominator);

    for (int i = 0; i < numGeneratorRates; ++i)
        if (familyOf (i) == family && ratePeriod48[i] == target)
            return i;

    return rate;
}

/** Nearest rate in `allowed` measured by period, used to pull a derived rate back into a module's own
    permitted set (F-7). */
int nearestAllowedRate (int rate, const std::uint32_t* allowed) noexcept
{
    if (allowed[rate] > 0)
        return rate;

    int best = rate;
    std::uint32_t bestDistance = 0xFFFFFFFFu;

    for (int i = 0; i < numGeneratorRates; ++i)
    {
        if (allowed[i] == 0)
            continue;

        const auto a = ratePeriod48[i];
        const auto b = ratePeriod48[rate];
        const auto distance = a > b ? a - b : b - a;

        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = i;
        }
    }

    return best;
}

/** Rate weights with everything shorter than 1/8 removed, for the TapeStop and Scratch exclusion. */
void restrictedRateWeights (std::uint32_t* out) noexcept
{
    for (int i = 0; i < numGeneratorRates; ++i)
        out[i] = ratePeriod48[i] < ratePeriod48[1] ? 0u : rateWeights[i];
}

/** Index of the Rate parameter for a shaper, or -1. */
int rateParamIndex (ModuleId module) noexcept
{
    switch (module)
    {
        case ModuleId::gate:   return 1;
        case ModuleId::filter: return 5;
        case ModuleId::space:  return 1;

        // The seven shapers added in version 5 keep their rate in the appended block (D-127).
        case ModuleId::character: case ModuleId::distortion: case ModuleId::noise:
        case ModuleId::modulation: case ModuleId::delay: case ModuleId::reverb: case ModuleId::pitch:
            return shaperParamIndex (module, ShaperParam::rate);

        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            return colourParam::rate;

        case ModuleId::time: case ModuleId::glue:
            break;
    }

    return -1;
}

int mixParamIndex (ModuleId module) noexcept
{
    switch (module)
    {
        case ModuleId::gate:       return 5;
        case ModuleId::character:  return 4;
        case ModuleId::distortion: return 7;
        case ModuleId::space:      return 5;
        case ModuleId::modulation: return 7;
        case ModuleId::delay:      return 5;
        case ModuleId::reverb:     return 5;
        case ModuleId::pitch:      return 2;

        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            return colourParam::mix;

        // Filter and Glue have no mix at all; Time and Noise are fixed at 100 percent.
        case ModuleId::time: case ModuleId::filter: case ModuleId::noise: case ModuleId::glue:
            break;
    }

    return -1;
}

/** The parameter the contrast rule measures alongside the mix (D-10). */
int characteristicParamIndex (ModuleId module) noexcept
{
    switch (module)
    {
        case ModuleId::gate:       return 2;    // Depth
        case ModuleId::filter:     return 3;    // Sweep
        case ModuleId::character:  return 1;    // Drive
        case ModuleId::distortion: return 1;    // Drive
        case ModuleId::noise:      return 1;    // Level
        case ModuleId::space:      return 3;    // Pan amount
        case ModuleId::modulation: return 4;    // Depth
        case ModuleId::delay:      return 1;    // Feedback
        case ModuleId::reverb:     return 2;    // Decay
        // Pitch has none. Its intensity is half interval and half mix, and the interval is an option index
        // around the middle: scaling it towards zero moves it towards *minus seven semitones*, which is a
        // stronger setting and not a weaker one. The contrast rule would then make the module louder while
        // trying to quieten it, and the rule invariant over ten thousand seeds catches exactly that. The
        // mix is scaled on its own below, and the interval is the module's floor (`contrastFloorOf`).

        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            return colourParam::a;   // the effect's strength (D-142)

        case ModuleId::time: case ModuleId::pitch: case ModuleId::glue:
            break;
    }

    return -1;
}

// --- module weights per mode (D-05) --------------------------------------------------------------------

/** Chance of even attempting a second Time slot, per mode (D-47). Subtle never gets one. */
constexpr std::uint32_t strongTimePositionWeights[numTimePositions] = { 34, 20, 10, 20, 10, 6 };
constexpr std::uint32_t strongEveryWeights[] = { 80, 20, 0 };

constexpr std::uint32_t secondSlotChance[] = { 0, 60, 45, 70 };

// The last column is Pitch (D-121). **Provisional**: it is a strong, distinct intervention, so it is rare
// where the mode is restrained and common where it is not - the same shape as Distortion's column, one step
// gentler because a fifth is more conspicuous than a little grit. These are the numbers the listening test
// judges, and the only ones in this table that have never been heard.
//
// A size trap avoided here rather than found later: these arrays are sized `numEffectModules`, so leaving
// them at ten entries would have zero-filled the eleventh and given Pitch weight zero in every mode -
// silently, with no warning and every test green.
//
// The last four columns are the colour modules Grain, Tone, Lo-Fi and Motion (D-142). Where a mode wants
// colour is in these four numbers: Subtle reaches for a little Tone and Motion, Rhythmic for Grain (chop,
// scatter) and Motion (pump, gated), Dirty for Lo-Fi, Chaos for all of it. They compete with the other
// modules for the same places, so a colourful seed has fewer of the rest.
constexpr std::uint32_t subtleWeights[numEffectModules]   = {  4,  8, 30, 10,  0,  6, 26, 14, 18, 26,  6,   4,  8,  4, 10 };
constexpr std::uint32_t rhythmicWeights[numEffectModules] = { 36, 30, 18,  8,  8,  3,  8, 10, 18, 10, 10,  28, 12, 10, 18 };
constexpr std::uint32_t dirtyWeights[numEffectModules]    = { 14, 12, 15, 20, 32,  8,  6, 10, 12,  8, 14,  14, 18, 30, 10 };
constexpr std::uint32_t chaosWeights[numEffectModules]    = { 28, 18, 18, 12, 22,  6, 10, 18, 20, 20, 24,  36, 34, 28, 26 };

// --- chain archetypes (D-143) ----------------------------------------------------------------------------
//
// **A shuffle picks a chain idea first and only then the modules.** Free selection by weight produced every
// combination the budget allowed, and most of them were not a chain anyone would build: three movers and no
// room, two dirt stages back to back, a lone filter. An archetype is a short list of slots in musical order -
// something that shapes or chops, something that colours, something that moves, a room at the end - and
// each slot names the modules that may fill it. The mode's weights then choose among those, so a mode still
// sounds like itself; it just never leaves the path of a chain that makes sense.
//
// Every archetype has at least one colouring slot and ends in time or space, so every shuffle has colour and
// a room around it. Only one slot per archetype holds a hard distortion (Distortion, Lo-Fi).

constexpr std::uint32_t bit (ModuleId m) noexcept { return 1u << static_cast<int> (m); }

constexpr auto mTime = bit (ModuleId::time), mGate = bit (ModuleId::gate), mFilter = bit (ModuleId::filter),
               mCharacter = bit (ModuleId::character), mDistortion = bit (ModuleId::distortion),
               mNoise = bit (ModuleId::noise), mSpace = bit (ModuleId::space), mModulation = bit (ModuleId::modulation),
               mDelay = bit (ModuleId::delay), mReverb = bit (ModuleId::reverb), mPitch = bit (ModuleId::pitch),
               mGrain = bit (ModuleId::grain), mTone = bit (ModuleId::tone), mLofi = bit (ModuleId::lofi),
               mMotion = bit (ModuleId::motion);

constexpr auto mRoom = mDelay | mReverb;
constexpr auto mMover = mModulation | mMotion;

struct Archetype
{
    std::uint32_t slots[5];
    int count;
};

constexpr Archetype subtleArchetypes[] =
{
    { { mCharacter | mTone, mReverb }, 2 },                                   // warmth in a room
    { { mMover, mRoom }, 2 },                                                 // chorus into space
    { { mFilter | mTone, mDelay }, 2 },                                       // shaped echo
    { { mCharacter, mSpace | mMover, mReverb }, 3 },                          // warm, wide, room
    { { mTone | mFilter, mMover | mSpace, mRoom }, 3 },                       // air and movement
    { { mGate, mSpace | mModulation, mDelay }, 3 }                            // soft pulse
};

constexpr Archetype rhythmicArchetypes[] =
{
    { { mGate, mMover, mDelay }, 3 },                                         // pulse, sway, echo
    { { mTime, mFilter | mTone, mReverb }, 3 },                               // stutter through a filter
    { { mGrain, mCharacter, mRoom }, 3 },                                     // chopped and warm
    { { mGate, mFilter, mMover, mReverb }, 4 },                               // trance gate
    { { mTime | mGrain, mLofi | mCharacter, mSpace, mDelay }, 4 },            // broken tape
    { { mCharacter, mGrain | mGate, mMotion, mDelay }, 4 }                    // pump and chop
};

constexpr Archetype dirtyArchetypes[] =
{
    { { mDistortion, mFilter, mMover, mRoom }, 4 },                           // drive, sweep, sway
    { { mLofi, mMover, mRoom }, 3 },                                          // lo-fi wobble
    { { mCharacter, mNoise, mDelay }, 3 },                                    // dusty echo
    { { mDistortion | mLofi, mTone, mSpace, mReverb }, 4 },                   // crushed and tuned
    { { mPitch, mDistortion | mCharacter, mFilter, mDelay }, 4 },             // pitched grit
    { { mGrain | mGate, mLofi | mDistortion, mRoom }, 3 }                     // chopped dirt
};

constexpr Archetype chaosArchetypes[] =
{
    { { mTime | mGrain, mDistortion | mLofi, mTone | mFilter | mMover, mRoom }, 4 },
    { { mPitch, mGrain | mLofi | mCharacter, mMotion | mSpace, mReverb }, 4 },
    { { mGate | mTime, mTone, mDistortion, mDelay }, 4 },
    { { mGrain | mPitch, mCharacter | mDistortion | mLofi, mNoise | mTone | mMover | mSpace, mRoom }, 4 },
    { { mGrain, mTone | mLofi, mMotion, mRoom }, 4 },
    { { mPitch | mTime, mFilter | mTone, mMover, mRoom }, 4 }
};

struct ArchetypeList
{
    const Archetype* items;
    int count;
};

ArchetypeList archetypesFor (Mode mode) noexcept
{
    switch (mode)
    {
        case Mode::subtle:   return { subtleArchetypes,   static_cast<int> (std::size (subtleArchetypes)) };
        case Mode::rhythmic: return { rhythmicArchetypes, static_cast<int> (std::size (rhythmicArchetypes)) };
        case Mode::dirty:    return { dirtyArchetypes,    static_cast<int> (std::size (dirtyArchetypes)) };
        case Mode::chaos:    return { chaosArchetypes,    static_cast<int> (std::size (chaosArchetypes)) };
    }

    return { subtleArchetypes, static_cast<int> (std::size (subtleArchetypes)) };
}

/** Where a module sits in a chain built by ear: things that cut or chop the sound first, then the dirt,
    then what shapes the spectrum, then movement, and time and space at the end (D-143). */
constexpr int stageOf (int module) noexcept
{
    switch (static_cast<ModuleId> (module))
    {
        case ModuleId::gate: case ModuleId::time: case ModuleId::grain: case ModuleId::pitch:      return 0;
        case ModuleId::character: case ModuleId::distortion: case ModuleId::lofi:                  return 1;
        case ModuleId::filter: case ModuleId::tone: case ModuleId::noise:                          return 2;
        case ModuleId::modulation: case ModuleId::motion: case ModuleId::space:                    return 3;
        case ModuleId::delay: case ModuleId::reverb:                                               return 4;
        case ModuleId::glue: break;
    }

    return 5;
}

} // namespace

bool RecipeGenerator::Locks::any() const noexcept
{
    for (int i = 0; i < numModules; ++i)
        if (locked[i] || removed[i] || added[i])
            return true;

    return false;
}

int RecipeGenerator::reelCountOf (std::uint32_t seed) noexcept
{
    auto rng = rngFor (seed, globalId, purpose::reelCount);
    return minReels + static_cast<int> (rng.nextBelow (static_cast<std::uint32_t> (maxReels - minReels + 1)));
}

const std::uint32_t* RecipeGenerator::weightsFor (Mode mode) noexcept
{
    switch (mode)
    {
        case Mode::subtle:   return subtleWeights;
        case Mode::rhythmic: return rhythmicWeights;
        case Mode::dirty:    return dirtyWeights;
        case Mode::chaos:    return chaosWeights;
    }

    return subtleWeights;
}

ModuleId RecipeGenerator::suggestModule (const Recipe& standing, Mode mode, std::uint32_t round) noexcept
{
    std::uint32_t weights[numEffectModules] = {};
    std::uint32_t total = 0;

    for (int i = 0; i < numEffectModules; ++i)
        if (! standing.isActive (static_cast<ModuleId> (i)))
            total += (weights[i] = weightsFor (mode)[i]);

    if (total == 0)
        return ModuleId::glue;

    auto rng = rngFor (standing.seed, globalId, purpose::suggestion + round * 16u + static_cast<std::uint32_t> (standing.orderLength));
    return static_cast<ModuleId> (dist::weightedChoice (rng, weights, numEffectModules));
}

double RecipeGenerator::contrastFloorOf (const Recipe& recipe, ModuleId module) noexcept
{
    if (module == ModuleId::time)
        return 0.5;    // fixed mix, shortest segment still leaves it here

    if (module == ModuleId::glue)
        return 1.0;

    if (module == ModuleId::filter)
    {
        // Resonance and sweep can go to zero; the cutoff term stays.
        auto zeroed = recipe;
        zeroed.modules[static_cast<int> (ModuleId::filter)].params[2] = 0;
        zeroed.modules[static_cast<int> (ModuleId::filter)].params[3] = 0;
        return intensityOf (zeroed, module);
    }

    if (module == ModuleId::pitch)
    {
        // The interval is a choice and cannot be scaled; only the mix can go to zero.
        auto zeroed = recipe;
        zeroed.modules[static_cast<int> (ModuleId::pitch)].params[2] = 0;         // mix
        return intensityOf (zeroed, module);
    }

    if (module == ModuleId::distortion && recipe.param (module, 0) == 3)
    {
        // Bits and decimation are discrete choices, not something the contrast rule can scale.
        auto zeroed = recipe;
        zeroed.modules[static_cast<int> (ModuleId::distortion)].params[1] = 0;    // drive
        zeroed.modules[static_cast<int> (ModuleId::distortion)].params[7] = 0;    // mix
        return intensityOf (zeroed, module);
    }

    return 0.0;
}

bool RecipeGenerator::canReachContrastTarget (const Recipe& recipe, ModuleId module) noexcept
{
    return contrastFloorOf (recipe, module) <= 0.35;
}

double RecipeGenerator::intensityOf (const Recipe& recipe, ModuleId module) noexcept
{
    if (! recipe.isActive (module))
        return 1.0;

    if (module == ModuleId::time)
    {
        // Longer segments intervene more. Mix is fixed, so this never drops below 0.5.
        double longest = 0.0;

        for (int i = 0; i < recipe.slotCount; ++i)
        {
            const auto mode = static_cast<TimeMode> (recipe.slots[i].mode);
            const auto count = timeLengthCount (mode);
            longest = std::max (longest, count > 1 ? static_cast<double> (recipe.slots[i].length) / (count - 1) : 0.0);
        }

        return 0.5 + 0.5 * longest;
    }

    if (module == ModuleId::glue)
        return 1.0;

    // Pitch works through the size of the interval, and the interval is an option index around the middle -
    // the generic reading would call "minus seven semitones" the gentlest setting there is. Mix and the
    // distance from zero carry half each.
    //
    // **Above the early return below, and that is the whole point.** Pitch has no characteristic index, so
    // with this block underneath it the function returned 1.0 for every Pitch and the contrast rule never
    // looked at it. The C++ side then scaled a different module than the Python mirror did, and the two
    // disagreed on two recipes out of two hundred - which is what the mirror is for.
    if (module == ModuleId::pitch)
    {
        const auto option = static_cast<int> (recipe.param (module, 0));
        const auto interval = std::abs (option - 7) / 7.0;

        return 0.5 * interval + 0.5 * normalised (recipe, module, 2);
    }

    const auto characteristic = characteristicParamIndex (module);

    if (characteristic < 0)
        return 1.0;

    const auto characteristicValue = normalised (recipe, module, characteristic);

    // A filter works through its cutoff, not through a mix, and a filter that does not sweep is still
    // very audible. Measuring only sweep and resonance rated a low-pass at 1.6 kHz as 0.05 and let it
    // satisfy the contrast rule for free (D-51). The cutoff distance from the neutral setting carries
    // half the weight, resonance and sweep a quarter each.
    if (module == ModuleId::filter)
    {
        const auto cutoff = paramValue (recipe, module, 1);
        const auto type = recipe.param (module, 0);

        constexpr double octaveSpan = 10.0;

        // A band-pass cuts deep wherever it sits, so its reach does not come from the cutoff. It comes
        // from the blend: at 0.35 two thirds of the input are reconstructed around it, and a filter that
        // mild must not count as much as a full one (D-73).
        double reach = 0.6 * paramValue (recipe, module, filterBlendIndex);

        if (type == 0)                                                 // low-pass: distance below 20 kHz
            reach = std::log2 (20000.0 / std::max (cutoff, 1.0)) / octaveSpan;
        else if (type == 1)                                            // high-pass: distance above 20 Hz
            reach = std::log2 (std::max (cutoff, 1.0) / 20.0) / octaveSpan;

        reach = std::clamp (reach, 0.0, 1.0);

        return 0.5 * reach
             + 0.25 * normalised (recipe, module, 2)                   // resonance
             + 0.25 * characteristicValue;                             // sweep
    }

    if (module == ModuleId::noise)
        return characteristicValue;

    // Bitcrush is destructive through its bit depth and its decimation factor; drive barely matters. The
    // two carry half the weight, mix and drive a quarter each - the same shape as the filter (D-53).
    if (module == ModuleId::distortion && recipe.param (module, 0) == 3)
    {
        const auto bits = recipe.param (module, 2);      // 0 = 6 bit, 6 = 12 bit
        const auto rate = recipe.param (module, 3);      // 0 = factor 2, 6 = factor 8
        const auto destruction = 0.5 * (1.0 - bits / 6.0) + 0.5 * (rate / 6.0);

        return 0.5 * destruction
             + 0.25 * normalised (recipe, module, 7)     // mix
             + 0.25 * characteristicValue;               // drive
    }

    const auto mix = mixParamIndex (module);

    if (mix < 0)
        return characteristicValue;

    return 0.5 * (normalised (recipe, module, mix) + characteristicValue);
}

Recipe RecipeGenerator::generate (std::uint32_t seed)
{
    return generate (seed, Locks {});
}

Recipe RecipeGenerator::generate (std::uint32_t seed, const Locks& locks)
{
    Recipe recipe;
    recipe.seed = seed;
    recipe.mode = seed::modeOf (seed);

    const auto mode = recipe.mode;

    // --- 1. Swing ------------------------------------------------------------------------------------
    {
        auto rng = rngFor (seed, globalId, purpose::swing);
        recipe.swing = dist::drawBool (rng, 40) ? 0
                                                : static_cast<std::uint16_t> (dist::drawIndex (rng, rangedSteps, dist::Shape::lowBiased));
    }

    // --- 2. Time slots, before selection so that the cost is known (D-07, D-39, D-40) ------------------
    {
        // Subtle is the only mode without a second slot at all; the others differ by probability (D-47).
        const auto secondChance = secondSlotChance[static_cast<int> (mode)];
        const int maxSlots = secondChance > 0 ? 2 : 1;

        // Outside Subtle the cut comes early in the bar and in nearly every bar (D-147): once every four
        // bars on the last sixteenth is an ornament, not an effect.
        const auto* positionWeightsFor = mode == Mode::subtle ? timePositionWeights : strongTimePositionWeights;
        const auto* everyWeightsFor = mode == Mode::subtle ? everyWeights : strongEveryWeights;

        std::uint32_t modeWeights[numTimeModes];

        for (int i = 0; i < numTimeModes; ++i)
            modeWeights[i] = timeModeWeights[i];

        // TapeStop and Scratch never appear in Subtle (DESIGN.md 5.2 Time).
        if (mode == Mode::subtle)
            modeWeights[static_cast<int> (TimeMode::tapeStop)] = modeWeights[static_cast<int> (TimeMode::scratch)] = 0;

        // Positions come first for both slots, because a slot lasts until the next one starts and the
        // grain length must fit inside it (D-52). Every field keeps its own purpose, so drawing in this
        // order changes no value that is not deliberately filtered.
        const auto drawModeAndPosition = [&] (int slotIndex, const std::uint32_t* positionWeights) -> bool
        {
            const auto base = purpose::slotBase + static_cast<std::uint32_t> (slotIndex) * 16;

            std::uint32_t positionTotal = 0;

            for (int i = 0; i < numTimePositions; ++i)
                positionTotal += positionWeights[i];

            if (positionTotal == 0)
                return false;    // nothing left that does not overlap: the slot falls away (D-40)

            auto& slot = recipe.slots[slotIndex];
            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 0);
                slot.mode = static_cast<std::uint8_t> (dist::weightedChoice (rng, modeWeights, numTimeModes));
            }
            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 1);
                slot.position = static_cast<std::uint8_t> (dist::weightedChoice (rng, positionWeights, numTimePositions));
            }

            return true;
        };

        /** Everything that does not influence how long the slot lasts. `available48` is the slot duration
            in 1/48 notes. */
        const auto drawRemainder = [&] (int slotIndex, std::uint32_t available48)
        {
            const auto base = purpose::slotBase + static_cast<std::uint32_t> (slotIndex) * 16;
            auto& slot = recipe.slots[slotIndex];
            const auto slotMode = static_cast<TimeMode> (slot.mode);
            const auto lengthCount = timeLengthCount (slotMode);

            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 2);

                // Repeat, Stutter and Scratch loop inside the slot: a grain longer than the slot would
                // never come round, so only lengths that fit are offered (D-52). Reverse, HalfSpeed and
                // TapeStop read through the buffer once instead, and hearing part of a longer segment is
                // exactly what they are meant to do, so they keep the full list.
                const bool mustFit = slotMode == TimeMode::repeat
                                  || slotMode == TimeMode::stutter
                                  || slotMode == TimeMode::scratch;

                std::uint32_t lengthWeights[4] = {};
                std::uint32_t total = 0;

                for (int i = 0; i < lengthCount; ++i)
                {
                    lengthWeights[i] = (! mustFit || timeLength48 (slotMode, i) <= available48) ? 1u : 0u;
                    total += lengthWeights[i];
                }

                // The shortest looping length is a 1/16, which fits the shortest possible slot, so total
                // is never zero for the modes that need it.
                slot.length = total == 0
                                ? 0
                                : static_cast<std::uint8_t> (dist::weightedChoice (rng, lengthWeights, static_cast<std::uint32_t> (lengthCount)));
            }
            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 3);
                slot.every = static_cast<std::uint8_t> (dist::weightedChoice (rng, everyWeightsFor, 3));
            }
            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 4);
                slot.speed = static_cast<std::uint16_t> (dist::drawIndex (rng, rangedSteps, dist::Shape::centred));
            }
            {
                auto rng = rngFor (seed, info (ModuleId::time).id, base + 5);
                slot.smooth = static_cast<std::uint16_t> (dist::drawIndex (rng, rangedSteps, dist::Shape::centred));
            }
        };

        drawModeAndPosition (0, positionWeightsFor);
        recipe.slotCount = 1;

        if (maxSlots > 1)
        {
            auto rng = rngFor (seed, info (ModuleId::time).id, purpose::slotCount);

            if (dist::drawBool (rng, secondChance))
            {
                // Only positions after the first slot remain, which makes overlap impossible by
                // construction rather than by rejection (D-40).
                std::uint32_t remaining[numTimePositions] = {};

                for (int i = 0; i < numTimePositions; ++i)
                    remaining[i] = i > recipe.slots[0].position ? positionWeightsFor[i] : 0u;

                if (drawModeAndPosition (1, remaining))
                    recipe.slotCount = 2;
            }
        }

        // Beat 5.0 is the end of a 4/4 bar; one beat is 12 units of 1/48 of a whole note.
        constexpr double barEndBeat = 5.0;

        const auto durationOf = [&] (int slotIndex)
        {
            const auto from = timePositions[recipe.slots[slotIndex].position];
            const auto to = (slotIndex + 1 < recipe.slotCount)
                                ? timePositions[recipe.slots[slotIndex + 1].position]
                                : barEndBeat;

            return static_cast<std::uint32_t> (std::lround ((to - from) * 12.0));
        };

        for (int i = 0; i < recipe.slotCount; ++i)
            drawRemainder (i, durationOf (i));
    }

    // --- 3. Module selection (DESIGN.md 7.2) ----------------------------------------------------------
    {
        // The count comes first and is kept exactly (D-145): the machine shows one reel per module, and a
        // spin that came up one short would lose a reel. It replaces both the target count of D-49 and the
        // budget of D-05 - what keeps a long chain clear is `applyCrowding`, not a cost.
        const auto target = reelCountOf (seed);

        const auto* weights = weightsFor (mode);

        // Which chain idea this seed plays (D-143). Drawn once; the slots are filled below.
        const auto archetypes = archetypesFor (mode);
        Archetype archetype {};
        {
            auto rng = rngFor (seed, globalId, purpose::archetype);
            archetype = archetypes.items[rng.nextBelow (static_cast<std::uint32_t> (archetypes.count))];
        }

        // A chain shorter than the idea drops slots from it, the room at the end last of all.
        if (archetype.count > target)
        {
            auto rng = rngFor (seed, globalId, purpose::archetypeCut);

            while (archetype.count > target)
            {
                const auto choices = archetype.count == 2 ? 2 : archetype.count - 1;
                const auto gone = static_cast<int> (rng.nextBelow (static_cast<std::uint32_t> (choices)));

                for (int i = gone; i + 1 < archetype.count; ++i)
                    archetype.slots[i] = archetype.slots[i + 1];

                --archetype.count;
            }
        }

        bool classTaken[static_cast<int> (ModuleClass::none)] = {};
        int active = 0;

        const auto costOf = [&] (ModuleId m)
        {
            return m == ModuleId::time ? timeCost (recipe) : info (m).cost;
        };

        const auto take = [&] (ModuleId m)
        {
            recipe.modules[static_cast<int> (m)].active = true;
            const auto moduleClass = info (m).moduleClass;

            // Raum is the documented exception: Delay and Reverb may both be active (DESIGN.md 7.3). Farbe is
            // the second: the four colour modules are four kinds of colour, not rivals (D-142).
            if (! classAllowsSeveral (moduleClass))
                classTaken[static_cast<int> (moduleClass)] = true;

            ++active;
            recipe.budgetUsed += costOf (m);
        };

        // A lock the user set by hand. An added module is handled apart, below.
        const auto lockedByHand = [&locks] (int i)
        {
            return locks.locked[i] && ! locks.added[i] && ! locks.removed[i];
        };

        // At most two colour modules from the seed (D-143): every one of them takes level and shape, and
        // three or four on top of each other left chains the autogain could not bring back. Locked or
        // added ones are the user's and do not count against it.
        //
        // A long chain in Dirty and Chaos may have a third (D-147): they are the strongest modules there are.
        // Not in Rhythmic, where gate, time and grain already cut the same sound three times.
        const auto maxColourModules = (mode == Mode::dirty || mode == Mode::chaos) && target >= 5 ? 3 : 2;

        const auto colourCount = [&]
        {
            int n = 0;

            for (int i = 0; i < numEffectModules; ++i)
                if (recipe.modules[i].active && info (static_cast<ModuleId> (i)).moduleClass == ModuleClass::farbe)
                    ++n;

            return n;
        };

        const auto select = [&] (bool pinLocks)
        {
            for (int i = 0; i < numEffectModules; ++i)
                recipe.modules[i].active = false;

            std::fill (std::begin (classTaken), std::end (classTaken), false);
            active = 0;
            recipe.budgetUsed = 0;

            // Locked modules placed first take reels like any other (DESIGN.md 10.2).
            if (pinLocks)
                for (int i = 0; i < numEffectModules; ++i)
                    if (lockedByHand (i))
                        take (static_cast<ModuleId> (i));

            const auto isFree = [&] (int i)
            {
                const auto moduleClass = info (static_cast<ModuleId> (i)).moduleClass;

                return ! recipe.modules[i].active
                    && (classAllowsSeveral (moduleClass) || ! classTaken[static_cast<int> (moduleClass)])
                    && (moduleClass != ModuleClass::farbe || colourCount() < maxColourModules);
            };

            for (int s = 0; s < archetype.count && active < target; ++s)
            {
                const auto mask = archetype.slots[s];
                bool filled = false;

                // A slot a locked module already fills stays as it is.
                for (int i = 0; i < numEffectModules; ++i)
                    if ((mask & (1u << i)) != 0 && recipe.modules[i].active)
                        filled = true;

                if (filled)
                    continue;

                std::uint32_t candidates[numEffectModules] = {};
                std::uint32_t total = 0, eligible = 0;

                for (int i = 0; i < numEffectModules; ++i)
                {
                    if ((mask & (1u << i)) == 0 || ! isFree (i))
                        continue;

                    candidates[i] = weights[i];
                    total += weights[i];
                    ++eligible;
                }

                if (eligible == 0)
                    continue;    // taken: one of the extra reels below fills in

                // A mode that never weights any of the slot's modules still gets one of them, evenly.
                if (total == 0)
                    for (int i = 0; i < numEffectModules; ++i)
                        if (candidates[i] == 0 && (mask & (1u << i)) != 0 && isFree (i))
                            candidates[i] = 1;

                auto rng = rngFor (seed, globalId, purpose::archetypeSlot + static_cast<std::uint32_t> (s));
                take (static_cast<ModuleId> (dist::weightedChoice (rng, candidates, numEffectModules)));
            }

            // The reels beyond the idea: whatever the mode likes and the rules still allow. The rules leave
            // eleven modules, so only a hand full of locks can use them up; then any free module will do,
            // because the count is what the user sees.
            for (int extra = 0; active < target; ++extra)
            {
                std::uint32_t candidates[numEffectModules] = {};
                std::uint32_t total = 0;

                for (int i = 0; i < numEffectModules; ++i)
                    if (isFree (i))
                        total += (candidates[i] = weights[i]);

                if (total == 0)
                    for (int i = 0; i < numEffectModules; ++i)
                        candidates[i] = recipe.modules[i].active ? 0u : 1u + weights[i];

                auto rng = rngFor (seed, globalId, purpose::extraReel + static_cast<std::uint32_t> (extra));
                take (static_cast<ModuleId> (dist::weightedChoice (rng, candidates, numEffectModules)));
            }
        };

        // **A lock only changes the selection when it has to** (D-134). The selection runs as if nothing
        // were locked; only when that leaves a locked module out - which is what happens after a shuffle -
        // does it run again with the locks placed first. Locking a module that is already in the chain then
        // changes nothing about the rest, where placing it first could push out a module its cost no longer
        // left room for. Seeds without locks take exactly the path they always took (golden files).
        select (false);

        auto honoured = true;

        for (int i = 0; i < numEffectModules; ++i)
            if (lockedByHand (i) && ! recipe.isActive (static_cast<ModuleId> (i)))
                honoured = false;

        if (! honoured)
            select (true);

        // **A removed module leaves its slot empty** (D-144). It is taken out after the selection and not kept
        // from being drawn: excluded there, its slot drew a replacement and the freed budget could change
        // the slots after it, so taking one module out put another in.
        for (int i = 0; i < numEffectModules; ++i)
            if (locks.removed[i] && recipe.modules[i].active)
            {
                recipe.modules[i].active = false;
                recipe.budgetUsed -= costOf (static_cast<ModuleId> (i));
            }

        // Modules added by hand are not part of the selection at all: they join at the very end (see there).

        recipe.modules[static_cast<int> (ModuleId::glue)].active = true;   // always on, costs nothing

        // An added Time keeps the slots the seed drew for it; they are only played once it joins.
        if (! recipe.isActive (ModuleId::time) && ! locks.added[static_cast<int> (ModuleId::time)])
            recipe.slotCount = 0;
    }

    // --- 4. Parameters, with the 7.4 exclusions acting as filters while drawing ------------------------
    const bool slowRatesOnly = recipe.isActive (ModuleId::time)
                            && [&]
                               {
                                   for (int i = 0; i < recipe.slotCount; ++i)
                                   {
                                       const auto m = static_cast<TimeMode> (recipe.slots[i].mode);

                                       if (m == TimeMode::tapeStop || m == TimeMode::scratch)
                                           return true;
                                   }

                                   return false;
                               }();

    std::uint32_t slowRateWeights[numRates] = {};
    restrictedRateWeights (slowRateWeights);

    for (int moduleIndex = 0; moduleIndex < numModules; ++moduleIndex)
    {
        const auto m = static_cast<ModuleId> (moduleIndex);

        if (! recipe.isActive (m))
            continue;

        const auto table = paramTable (m);
        auto& target = recipe.modules[moduleIndex];

        for (int p = 0; p < table.count; ++p)
        {
            const auto& spec = table.specs[p];
            auto rng = rngFor (seed, info (m).id, purpose::paramBase + static_cast<std::uint32_t> (p));

            if (spec.kind == ParamKind::choice)
            {
                const auto* weights = spec.weights;
                std::uint32_t intersected[numRates] = {};

                if (p == rateParamIndex (m) && slowRatesOnly)
                {
                    // Intersect, never replace: the module's own restriction still applies.
                    for (int i = 0; i < numGeneratorRates; ++i)
                        intersected[i] = slowRateWeights[i] > 0 ? spec.weights[i] : 0u;

                    weights = intersected;
                }

                target.params[p] = static_cast<std::uint16_t> (
                    dist::weightedChoice (rng, weights, spec.steps));
            }
            else
            {
                target.params[p] = static_cast<std::uint16_t> (dist::drawIndex (rng, spec.steps, spec.shape));
            }
        }

        // In Subtle the filter stands still one time in three (DESIGN.md 5.2 Filter, D-147).
        if (m == ModuleId::filter)
        {
            auto rng = rngFor (seed, info (m).id, purpose::sweepIsZero);

            if (mode == Mode::subtle && dist::drawBool (rng, 35))
                target.params[3] = 0;
        }

        drawColourSpecifics (recipe, seed, m, 0);
        applySweetSpots (recipe, m);
        applyCrowding (recipe, m);
    }

    // --- 5. Rate relatedness (DESIGN.md 7.5, D-38) ----------------------------------------------------
    if (mode != Mode::chaos)
    {
        // **Every module with a shaper takes part, in module-table order** (D-127). Until version 4 the
        // list was Gate, Filter and Space, and the Filter counted only while it actually swept (D-13).
        // That exception is gone with it: since every active module has a curve that is waiting to be
        // turned up, the relation has to hold for the depth the user reaches for *later*, not only for
        // the one the seed happened to roll. A rate that becomes audible at the turn of a knob and is
        // unrelated to everything else would be the same fault the rule exists to prevent.
        // Space first (D-143): it only allows the three slow rates, so when it was not the base its own
        // correction below could add a third rate - rare while Space was rare, common once the archetypes
        // put it in many chains. As the base it never needs correcting.
        const ModuleId shapers[] =
        {
            ModuleId::space, ModuleId::gate, ModuleId::filter, ModuleId::character, ModuleId::distortion,
            ModuleId::noise, ModuleId::modulation, ModuleId::delay,
            ModuleId::reverb, ModuleId::pitch,
            ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion
        };

        // **At most two rates in a recipe** (D-127, replacing the 70/15/15 of D-38). The base is the
        // first shaper's; the deviation is drawn **once for the whole recipe** rather than once per
        // shaper, and every later shaper picks one of those two. With three shapers the old rule already
        // gave two rates most of the time; with eleven it gave three or four, which is not a groove.
        int firstRate = -1;
        int deviation = -1;

        for (auto m : shapers)
        {
            if (! recipe.isActive (m))
                continue;

            const auto rateIndex = rateParamIndex (m);

            if (rateIndex < 0)
                continue;

            if (firstRate < 0)
            {
                firstRate = recipe.param (m, rateIndex);

                auto pick = rngFor (seed, globalId, purpose::rateDeviation);
                deviation = dist::drawBool (pick, 50) ? relatedRate (firstRate, 1, 2)   // twice as fast
                                                      : relatedRate (firstRate, 2, 1);  // half as fast
                continue;
            }

            // Each further shaper relates to the first, never to the one before it (D-38 keeps this half).
            auto rng = rngFor (seed, info (m).id, purpose::rateRelation);
            const int derived = rng.nextBelow (100) < 70 ? firstRate : deviation;

            recipe.modules[static_cast<int> (m)].params[rateIndex] = static_cast<std::uint16_t> (derived);
        }

        // A derived rate must still respect the limits that applied when drawing: Space allows only the
        // three slow rates (F-7), and TapeStop or Scratch forbid anything shorter than 1/8.
        if (recipe.isActive (ModuleId::space))
        {
            const auto rateIndex = rateParamIndex (ModuleId::space);
            recipe.modules[static_cast<int> (ModuleId::space)].params[rateIndex] =
                static_cast<std::uint16_t> (nearestAllowedRate (recipe.param (ModuleId::space, rateIndex),
                                                                spaceRateWeights));
        }

        if (slowRatesOnly)
            for (auto m : shapers)
                if (recipe.isActive (m) && rateParamIndex (m) >= 0)
                {
                    const auto rateIndex = rateParamIndex (m);
                    const auto rate = recipe.param (m, rateIndex);

                    if (ratePeriod48[rate] < ratePeriod48[1])
                        recipe.modules[static_cast<int> (m)].params[rateIndex] = 1;    // 1/8
                }
    }

    // --- 6. Couplings from DESIGN.md 7.4 --------------------------------------------------------------
    {
        const auto scaleParam = [&] (ModuleId m, int index, double factor)
        {
            if (index >= 0 && recipe.isActive (m))
                recipe.modules[static_cast<int> (m)].params[index] =
                    scaleIndex (recipe.param (m, index), factor);
        };

        // Only Subtle holds these back; the other modes are meant to be strong (D-147).
        if (mode == Mode::subtle && recipe.isActive (ModuleId::time) && recipe.isActive (ModuleId::gate))
            scaleParam (ModuleId::gate, 2, 0.6);

        if (recipe.isActive (ModuleId::delay) && recipe.isActive (ModuleId::reverb)
            && mode == Mode::subtle && paramValue (recipe, ModuleId::delay, 1) > 0.35)
            scaleParam (ModuleId::reverb, 5, 0.7);

        // A deep RampDown gate leaves holes the delay may fill: the same index now maps to a wider range,
        // which is the linear rescale D-12 describes.
        if (recipe.isActive (ModuleId::gate) && recipe.isActive (ModuleId::delay)
            && recipe.param (ModuleId::gate, 0) == 0
            && normalised (recipe, ModuleId::gate, 2) > (0.60 - 0.35) / (0.85 - 0.35))
            recipe.delayMixExtended = true;

        if (recipe.isActive (ModuleId::noise) && recipe.isActive (ModuleId::reverb))
        {
            // Minus 4 dB over a 16 dB range is a quarter of the range.
            const auto steps = static_cast<int> (rangedSteps - 1) * 4 / 16;
            recipe.modules[static_cast<int> (ModuleId::noise)].params[1] =
                offsetIndex (recipe.param (ModuleId::noise, 1), -steps);
        }

        if (mode == Mode::subtle && recipe.isActive (ModuleId::distortion) && recipe.isActive (ModuleId::gate))
            scaleParam (ModuleId::distortion, 7, 0.75);

        // Delay and Reverb share a wet budget (DESIGN.md 7.3, D-12).
        if (recipe.isActive (ModuleId::delay) && recipe.isActive (ModuleId::reverb))
        {
            const auto delayMix = paramValue (recipe, ModuleId::delay, 5);
            const auto reverbMix = paramValue (recipe, ModuleId::reverb, 5);
            const auto total = delayMix + reverbMix;

            if (total > wetBudgetOf (mode))
            {
                const auto factor = wetBudgetOf (mode) / total;
                scaleParam (ModuleId::delay, 5, factor);
                scaleParam (ModuleId::reverb, 5, factor);
            }
        }
    }

    // --- 7. Chain order (DESIGN.md 8, D-26, D-42) -----------------------------------------------------
    {
        std::uint8_t active[numModules] = {};
        int activeCount = 0;

        for (int i = 0; i < numEffectModules; ++i)
            if (recipe.modules[i].active)
                active[activeCount++] = static_cast<std::uint8_t> (i);

        auto rng = rngFor (seed, globalId, purpose::order);

        // Step 1 and 2 of DESIGN.md 8 (D-113): the locked go to their remembered slot, the rest fill the
        // gaps in shuffled order. Step 3 - the precedence rules - runs below and may move a locked module
        // again, because a rule that serves the sound outranks a click that only means "leave this".
        {
            std::uint8_t placed[numModules];
            bool taken[numModules] = {};

            for (auto& entry : placed)
                entry = 0xff;

            for (int i = 0; i < activeCount; ++i)
            {
                const auto m = active[i];

                if (! locks.locked[m])
                    continue;

                // No remembered slot means "where it is now". One past the end is appended before Glue,
                // which is what D-26 asks for.
                auto want = locks.position[m] < 0 ? i : locks.position[m];
                want = std::min (std::max (want, 0), activeCount - 1);

                // Two locks on the same slot: the second takes the next free one rather than displacing
                // the first. Neither is more entitled than the other, so first come wins.
                while (taken[want])
                    want = (want + 1) % activeCount;

                placed[want] = m;
                taken[want] = true;
            }

            std::uint8_t rest[numModules];
            int restCount = 0;

            for (int i = 0; i < activeCount; ++i)
                if (! locks.locked[active[i]])
                    rest[restCount++] = active[i];

            // Fisher-Yates over the unlocked. With nothing locked this draws exactly what the previous
            // version drew, so the golden recipes do not move.
            for (int i = restCount - 1; i > 0; --i)
            {
                const auto j = static_cast<int> (rng.nextBelow (static_cast<std::uint32_t> (i + 1)));
                std::swap (rest[i], rest[j]);
            }

            // Then into the order a chain is built in by ear (D-143): what cuts or chops first, dirt, then
            // spectrum, movement, and time and space last. The shuffle above only breaks ties inside a
            // stage. Chaos may trade one pair of neighbours, never the room at the end.
            std::stable_sort (rest, rest + restCount,
                              [] (std::uint8_t a, std::uint8_t b) { return stageOf (a) < stageOf (b); });

            if (mode == Mode::chaos && restCount > 2)
            {
                auto swapRng = rngFor (seed, globalId, purpose::chaosSwap);

                if (dist::drawBool (swapRng, 50))
                {
                    const auto k = static_cast<int> (swapRng.nextBelow (static_cast<std::uint32_t> (restCount - 1)));

                    if (stageOf (rest[k + 1]) < 4)
                        std::swap (rest[k], rest[k + 1]);
                }
            }

            int next = 0;

            for (int i = 0; i < activeCount; ++i)
                if (! taken[i])
                    placed[i] = rest[next++];

            for (int i = 0; i < activeCount; ++i)
                active[i] = placed[i];
        }

        const auto positionOf = [&] (ModuleId m)
        {
            for (int i = 0; i < activeCount; ++i)
                if (active[i] == static_cast<std::uint8_t> (m))
                    return i;

            return -1;
        };

        // The rules win over a lock (D-113, which reverses D-42). A lock asks for a position; a rule like
        // "Time before the room" exists because the result usually sounds bad otherwise, and it is not for
        // a click that means "leave this" to switch it off. Deliberately moving a module is the other
        // gesture and it is a position override, which does outrank the rules.
        const auto orderBefore = [&] (ModuleId first, ModuleId second)
        {
            const auto a = positionOf (first);
            const auto b = positionOf (second);

            if (a < 0 || b < 0 || a < b)
                return;

            std::swap (active[a], active[b]);
        };

        {
            auto flagRng = rngFor (seed, globalId, purpose::distPreFilter);
            recipe.distPreFilter = dist::drawBool (flagRng, 50);
        }
        {
            auto flagRng = rngFor (seed, globalId, purpose::delayPreReverb);
            recipe.delayPreReverb = dist::drawBool (flagRng, 60);
        }

        // Collect every precedence rule first, then satisfy them all together. Applying them one after
        // another let a later swap undo an earlier one: with distPreFilter off, swapping Filter and
        // Distortion could move Distortion back behind Noise and break rule 3a (F-6).
        std::pair<ModuleId, ModuleId> constraints[16];
        int numConstraints = 0;

        if (mode != Mode::chaos)
        {
            constraints[numConstraints++] = { ModuleId::time, ModuleId::delay };
            constraints[numConstraints++] = { ModuleId::time, ModuleId::reverb };

            // Adding noise and then distorting it makes it far louder and harsher than its level
            // suggests, so noise comes after both saturation stages (F-6).
            constraints[numConstraints++] = { ModuleId::distortion, ModuleId::noise };
            constraints[numConstraints++] = { ModuleId::character, ModuleId::noise };

            // The colours in their musical order (D-142): grains and spectra take the plain sound first,
            // lo-fi and drive come in the middle, motion, space and pump last.
            constraints[numConstraints++] = { ModuleId::grain, ModuleId::lofi };
            constraints[numConstraints++] = { ModuleId::grain, ModuleId::motion };
            constraints[numConstraints++] = { ModuleId::lofi, ModuleId::motion };
        }

        constraints[numConstraints++] = recipe.distPreFilter
                                            ? std::pair { ModuleId::distortion, ModuleId::filter }
                                            : std::pair { ModuleId::filter, ModuleId::distortion };

        // Pitch shifting distorted material sounds worse than the other way round, so Pitch comes **before
        // Distortion** - that is the half that matters and it holds whichever way the filter went.
        constraints[numConstraints++] = { ModuleId::pitch, ModuleId::distortion };

        // "After the filter" is the preference, and it is only compatible with the other two when the
        // filter itself comes first. With `distPreFilter` set, Distortion precedes Filter and Pitch
        // precedes Distortion, so Pitch precedes Filter too - asking for the opposite would close the graph
        // into a cycle and the pairwise fixing would never converge.
        if (! recipe.distPreFilter)
            constraints[numConstraints++] = { ModuleId::filter, ModuleId::pitch };

        constraints[numConstraints++] = recipe.delayPreReverb
                                            ? std::pair { ModuleId::delay, ModuleId::reverb }
                                            : std::pair { ModuleId::reverb, ModuleId::delay };

        // The constraints form a directed acyclic graph, so repeated pairwise fixing converges. The bound
        // is a safety net, not the expected number of passes.
        for (int pass = 0; pass < numModules * numModules; ++pass)
        {
            bool changed = false;

            for (int c = 0; c < numConstraints; ++c)
            {
                const auto before = positionOf (constraints[c].second);
                orderBefore (constraints[c].first, constraints[c].second);

                if (positionOf (constraints[c].second) != before)
                    changed = true;
            }

            if (! changed)
                break;
        }

        for (int i = 0; i < activeCount; ++i)
            recipe.order[i] = active[i];

        // Glue is last, always. A lock on its position is ignored (D-42).
        recipe.order[activeCount] = static_cast<std::uint8_t> (ModuleId::glue);
        recipe.orderLength = static_cast<std::uint8_t> (activeCount + 1);
    }

    // --- 8. Perceptual damping (DESIGN.md 7.7, D-11, D-45) --------------------------------------------
    {
        const auto chainPosition = [&] (ModuleId m)
        {
            for (int i = 0; i < recipe.orderLength; ++i)
                if (recipe.order[i] == static_cast<std::uint8_t> (m))
                    return i;

            return -1;
        };

        const std::pair<ModuleId, ModuleId> pairs[] =
        {
            { ModuleId::delay, ModuleId::modulation },
            { ModuleId::space, ModuleId::modulation },
            { ModuleId::noise, ModuleId::distortion }    // possible only since Noise left the Dreck class
        };

        for (const auto& [first, second] : pairs)
        {
            if (! recipe.isActive (first) || ! recipe.isActive (second))
                continue;

            // The later module in the chain is the one that gets out of the way.
            const auto later = chainPosition (first) > chainPosition (second) ? first : second;

            if (later == ModuleId::noise)
            {
                // No mix control, so its level drops by 3 dB instead (D-11).
                const auto steps = static_cast<int> (rangedSteps - 1) * 3 / 16;
                recipe.modules[static_cast<int> (later)].params[1] =
                    offsetIndex (recipe.param (later, 1), -steps);
            }
            else
            {
                const auto mix = mixParamIndex (later);

                if (mix >= 0)
                    recipe.modules[static_cast<int> (later)].params[mix] =
                        scaleIndex (recipe.param (later, mix), mode == Mode::subtle ? 0.7 : 0.85);
            }
        }
    }

    // --- 9. Contrast rule, the last word (DESIGN.md 7.6, D-36, D-37) ----------------------------------
    {
        int nonGlueActive = 0;

        for (int i = 0; i < numEffectModules; ++i)
            if (recipe.modules[i].active)
                ++nonGlueActive;

        // One quiet module next to the loud ones is Subtle's rule (D-147). In the other modes it took the
        // strength out of a module that had just been drawn strong.
        if (nonGlueActive < 2 || mode != Mode::subtle)
        {
            recipe.contrastSkipped = true;
        }
        else
        {
            bool satisfied = false;

            for (int i = 0; i < numEffectModules && ! satisfied; ++i)
                if (recipe.modules[i].active && intensityOf (recipe, static_cast<ModuleId> (i)) < 0.40)
                    satisfied = true;

            if (! satisfied)
            {
                int quietest = -1;
                double lowest = 2.0;

                for (int i = 0; i < numEffectModules; ++i)
                {
                    const auto m = static_cast<ModuleId> (i);

                    if (! recipe.modules[i].active || ! canReachContrastTarget (recipe, m))
                        continue;

                    const auto intensity = intensityOf (recipe, m);

                    if (intensity < lowest)
                    {
                        lowest = intensity;
                        quietest = i;
                    }
                }

                const auto floor = quietest < 0 ? 1.0
                                                : contrastFloorOf (recipe, static_cast<ModuleId> (quietest));

                if (quietest < 0 || lowest <= floor)
                {
                    recipe.contrastSkipped = true;
                }
                else
                {
                    // Above its floor the intensity is linear in the scalable indices, so one factor on
                    // them lands exactly on the target. The floor is zero for every module except the
                    // filter, whose cutoff term cannot be scaled (D-51).
                    const auto factor = (0.35 - floor) / (lowest - floor);
                    const auto m = static_cast<ModuleId> (quietest);
                    auto& target = recipe.modules[quietest];

                    const auto characteristic = characteristicParamIndex (m);

                    if (characteristic >= 0)
                        target.params[characteristic] = scaleIndex (target.params[characteristic], factor);

                    if (m == ModuleId::filter)
                        target.params[2] = scaleIndex (target.params[2], factor);
                    else if (m != ModuleId::noise)
                    {
                        const auto mix = mixParamIndex (m);

                        if (mix >= 0)
                            target.params[mix] = scaleIndex (target.params[mix], factor);
                    }
                }
            }
        }
    }

    // --- 10. Modules added by hand (DESIGN.md 10.3, 10.5, D-111, D-134) ---------------------------------
    //
    // **The seed's chain plus the additions, and nothing else moves.** Until D-134 an added module was placed
    // before the selection; its cost and class then pushed out a module the seed had drawn, and the passes
    // above coupled it into the values of the others - the listening test saw "add" remove a module. Now the
    // chain above is exactly what the seed draws without the additions, and each addition joins afterwards
    // through `drawModule`: its sub-seed values, with the couplings applied to it alone (variant c). It may
    // exceed the mode's limit, its budget and the one-per-class rule, as the user asked (10.3).
    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto m = static_cast<ModuleId> (i);

        if (! locks.added[i] || locks.removed[i] || recipe.isActive (m))
            continue;

        drawModule (recipe, seed, m);
        recipe.budgetUsed += m == ModuleId::time ? timeCost (recipe) : info (m).cost;

        // Where it goes: the slot it held before (a shuffle keeps it there), else before Glue - then moved
        // just far enough to honour the precedence rules from 7 that name it. Only the added module moves.
        const auto mustPrecede = [&] (ModuleId a, ModuleId b)
        {
            if (mode != Mode::chaos
                && ((a == ModuleId::time && (b == ModuleId::delay || b == ModuleId::reverb))
                    || ((a == ModuleId::distortion || a == ModuleId::character) && b == ModuleId::noise)))
                return true;

            if (recipe.distPreFilter ? (a == ModuleId::distortion && b == ModuleId::filter)
                                     : (a == ModuleId::filter && b == ModuleId::distortion))
                return true;

            if (a == ModuleId::pitch && b == ModuleId::distortion)
                return true;

            if (! recipe.distPreFilter && a == ModuleId::filter && b == ModuleId::pitch)
                return true;

            return recipe.delayPreReverb ? (a == ModuleId::delay && b == ModuleId::reverb)
                                         : (a == ModuleId::reverb && b == ModuleId::delay);
        };

        const auto effects = recipe.orderLength - 1;   // without Glue, which stays last
        auto low = 0, high = effects;

        for (int k = 0; k < effects; ++k)
        {
            const auto other = static_cast<ModuleId> (recipe.order[k]);

            if (mustPrecede (other, m))
                low = std::max (low, k + 1);

            if (mustPrecede (m, other))
                high = std::min (high, k);
        }

        auto at = locks.position[i] >= 0 ? std::min (locks.position[i], effects) : effects;
        at = std::max (low, std::min (at, std::max (low, high)));

        for (int k = recipe.orderLength; k > at; --k)
            recipe.order[k] = recipe.order[k - 1];

        recipe.order[at] = static_cast<std::uint8_t> (m);
        recipe.orderLength = static_cast<std::uint8_t> (recipe.orderLength + 1);
    }

    return recipe;
}


void RecipeGenerator::drawModule (Recipe& recipe, std::uint32_t seed, ModuleId module, int reroll)
{
    const auto index = static_cast<int> (module);
    const auto table = paramTable (module);

    recipe.modules[index].active = true;

    if (table.specs == nullptr)
        return;                       // Glue has no parameters; Time's slots are drawn with the recipe

    // The same rate restriction the generator applies: it depends only on Time's slots, which are already
    // in the recipe, so it can be reproduced exactly rather than approximated (D-111).
    const auto slowRatesOnly = recipe.isActive (ModuleId::time)
                            && [&]
                               {
                                   for (int i = 0; i < recipe.slotCount; ++i)
                                   {
                                       const auto m = static_cast<TimeMode> (recipe.slots[i].mode);

                                       if (m == TimeMode::tapeStop || m == TimeMode::scratch)
                                           return true;
                                   }

                                   return false;
                               }();

    std::uint32_t slowRateWeights[numRates] = {};
    restrictedRateWeights (slowRateWeights);

    auto& target = recipe.modules[index];

    for (int p = 0; p < table.count; ++p)
    {
        const auto& spec = table.specs[p];
        auto rng = rngFor (seed, info (module).id,
                           purpose::paramBase
                               + static_cast<std::uint32_t> (reroll) * rerollStride
                               + static_cast<std::uint32_t> (p));

        if (spec.kind == ParamKind::choice)
        {
            const auto* weights = spec.weights;
            std::uint32_t intersected[numRates] = {};

            if (p == rateParamIndex (module) && slowRatesOnly)
            {
                for (int i = 0; i < numGeneratorRates; ++i)
                    intersected[i] = slowRateWeights[i] > 0 ? spec.weights[i] : 0u;

                weights = intersected;
            }

            target.params[p] = static_cast<std::uint16_t> (dist::weightedChoice (rng, weights, spec.steps));
        }
        else
        {
            target.params[p] = static_cast<std::uint16_t> (dist::drawIndex (rng, spec.steps, spec.shape));
        }
    }

    drawColourSpecifics (recipe, seed, module, reroll);
    applySweetSpots (recipe, module);
    applyCrowding (recipe, module);

    // The couplings, applied to this module and to nothing else (DESIGN.md 10.5). Each is the same rule the
    // generator runs, read from the side of the module being added.
    const auto scaleOwn = [&] (int p, double factor)
    {
        if (p >= 0)
            target.params[p] = scaleIndex (recipe.param (module, p), factor);
    };

    const auto subtle = recipe.mode == Mode::subtle;

    if (subtle && module == ModuleId::gate && recipe.isActive (ModuleId::time))
        scaleOwn (2, 0.6);

    if (subtle && module == ModuleId::reverb && recipe.isActive (ModuleId::delay)
        && paramValue (recipe, ModuleId::delay, 1) > 0.35)
        scaleOwn (5, 0.7);

    if (module == ModuleId::noise && recipe.isActive (ModuleId::reverb))
    {
        const auto steps = static_cast<int> (rangedSteps - 1) * 4 / 16;
        target.params[1] = offsetIndex (recipe.param (module, 1), -steps);
    }

    if (subtle && module == ModuleId::distortion && recipe.isActive (ModuleId::gate))
        scaleOwn (7, 0.75);

    // The shared wet budget is the one mutual coupling. Variant c scales only the newcomer: the module that
    // was already there keeps what it had, which is the whole point of not rewriting the rest.
    if ((module == ModuleId::delay && recipe.isActive (ModuleId::reverb))
        || (module == ModuleId::reverb && recipe.isActive (ModuleId::delay)))
    {
        const auto total = paramValue (recipe, ModuleId::delay, 5) + paramValue (recipe, ModuleId::reverb, 5);

        if (total > wetBudgetOf (recipe.mode))
            scaleOwn (5, wetBudgetOf (recipe.mode) / total);
    }
}

} // namespace shufflefx
