#pragma once

#include "core/Recipe.h"

namespace shufflefx
{

/** Turns a seed into a Recipe. Pure logic: it knows nothing about audio, sample rates or the host, and it
    is the only source of randomness at configuration time (DESIGN.md 3, 4.2).

    The order of decisions is fixed and is part of the contract (DESIGN.md 4.3, D-36). Because every
    decision draws from its own sub-seed, the order determines *which* decisions happen, never what any one
    of them returns - which is what lets a locked module keep its settings while everything else is
    re-rolled. */
class RecipeGenerator
{
public:
    /** What the user has pinned. Empty means a plain shuffle (DESIGN.md 10.2). */
    struct Locks
    {
        bool locked[numModules] = {};    ///< keeps settings and chain position
        bool removed[numModules] = {};   ///< kept out, implicitly locked
        bool added[numModules] = {};     ///< kept in, implicitly locked
        int position[numModules] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

        bool any() const noexcept;
    };

    /** Mode limits from DESIGN.md 7.1. Subtle's budget is 65 so that three modules can actually fit (D-06). */
    struct ModeLimits
    {
        int maxModules;
        std::uint32_t budget;
    };

    static ModeLimits limitsFor (Mode mode) noexcept;

    /** Module weights per mode (D-05). Index by ModuleId; Glue is not drawn. */
    static const std::uint32_t* weightsFor (Mode mode) noexcept;

    static Recipe generate (std::uint32_t seed);
    static Recipe generate (std::uint32_t seed, const Locks& locks);

    /** Gives a module the values the sub-seed holds for it, and activates it (DESIGN.md 10.5, D-111).

        For a module the generator never activated there are no values to look up - it skips inactive
        modules entirely - but the draw is a pure function of seed, module and parameter index, so it can be
        replayed at any time. That is what this does.

        **The couplings from 7.4 and 7.7 are then applied to this module only**, against whatever is active
        in `recipe` at the time. The existing modules are not touched: adding a reverb must not make the
        gate quieter (DESIGN.md 10.5). The asymmetry is deliberate and written down there.

        Deterministic in the same sense as everything else: the same seed, module and set of active
        neighbours give the same values, across runs and across a save and reload.

        **It is not the same as what `generate` left in the recipe, even with `reroll == 0`** (D-115). The
        raw draw is identical - same purpose, same distribution - but this lays the couplings over it a
        second time, against the chain as it stands now. That is what makes a re-roll fit in the way an
        addition does, and it is a property rather than a defect: a test that equates the two fails while
        nothing is broken. */
    static void drawModule (Recipe& recipe, std::uint32_t seed, ModuleId module, int reroll = 0);

    /** The re-roll counter shifts every parameter's purpose by a fixed stride, so a re-roll is a different
        draw from the same seed rather than a new seed (DESIGN.md 10.5). `reroll == 0` is what the generator
        itself draws, which is why the golden files do not move when this is added. */
    static constexpr std::uint32_t rerollStride = 0x1000;

    /** Intensity of an active module in 0 to 1, as the contrast rule measures it (DESIGN.md 7.6, D-10). */
    static double intensityOf (const Recipe& recipe, ModuleId module) noexcept;

    /** Lowest intensity a module could reach if every scalable parameter went to its range start. For a
        filter this is not zero: its cutoff carries half the intensity and cannot be scaled in one
        direction, because lowering a low-pass cutoff makes it stronger, not weaker (D-51). */
    static double contrastFloorOf (const Recipe& recipe, ModuleId module) noexcept;

    /** Whether the contrast rule can bring this module under its 35 percent target (D-37). */
    static bool canReachContrastTarget (const Recipe& recipe, ModuleId module) noexcept;
};

} // namespace shufflefx
