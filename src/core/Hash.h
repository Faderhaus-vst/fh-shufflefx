#pragma once

#include <cstdint>

/** Integer-only hashing primitives. These define a frozen contract: their output is part of every seed's
    meaning, so changing a constant here changes what every existing seed sounds like and requires a
    generator version bump (DESIGN.md 4.1, 4.2).

    Everything is constexpr and uses nothing but unsigned 64-bit arithmetic - no floats, no library calls,
    no locale, no platform types. That is what makes the golden files bit-identical between MSVC and clang
    (docs/DECISIONS.md D-09, D-30). */
namespace shufflefx
{

/** splitmix64 as used here is the mixing finalizer applied to (x + gamma).

    The added gamma matters: without it mix(0) == 0, which would make seed 0 degenerate. This is the
    standard splitmix64 step with the state increment folded in, used as a pure function. */
constexpr std::uint64_t splitmix64 (std::uint64_t x) noexcept
{
    std::uint64_t z = x + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/** FNV-1a, 64 bit, over a null-terminated byte string.

    Bytes are read through `unsigned char` on purpose. Plain `char` is signed on MSVC and clang but not
    everywhere, and a sign-extended byte would silently change every hash. */
constexpr std::uint64_t fnv1a64 (const char* text) noexcept
{
    std::uint64_t h = 0xCBF29CE484222325ULL;

    for (; *text != '\0'; ++text)
    {
        h ^= static_cast<std::uint64_t> (static_cast<unsigned char> (*text));
        h *= 0x100000001B3ULL;
    }

    return h;
}

/** Per-module, per-decision sub-seed (DESIGN.md 4.2).

    Every decision the generator makes draws from its own sub-seed, so locking one module and re-rolling
    the rest only changes the others, and an inactive module still has a well-defined setting waiting for
    the user to add it manually.

    The three inputs are folded in one after another rather than XOR-ed together. XOR is commutative, so
    the original formula gave subSeed(a, id, b) == subSeed(b, id, a) for every pair - seed 0 / purpose 1
    and seed 1 / purpose 0 produced identical settings. Chaining removes the symmetry entirely
    (docs/DECISIONS.md D-32). */
constexpr std::uint64_t subSeed (std::uint32_t seed, const char* moduleId, std::uint32_t purpose) noexcept
{
    std::uint64_t h = splitmix64 (seed);
    h = splitmix64 (h ^ fnv1a64 (moduleId));
    h = splitmix64 (h ^ purpose);
    return h;
}

/** The run-time hash (CLAUDE.md, Determinismus): one value per sample position and channel.

    This is what makes Noise reproducible. It is a **function of where we are**, not of how often it has
    been called: at sample 44100 the value is the same whether the block started at 0 or at 44096, whatever
    the block size, and after a loop jump. A PRNG advanced per sample would give none of that.

    Chained rather than XOR-ed, for the reason in subSeed above: XOR is commutative and would make
    sample 3 of channel 5 identical to sample 5 of channel 3 (D-32). */
constexpr std::uint64_t hash (std::uint32_t seed, const char* moduleId, std::uint64_t sampleIndex,
                              std::uint32_t channel) noexcept
{
    std::uint64_t h = splitmix64 (seed);
    h = splitmix64 (h ^ fnv1a64 (moduleId));
    h = splitmix64 (h ^ sampleIndex);
    h = splitmix64 (h ^ channel);
    return h;
}

// Compile-time tripwires. A compiler that disagrees fails the build instead of the test suite.
static_assert (splitmix64 (0) == 0xE220A8397B1DCDAFULL, "splitmix64 contract changed");
static_assert (fnv1a64 ("") == 0xCBF29CE484222325ULL, "fnv1a64 offset basis changed");
static_assert (fnv1a64 ("a") == 0xAF63DC4C8601EC8CULL, "fnv1a64 contract changed");

// The run-time hash must not be commutative in its last two arguments, or every channel would be a
// shifted copy of its neighbour.
static_assert (hash (1, "noise", 3, 5) != hash (1, "noise", 5, 3), "run-time hash is commutative");

} // namespace shufflefx
