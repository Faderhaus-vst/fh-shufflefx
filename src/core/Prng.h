#pragma once

#include <cstdint>

namespace shufflefx
{

/** PCG32 (XSH-RR variant), the only random source at configuration time (CLAUDE.md, Determinismus).

    Integer-only by construction. The rotate is written so that a rotation of 0 is not undefined behaviour,
    and the bounded draw avoids both modulo bias and any signed arithmetic (docs/DECISIONS.md D-09).

    One instance is created per (module, purpose) from subSeed(); instances are never shared, so there is
    no running stream whose position could depend on earlier decisions. */
class Pcg32
{
public:
    /** The default stream constant is arbitrary but frozen: it is part of the seed contract. */
    static constexpr std::uint64_t defaultStream = 0xDA3E39CB94B95BDBULL;

    constexpr explicit Pcg32 (std::uint64_t seed, std::uint64_t stream = defaultStream) noexcept
        : increment ((stream << 1u) | 1u)
    {
        step();
        state += seed;
        step();
    }

    /** Next raw 32-bit value. */
    constexpr std::uint32_t nextUInt32() noexcept
    {
        const std::uint64_t previous = state;
        step();

        const auto xorshifted = static_cast<std::uint32_t> (((previous >> 18u) ^ previous) >> 27u);
        const auto rot        = static_cast<std::uint32_t> (previous >> 59u);

        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }

    /** Uniform value in [0, bound), unbiased. Returns 0 for bound == 0.

        Lemire's multiply-shift method with the rejection threshold computed as 2^32 mod bound. No modulo
        on the hot path for the common case, and no signed negation. */
    constexpr std::uint32_t nextBelow (std::uint32_t bound) noexcept
    {
        if (bound == 0)
            return 0;

        std::uint64_t product = static_cast<std::uint64_t> (nextUInt32()) * bound;
        auto low = static_cast<std::uint32_t> (product);

        if (low < bound)
        {
            const auto threshold = static_cast<std::uint32_t> ((0x100000000ULL - bound) % bound);

            while (low < threshold)
            {
                product = static_cast<std::uint64_t> (nextUInt32()) * bound;
                low = static_cast<std::uint32_t> (product);
            }
        }

        return static_cast<std::uint32_t> (product >> 32u);
    }

    /** Uniform value in [minimum, maximum], inclusive. */
    constexpr std::uint32_t nextInRange (std::uint32_t minimum, std::uint32_t maximum) noexcept
    {
        if (maximum <= minimum)
            return minimum;

        return minimum + nextBelow (maximum - minimum + 1u);
    }

private:
    constexpr void step() noexcept
    {
        state = state * 0x5851F42D4C957F2DULL + increment;
    }

    std::uint64_t state = 0;
    std::uint64_t increment;
};

} // namespace shufflefx
