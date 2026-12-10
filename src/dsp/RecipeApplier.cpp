#include "dsp/RecipeApplier.h"

#include <cmath>

namespace shufflefx
{

namespace
{

using NeutralKind = RecipeApplier::NeutralKind;
using NeutralRule = RecipeApplier::NeutralRule;

NeutralRule scaled (double neutral, bool logarithmic = false, bool decibels = false)
{
    return { NeutralKind::scaled, neutral, logarithmic, decibels };
}

NeutralRule unchanged() { return { NeutralKind::unchanged, 0.0, false, false }; }
NeutralRule inert()     { return { NeutralKind::inertAtNeutral, 0.0, false, false }; }

/** Interpolates a value towards its neutral, in the space the parameter lives in. */
double towardsNeutral (double value, const NeutralRule& rule, double amount)
{
    if (rule.kind != NeutralKind::scaled)
        return value;

    const auto t = juce::jlimit (0.0, 1.0, amount);

    if (rule.decibels)
    {
        // Level towards silence: linear in dB, so halving Amount really halves the perceived level.
        return RecipeApplier::noiseFloorDb + t * (value - RecipeApplier::noiseFloorDb);
    }

    if (rule.logarithmic)
    {
        // Cutoff towards 20 kHz or 20 Hz: an octave is an octave, whichever end we start from (D-34).
        const auto safeValue = juce::jmax (1.0e-6, value);
        const auto safeNeutral = juce::jmax (1.0e-6, rule.neutralValue);
        return std::exp (std::log (safeNeutral) + t * (std::log (safeValue) - std::log (safeNeutral)));
    }

    return rule.neutralValue + t * (value - rule.neutralValue);
}

} // namespace

RecipeApplier::NeutralRule RecipeApplier::neutralRuleFor (ModuleId module, int paramIndex) noexcept
{
    // The three classes from D-61. Anything not named here is `unchanged`, which is the safe default: a
    // parameter that should scale but is missing from this table stays audible at Amount 0, and that shows
    // up immediately in the tests.
    //
    // **The shaper block first** (D-127), because it is the same answer for all seven modules and putting
    // it in each of their switches would be seven chances to write it differently. Depth scales to zero -
    // Amount 0 means no modulation, like every other depth here - and the other four are inert: Shape,
    // Rate and Phase are choices with no neutral value at all, and Curve only shapes a movement that
    // Depth has already taken away.
    if (const auto base = shaperBaseIndex (module); base >= 0 && paramIndex >= base)
    {
        if (paramIndex == base + static_cast<int> (ShaperParam::depth))
            return scaled (0.0);

        return inert();
    }

    switch (module)
    {
        case ModuleId::gate:
            switch (paramIndex)
            {
                case 2:  return scaled (0.0);       // Depth
                case 5:  return scaled (0.0);       // Mix
                default: return inert();            // Shape, Rate, Phase, Smooth, Curve, Duty, Steps
            }

        case ModuleId::filter:
            switch (paramIndex)
            {
                case 1:  return scaled (20000.0, true);   // Cutoff, neutral depends on the type, see below
                case 2:  return scaled (0.7);             // Resonance
                case 3:  return scaled (0.0);             // Sweep
                // BP blend: zero means the reconstructed input, which is exactly what neutral is for a
                // band-pass. This is the one thing Amount can pull on a type with no neutral cutoff (D-73).
                case filterBlendIndex: return scaled (0.0);
                default: return inert();                  // Type, Shape, Rate, Curve, Duty, Steps
            }

        case ModuleId::character:
            switch (paramIndex)
            {
                case 1:  return scaled (0.0);       // Drive in dB
                case 2:  return scaled (0.0);       // Tone: a tilt, so flat is zero, not the range middle
                case 3:  return scaled (0.0);       // Age
                case 4:  return scaled (0.0);       // Mix
                default: return inert();            // Type
            }

        case ModuleId::distortion:
            switch (paramIndex)
            {
                case 1:  return scaled (0.0);       // Drive in dB
                case 5:  return scaled (0.0);       // Tone
                case 7:  return scaled (0.0);       // Mix
                case 4:  return unchanged();        // RingMod frequency
                default: return inert();            // Type, Bits, Rate, Pre/Post
            }

        case ModuleId::noise:
            switch (paramIndex)
            {
                case 1:  return scaled (0.0, false, true);   // Level, in dB towards the floor
                case 3:  return scaled (0.0);                // Tone
                case 4:  return unchanged();                 // Density
                default: return inert();                     // Type, Follow
            }

        case ModuleId::space:
            switch (paramIndex)
            {
                // Width neutral is 100 percent, not zero. Zero would be mono, which is the strongest thing
                // this module can do rather than the weakest (D-61).
                case 2:  return scaled (1.0);
                case 3:  return scaled (0.0);       // Pan amount
                case 5:  return scaled (0.0);       // Mix
                default: return inert();            // Shape, Rate, Phase, Curve, Duty, Steps
            }

        case ModuleId::modulation:
            switch (paramIndex)
            {
                case 3:  return unchanged();        // Rate free
                case 4:  return scaled (0.0);       // Depth
                case 5:  return scaled (0.0);       // Feedback
                case 7:  return scaled (0.0);       // Mix
                default: return inert();            // Type, Sync, Rate sync, Spread
            }

        case ModuleId::delay:
            switch (paramIndex)
            {
                case 1:  return scaled (0.0);       // Feedback
                case 5:  return scaled (0.0);       // Mix
                default: return inert();            // Time, Lo cut, Hi cut, Ping pong
            }

        case ModuleId::reverb:
            switch (paramIndex)
            {
                case 1:  return unchanged();        // Size
                case 2:  return unchanged();        // Decay
                case 4:  return unchanged();        // Predelay
                case 5:  return scaled (0.0);       // Mix
                default: return inert();            // Type, Damping
            }

        case ModuleId::pitch:
            switch (paramIndex)
            {
                // Detune scales to nothing and Mix to nothing, so Amount 0 leaves the module silent and
                // unshifted. Semitones is an option index and has no neutral value - a choice never does
                // (DESIGN.md 9.1).
                case 1:  return scaled (0.0);       // Detune
                case 2:  return scaled (0.0);       // Mix
                default: return inert();            // Semitones
            }

        // The colour modules (D-142): Amount takes the effect's strength, the curve and the mix to nothing.
        // B and C are a character, not a strength - a vowel or a bit depth has no neutral value.
        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            switch (paramIndex)
            {
                case colourParam::a:     return scaled (0.0);
                case colourParam::mix:   return scaled (0.0);
                case colourParam::depth: return scaled (0.0);
                default: return inert();
            }

        case ModuleId::time:
        case ModuleId::glue:
            break;
    }

    return unchanged();
}

ModuleParams RecipeApplier::apply (const Recipe& recipe, ModuleId module, double amount)
{
    ModuleParams params;

    const auto table = paramTable (module);
    params.numValues = table.count;

    for (int i = 0; i < table.count; ++i)
    {
        const auto& spec = table.specs[i];

        if (spec.kind == ParamKind::choice)
        {
            // A choice is an index into a list; there is nothing to interpolate.
            params.values[i] = static_cast<double> (recipe.param (module, i));
            continue;
        }

        auto rule = neutralRuleFor (module, i);

        // The filter's neutral cutoff depends on its type: a low-pass opens upwards, a high-pass closes
        // downwards, and a band-pass has no neutral position at all - see D-62 and filterOutputMix.
        if (module == ModuleId::filter && i == 1)
        {
            switch (recipe.param (ModuleId::filter, 0))
            {
                case 0:  rule = scaled (20000.0, true); break;    // LP
                case 1:  rule = scaled (20.0, true);    break;    // HP
                default: rule = unchanged();            break;    // BP
            }
        }

        params.values[i] = towardsNeutral (paramValue (recipe, module, i), rule, amount);
    }

    // Mix is a real parameter of the module for reporting, and the chain does the blending (DESIGN.md 5.1).
    const auto mixIndex = [module]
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

            // Filter and Glue have no mix; Time and Noise are fixed at 100 percent, and for Time that
            // fixed value still follows Amount (D-27).
            case ModuleId::time: case ModuleId::filter: case ModuleId::noise: case ModuleId::glue:
                break;
        }

        return -1;
    }();

    if (mixIndex >= 0)
        params.mix = juce::jlimit (0.0, 1.0, params.values[mixIndex]);
    else if (module == ModuleId::time)
        params.mix = juce::jlimit (0.0, 1.0, amount);      // fixed 100 percent, scaled by Amount (D-27)
    else
        params.mix = 1.0;                                  // Filter, Noise and Glue are always fully in

    return params;
}

RecipeApplier::FilterOutputMix RecipeApplier::filterOutputMix (int filterType, double resonance,
                                                               double amount,
                                                               double resolvedBandPassBlend) noexcept
{
    // For a band-pass the blend is the strength, and it already contains Amount (see the header). For the
    // other two types Amount works through the cutoff, and the output is the pure type.
    const auto t = juce::jlimit (0.0, 1.0, filterType == 2 ? resolvedBandPassBlend : amount);
    const auto safeQ = juce::jmax (0.5, resonance);
    const auto twoR = 1.0 / safeQ;                        // 2R with R = 1/(2Q)

    // The pure type at amount 1.
    double hp = 0.0, bp = 0.0, lp = 0.0;

    switch (filterType)
    {
        case 0:  lp = 1.0; break;
        case 1:  hp = 1.0; break;
        case 3:  hp = 1.0; lp = 1.0; break;      // notch: the band taken out, everything else kept (D-135)
        default: bp = 1.0; break;
    }

    // At t = 0 the weights reconstruct the input exactly, because hp + 2R*bp + lp == x holds sample by
    // sample for any g and R. This is one filter's outputs recombined, not a second signal path, so there
    // is nothing to comb (D-62).
    if (filterType == 2)
    {
        // The band-pass crosses over with constant power rather than linearly (D-75). A linear crossfade
        // keeps only (1 - t) of a signal whose other half carries almost no broadband energy, so the level
        // collapses in the middle: -9.6 dB at t = 0.67. Both ends stay exact - cos(0) = 1, sin(pi/2) = 1.
        const auto reconstruction = std::cos (t * juce::MathConstants<double>::halfPi);
        const auto pure = std::sin (t * juce::MathConstants<double>::halfPi);

        return { reconstruction, reconstruction * twoR + pure, reconstruction };
    }

    return { (1.0 - t) * 1.0  + t * hp,
             (1.0 - t) * twoR + t * bp,
             (1.0 - t) * 1.0  + t * lp };
}

} // namespace shufflefx
