#pragma once

#include "core/Recipe.h"
#include "dsp/IEffectModule.h"

namespace shufflefx
{

/** Turns a Recipe into ModuleParams: quantised indices become values, Amount pulls them towards neutral.

    This is the only place integers become doubles (DESIGN.md 4.3, D-09), and the only place the neutral
    table from DESIGN.md 9.1 lives. Message thread; the result is handed to the chain. */
class RecipeApplier
{
public:
    /** How a parameter behaves when Amount goes to zero (D-61). Every parameter is in exactly one class. */
    enum class NeutralKind
    {
        /** Interpolates towards a neutral value. */
        scaled,
        /** Stays where it is: every time and space quantity. */
        unchanged,
        /** Has no neutral value because the thing it modifies is already neutral. */
        inertAtNeutral
    };

    struct NeutralRule
    {
        NeutralKind kind = NeutralKind::unchanged;
        double neutralValue = 0.0;    ///< only meaningful for `scaled`
        bool logarithmic = false;     ///< interpolate in log space (cutoff), see D-34
        bool decibels = false;        ///< interpolate in dB towards a floor (noise level, D-27)
    };

    static NeutralRule neutralRuleFor (ModuleId module, int paramIndex) noexcept;

    /** Resolved parameters for one module at the given Amount. */
    static ModuleParams apply (const Recipe& recipe, ModuleId module, double amount);

    /** Mix of the three SVF outputs the filter should produce (D-62, D-73).

        At full strength this is the pure filter type. At zero it is `(1, 2R, 1)`, which reconstructs the
        input exactly from the filter's own outputs - no parallel dry path, so nothing can comb.

        What "full strength" means depends on the type. A low-pass and a high-pass are pulled towards
        neutral by Amount alone. A band-pass has no neutral cutoff, so its strength is the BP blend, and
        that value already carries Amount in it: the applier scales it towards zero like any other
        `scaled` parameter. Passing `amount` a second time here would apply it twice. */
    struct FilterOutputMix { double highPass, bandPass, lowPass; };

    static FilterOutputMix filterOutputMix (int filterType, double resonance, double amount,
                                            double resolvedBandPassBlend) noexcept;

    /** Noise level floor in dB, the "minus infinity" of DESIGN.md 9.1 (D-27). */
    static constexpr double noiseFloorDb = -80.0;
};

} // namespace shufflefx
