#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>

namespace shufflefx
{

/** Generator mode, encoded in the top two bits of the 32-bit seed (DESIGN.md 4.1, 7.1).
    The numeric mapping is part of the seed contract and must not be reordered (D-30). */
enum class Mode
{
    subtle   = 0,
    rhythmic = 1,
    dirty    = 2,
    chaos    = 3
};

juce::String toString (Mode mode);

/** The generator version this build produces. Versions that were ever released must stay renderable
    (DESIGN.md 4.1). Version 1 was never released, so it is retired rather than preserved: a "V1-" string
    still parses, but it renders with the current rules (D-74). */
inline constexpr int currentGeneratorVersion = 10;

/** The seed a fresh instance starts on. Fixed, because there is no permitted source of entropy and no reason to
    want one: the same empty project gives the same first sound (D-76). It draws five reels (D-145). */
inline constexpr std::uint32_t initialSeedValue = 0x0BA88DC0u;

namespace seed
{

enum class ParseResult
{
    ok,
    empty,             // nothing but whitespace
    badVersion,        // prefix present but not a version this build knows
    badLength,         // not exactly 7 payload characters
    badCharacter,      // a character outside the Crockford alphabet
    badChecksum        // well-formed but the 3 check bits do not match
};

/** One parsed seed string. */
struct Parsed
{
    std::uint32_t value = 0;
    int generatorVersion = currentGeneratorVersion;
};

/** Formats a seed as "V1-XXXX-XXX" (DESIGN.md 4.1). */
juce::String toString (std::uint32_t value, int generatorVersion = currentGeneratorVersion);

/** Parses a seed string. Case-insensitive, dashes and spaces optional, and the Crockford substitutions
    O -> 0 and I/L -> 1 are accepted. A missing "V1-" prefix is read as the current version, so a bare
    seed body can be pasted (D-30). */
ParseResult parse (const juce::String& text, Parsed& out);

/** True if the string parses cleanly. */
bool isValid (const juce::String& text);

/** The mode encoded in a seed value. */
constexpr Mode modeOf (std::uint32_t value) noexcept
{
    return static_cast<Mode> (value >> 30);
}

/** Replaces the mode bits and leaves the lower 30 bits untouched, so the same roll can be compared across
    modes (DESIGN.md 4.1, D-04). */
constexpr std::uint32_t withMode (std::uint32_t value, Mode mode) noexcept
{
    return (value & 0x3FFFFFFFu) | (static_cast<std::uint32_t> (mode) << 30);
}

/** The seed SHUFFLE moves to. Derived from the current one, because no entropy source is permitted (D-76),
    and in the **same mode**: the mode is the user's choice and a shuffle does not get to change it (D-134). */
std::uint32_t nextForShuffle (std::uint32_t value) noexcept;

/** The three check bits stored after the seed value. */
std::uint32_t checksumOf (std::uint32_t value) noexcept;

/** The Crockford alphabet used for encoding, in value order. */
extern const char* const alphabet;

/** The value of one Crockford character, or -1. Case-insensitive, and `O`->`0`, `I`/`L`->`1` as the
    alphabet prescribes. Shared with the delta encoder so the two cannot disagree about what a character
    means (docs/SEED_FORMAT.md). */
int decodeCharacter (juce::juce_wchar character) noexcept;

} // namespace seed
} // namespace shufflefx
