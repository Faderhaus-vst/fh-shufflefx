#pragma once

#include "core/Prng.h"

#include <cstdint>

/** Quantised, integer-only draws. Every generator decision goes through one of these.

    Two ideas keep this honest:

    - A draw produces an *index* in [0, steps), never a value. Whether that index later maps to a value
      linearly or logarithmically belongs to the mapping, not to the draw. "log, Beta" in DESIGN.md 5.2 is
      therefore `centred` over a range that maps logarithmically (docs/DECISIONS.md D-34).
    - Nothing here touches a float. The recipe stores indices, and the conversion happens once, later, in
      the applier - which is what makes the golden files identical between MSVC and clang (D-09). */
namespace shufflefx::dist
{

/** The distribution shapes DESIGN.md 5.2 refers to. The spec calls three different things "Beta"; these
    are the three (D-34). */
enum class Shape
{
    uniform,      ///< flat
    centred,      ///< triangular, peak in the middle - "Beta, zur Mitte"
    lowBiased,    ///< falling, peak at the low end - "Beta, zur unteren Hälfte"
    highBiased    ///< rising, peak at the high end - "Beta, zur oberen Hälfte"
};

/** Draws a quantised index in [0, steps).

    `centred` averages two draws with integer division, so it sits half a step low. At the 8 to 12 bits of
    resolution the recipe uses that is far below the resolution of any parameter, and it is deterministic,
    which matters more than being exactly symmetric. */
inline std::uint32_t drawIndex (Pcg32& rng, std::uint32_t steps, Shape shape) noexcept
{
    if (steps <= 1)
        return 0;

    if (shape == Shape::uniform)
        return rng.nextBelow (steps);

    const auto a = rng.nextBelow (steps);
    const auto b = rng.nextBelow (steps);

    switch (shape)
    {
        case Shape::centred:    return (a + b) / 2;
        case Shape::lowBiased:  return a < b ? a : b;
        case Shape::highBiased: return a > b ? a : b;
        case Shape::uniform:    break;
    }

    return a;
}

/** Chooses an index in proportion to `weights`. An entry weighted 0 is never chosen. */
inline std::uint32_t weightedChoice (Pcg32& rng, const std::uint32_t* weights, std::uint32_t count) noexcept
{
    std::uint32_t total = 0;

    for (std::uint32_t i = 0; i < count; ++i)
        total += weights[i];

    if (total == 0 || count == 0)
        return 0;

    auto pick = rng.nextBelow (total);

    for (std::uint32_t i = 0; i < count; ++i)
    {
        if (pick < weights[i])
            return i;

        pick -= weights[i];
    }

    return count - 1;
}

/** Fills `order` with a weighted ordering of the indices, drawn without replacement, and returns how many
    entries were written (DESIGN.md 7.2, "gewichtete Zufallsreihenfolge").

    Entries weighted 0 are left out entirely rather than appended at the end. A module a mode never uses
    must stay unreachable even after everything else has been drawn - otherwise Subtle would eventually
    reach Distortion, which DESIGN.md 7.1 forbids.

    `scratch` must have room for `count` entries; nothing is allocated. */
inline std::uint32_t weightedOrder (Pcg32& rng,
                                    const std::uint32_t* weights,
                                    std::uint32_t count,
                                    std::uint32_t* scratch,
                                    std::uint32_t* order) noexcept
{
    for (std::uint32_t i = 0; i < count; ++i)
        scratch[i] = weights[i];

    std::uint32_t written = 0;

    for (;;)
    {
        std::uint32_t remaining = 0;

        for (std::uint32_t i = 0; i < count; ++i)
            remaining += scratch[i];

        if (remaining == 0)
            break;

        const auto chosen = weightedChoice (rng, scratch, count);
        order[written++] = chosen;
        scratch[chosen] = 0;
    }

    return written;
}

/** True in `percent` out of 100 draws. */
inline bool drawBool (Pcg32& rng, std::uint32_t percent) noexcept
{
    return rng.nextBelow (100) < percent;
}

} // namespace shufflefx::dist
