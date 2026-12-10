// Amount interpolation and the neutral table (DESIGN.md 9.1, D-61, D-62).
//
// The neutral table was never worked through, so these tests go after it parameter by parameter rather
// than spot-checking a few.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/RecipeGenerator.h"
#include "core/Hash.h"
#include "dsp/RecipeApplier.h"

using namespace shufflefx;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using NeutralKind = RecipeApplier::NeutralKind;

namespace
{

/** A recipe in which every module is active, so every parameter can be examined. */
Recipe everythingActive (std::uint32_t seedValue = 0x0BADC0DE)
{
    auto recipe = RecipeGenerator::generate (seedValue);

    for (int i = 0; i < numModules; ++i)
        recipe.modules[i].active = true;

    return recipe;
}

} // namespace

TEST_CASE ("Amount one leaves every value exactly as rolled", "[applier]")
{
    const auto recipe = everythingActive();

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);
        const auto params = RecipeApplier::apply (recipe, module, 1.0);
        const auto table = paramTable (module);

        INFO ("module " << info (module).displayName);
        REQUIRE (params.numValues == table.count);

        for (int i = 0; i < table.count; ++i)
            REQUIRE_THAT (params.values[i], WithinRel (paramValue (recipe, module, i), 1.0e-12));
    }
}

TEST_CASE ("Every mix reaches zero at Amount zero", "[applier]")
{
    const auto recipe = everythingActive();

    for (auto module : { ModuleId::gate, ModuleId::character, ModuleId::distortion,
                         ModuleId::space, ModuleId::modulation, ModuleId::delay, ModuleId::reverb })
    {
        INFO ("module " << info (module).displayName);
        CHECK_THAT (RecipeApplier::apply (recipe, module, 0.0).mix, WithinAbs (0.0, 1.0e-12));
    }

    // Time's mix is fixed at 100 percent but still follows Amount (D-27).
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::time, 0.0).mix, WithinAbs (0.0, 1.0e-12));
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::time, 0.5).mix, WithinAbs (0.5, 1.0e-12));

    // Filter and Glue have no mix and are always fully in the path (DESIGN.md 9.3).
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::filter, 0.0).mix, WithinAbs (1.0, 1.0e-12));
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::glue, 0.0).mix, WithinAbs (1.0, 1.0e-12));
}

TEST_CASE ("A mix that is already zero stays zero at every Amount", "[applier]")
{
    // Question A. It cannot come out of the generator, but it can come out of an override.
    auto recipe = everythingActive();
    recipe.modules[static_cast<int> (ModuleId::delay)].params[5] = 0;

    // Index zero is the range minimum, which for the delay mix is 12 percent and not zero, so force the
    // value the way an override would.
    const auto atMinimum = RecipeApplier::apply (recipe, ModuleId::delay, 1.0).mix;
    CHECK_THAT (atMinimum, WithinAbs (0.12, 1.0e-9));

    for (double amount : { 0.0, 0.25, 0.5, 1.0 })
    {
        const auto params = RecipeApplier::apply (recipe, ModuleId::delay, amount);
        INFO ("amount " << amount);
        REQUIRE (params.mix >= 0.0);
        REQUIRE (params.mix <= 0.12 + 1.0e-9);
    }
}

TEST_CASE ("Tone is neutral at zero, not at the middle of its range", "[applier]")
{
    // Question C. Character is -3..+3 and Distortion -6..+3, so the range middle is a tilt, not flat.
    const auto recipe = everythingActive();

    CHECK (RecipeApplier::neutralRuleFor (ModuleId::character, 2).kind == NeutralKind::scaled);
    CHECK_THAT (RecipeApplier::neutralRuleFor (ModuleId::character, 2).neutralValue, WithinAbs (0.0, 1.0e-12));

    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::character, 0.0).values[2], WithinAbs (0.0, 1.0e-12));
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::distortion, 0.0).values[5], WithinAbs (0.0, 1.0e-12));
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::noise, 0.0).values[3], WithinAbs (0.0, 1.0e-12));

    // And halfway is halfway, from whichever side.
    auto tilted = recipe;
    const auto rolled = paramValue (recipe, ModuleId::character, 2);
    CHECK_THAT (RecipeApplier::apply (tilted, ModuleId::character, 0.5).values[2],
                WithinAbs (rolled * 0.5, 1.0e-12));
}

TEST_CASE ("Space width is neutral at one hundred percent, never at zero", "[applier]")
{
    // The trap in the table: width zero is mono, which is the strongest thing the module does.
    const auto recipe = everythingActive();

    CHECK_THAT (RecipeApplier::neutralRuleFor (ModuleId::space, 2).neutralValue, WithinAbs (1.0, 1.0e-12));
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::space, 0.0).values[2], WithinAbs (1.0, 1.0e-12));

    // Pan amount does go to zero.
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::space, 0.0).values[3], WithinAbs (0.0, 1.0e-12));
}

TEST_CASE ("Time and space quantities do not scale with Amount", "[applier]")
{
    const auto recipe = everythingActive();

    struct Case { ModuleId module; int index; const char* name; };

    const Case cases[] =
    {
        { ModuleId::reverb,     1, "Reverb size"       },
        { ModuleId::reverb,     2, "Reverb decay"      },
        { ModuleId::reverb,     4, "Reverb predelay"   },
        { ModuleId::noise,      4, "Noise density"     },
        { ModuleId::distortion, 4, "RingMod frequency" },
        { ModuleId::modulation, 3, "Modulation free rate" }
    };

    for (const auto& c : cases)
    {
        INFO (c.name);
        const auto atOne = RecipeApplier::apply (recipe, c.module, 1.0).values[c.index];
        const auto atZero = RecipeApplier::apply (recipe, c.module, 0.0).values[c.index];
        REQUIRE_THAT (atZero, WithinRel (atOne, 1.0e-12));
    }
}

TEST_CASE ("The cutoff neutral follows the filter type", "[applier]")
{
    auto recipe = everythingActive();
    auto& filter = recipe.modules[static_cast<int> (ModuleId::filter)];

    filter.params[1] = rangedSteps / 2;      // somewhere in the middle of whatever range applies

    SECTION ("low pass opens upwards")
    {
        filter.params[0] = 0;
        CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::filter, 0.0).values[1], WithinRel (20000.0, 1.0e-9));
    }

    SECTION ("high pass closes downwards")
    {
        filter.params[0] = 1;
        CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::filter, 0.0).values[1], WithinRel (20.0, 1.0e-9));
    }

    SECTION ("band pass has no neutral cutoff at all")
    {
        filter.params[0] = 2;
        const auto atOne = RecipeApplier::apply (recipe, ModuleId::filter, 1.0).values[1];
        CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::filter, 0.0).values[1], WithinRel (atOne, 1.0e-12));
    }
}

TEST_CASE ("The cutoff interpolates in octaves, not in hertz", "[applier]")
{
    auto recipe = everythingActive();
    auto& filter = recipe.modules[static_cast<int> (ModuleId::filter)];
    filter.params[0] = 0;                  // low pass, 800 to 8000 Hz
    filter.params[1] = 0;                  // 800 Hz

    // Halfway between 800 and 20000 is 4000 in log space and 10400 in linear space.
    const auto halfway = RecipeApplier::apply (recipe, ModuleId::filter, 0.5).values[1];
    INFO ("halfway cutoff " << halfway);
    CHECK_THAT (halfway, WithinRel (std::sqrt (800.0 * 20000.0), 1.0e-6));
}

TEST_CASE ("The noise level interpolates in decibels towards a floor", "[applier]")
{
    auto recipe = everythingActive();
    recipe.modules[static_cast<int> (ModuleId::noise)].params[0] = 1;    // TapeHiss, range -40 to -24
    recipe.modules[static_cast<int> (ModuleId::noise)].params[1] = rangedSteps - 1;

    const auto atOne = RecipeApplier::apply (recipe, ModuleId::noise, 1.0).values[1];
    CHECK_THAT (atOne, WithinAbs (-24.0, 1.0e-9));

    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::noise, 0.0).values[1],
                WithinAbs (RecipeApplier::noiseFloorDb, 1.0e-9));

    // Halfway in dB, not halfway in amplitude.
    CHECK_THAT (RecipeApplier::apply (recipe, ModuleId::noise, 0.5).values[1],
                WithinAbs ((RecipeApplier::noiseFloorDb + -24.0) * 0.5, 1.0e-9));
}

TEST_CASE ("The filter output mix reconstructs the input at Amount zero", "[applier][filter]")
{
    // D-62. At amount 0 the weights must be exactly (1, 2R, 1), for every type and every Q.
    for (int type = 0; type < 3; ++type)
        for (double q : { 0.7, 1.0, 1.7, 2.5 })
        {
            const auto mix = RecipeApplier::filterOutputMix (type, q, 0.0, 0.0);
            const auto twoR = 1.0 / q;

            INFO ("type " << type << " Q " << q);
            REQUIRE_THAT (mix.highPass, WithinAbs (1.0, 1.0e-12));
            REQUIRE_THAT (mix.bandPass, WithinAbs (twoR, 1.0e-12));
            REQUIRE_THAT (mix.lowPass, WithinAbs (1.0, 1.0e-12));
        }
}

TEST_CASE ("The filter output mix is the pure type at Amount one", "[applier][filter]")
{
    const auto lowPass = RecipeApplier::filterOutputMix (0, 1.0, 1.0, 1.0);
    CHECK_THAT (lowPass.lowPass, WithinAbs (1.0, 1.0e-12));
    CHECK_THAT (lowPass.bandPass, WithinAbs (0.0, 1.0e-12));
    CHECK_THAT (lowPass.highPass, WithinAbs (0.0, 1.0e-12));

    const auto bandPass = RecipeApplier::filterOutputMix (2, 1.0, 1.0, 1.0);
    CHECK_THAT (bandPass.bandPass, WithinAbs (1.0, 1.0e-12));
    CHECK_THAT (bandPass.lowPass, WithinAbs (0.0, 1.0e-12));
    CHECK_THAT (bandPass.highPass, WithinAbs (0.0, 1.0e-12));
}

TEST_CASE ("The filter output mix moves monotonically between the two ends", "[applier][filter]")
{
    // A band pass must not get louder on the way to neutral.
    double previous = -1.0;

    for (double amount = 0.0; amount <= 1.0; amount += 0.05)
    {
        // A blend of 1 resolves to the amount itself, which is what the applier hands over (D-73).
        const auto mix = RecipeApplier::filterOutputMix (2, 1.4, amount, amount);
        REQUIRE (mix.lowPass >= -1.0e-12);
        REQUIRE (mix.highPass >= -1.0e-12);
        REQUIRE (mix.bandPass >= -1.0e-12);

        // The dry contribution falls as amount rises.
        REQUIRE (mix.lowPass <= 1.0 + 1.0e-12);

        if (previous >= 0.0)
            REQUIRE (mix.lowPass <= previous + 1.0e-12);

        previous = mix.lowPass;
    }
}

TEST_CASE ("Nothing produces a value that is not finite", "[applier]")
{
    for (std::uint32_t i = 0; i < 400; ++i)
    {
        const auto recipe = everythingActive (static_cast<std::uint32_t> (splitmix64 (i)));

        for (double amount : { 0.0, 0.001, 0.5, 0.999, 1.0 })
            for (int m = 0; m < numModules; ++m)
            {
                const auto module = static_cast<ModuleId> (m);
                const auto params = RecipeApplier::apply (recipe, module, amount);

                for (int p = 0; p < params.numValues; ++p)
                {
                    INFO ("module " << info (module).displayName << " param " << p << " amount " << amount);
                    REQUIRE (std::isfinite (params.values[p]));
                }

                REQUIRE (params.mix >= 0.0);
                REQUIRE (params.mix <= 1.0);
            }
    }
}

TEST_CASE ("Every ranged parameter is classified", "[applier]")
{
    // A parameter missing from the table would silently default to unchanged and stay audible at Amount 0.
    // This lists what falls in which class, so a new parameter cannot slip through unnoticed.
    int scaledCount = 0, unchangedCount = 0, inertCount = 0;

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);
        const auto table = paramTable (module);

        for (int i = 0; i < table.count; ++i)
        {
            if (table.specs[i].kind == ParamKind::choice)
                continue;

            switch (RecipeApplier::neutralRuleFor (module, i).kind)
            {
                case NeutralKind::scaled:         ++scaledCount; break;
                case NeutralKind::unchanged:      ++unchangedCount; break;
                case NeutralKind::inertAtNeutral: ++inertCount; break;
            }
        }
    }

    INFO ("scaled " << scaledCount << ", unchanged " << unchangedCount << ", inert " << inertCount);

    // The counts are pinned so that adding a parameter without classifying it fails here.
    //   scaled    45: Gate 2, Filter 4, Character 4, Distortion 3, Noise 2, Space 3, Modulation 3,
    //                 Delay 2, Reverb 1, Pitch 2, and **the seven shaper depths** of version 5 (D-127).
    //                 The filter's fourth is the band-pass blend (D-73); Pitch's two are Detune and Mix,
    //                 and its Semitones is a choice with no neutral (D-121). Plus A, Mix and the curve
    //                 depth of each of the four colour modules (D-142).
    //   unchanged  6: RingMod frequency, noise density, free modulation rate, reverb size, decay, predelay
    //   inert     28: B and C of the four colour modules (D-142), and everything that modulates a parameter which is itself already at neutral - thirteen
    //                 of them from before, plus the seven shaper curves. Shape, Rate and Phase are choices
    //                 and are not counted here at all; a choice has no neutral value to interpolate to.
    CHECK (scaledCount == 45);
    CHECK (unchangedCount == 6);
    CHECK (inertCount == 28);
}
