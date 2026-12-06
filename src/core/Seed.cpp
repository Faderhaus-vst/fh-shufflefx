#include "core/Seed.h"
#include "core/Hash.h"

namespace shufflefx
{

juce::String toString (Mode mode)
{
    switch (mode)
    {
        case Mode::subtle:   return "Subtle";
        case Mode::rhythmic: return "Rhythmic";
        case Mode::dirty:    return "Dirty";
        case Mode::chaos:    return "Chaos";
    }

    return "Subtle";
}

namespace seed
{

// Crockford base32: no I, L, O or U, so nothing reads as a different character (DESIGN.md 4.1, D-02).
const char* const alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

namespace
{

constexpr int payloadLength = 7;    // 7 characters x 5 bits = 35 bits
constexpr int checksumBits  = 3;    // 35 - 32

/** Maps one input character to its value, or -1. Applies the Crockford substitutions. */
int decodeCharacterImpl (juce::juce_wchar c) noexcept
{
    if (c >= '0' && c <= '9')
        return static_cast<int> (c - '0');

    auto upper = static_cast<juce::juce_wchar> (juce::CharacterFunctions::toUpperCase (c));

    // Confusable characters map onto the digit they look like.
    if (upper == 'O') return 0;
    if (upper == 'I' || upper == 'L') return 1;

    if (upper < 'A' || upper > 'Z')
        return -1;

    for (int i = 10; i < 32; ++i)
        if (alphabet[i] == static_cast<char> (upper))
            return i;

    return -1;    // U, and anything else that is not in the alphabet
}

} // namespace

int decodeCharacter (juce::juce_wchar character) noexcept
{
    return decodeCharacterImpl (character);
}

std::uint32_t checksumOf (std::uint32_t value) noexcept
{
    return static_cast<std::uint32_t> (splitmix64 (value) & 0x7u);
}

juce::String toString (std::uint32_t value, int generatorVersion)
{
    // [2 bits mode][30 bits roll][3 bits checksum], most significant character first.
    const std::uint64_t bits = (static_cast<std::uint64_t> (value) << checksumBits) | checksumOf (value);

    juce::String body;

    for (int i = 0; i < payloadLength; ++i)
    {
        const auto shift = 5 * (payloadLength - 1 - i);
        body << alphabet[(bits >> shift) & 0x1Fu];
    }

    return "V" + juce::String (generatorVersion) + "-" + body.substring (0, 4) + "-" + body.substring (4);
}

ParseResult parse (const juce::String& text, Parsed& out)
{
    out = Parsed();

    auto cleaned = text.trim().toUpperCase().removeCharacters ("- \t");

    if (cleaned.isEmpty())
        return ParseResult::empty;

    int generatorVersion = currentGeneratorVersion;

    // The body is always the last 7 characters; anything in front of it is the version prefix. Scanning
    // forwards for digits instead would swallow the body of a seed like "V1-0000-007", whose body starts
    // with digits of its own.
    if (cleaned.length() > payloadLength)
    {
        const auto prefix = cleaned.substring (0, cleaned.length() - payloadLength);
        const auto digits = prefix.substring (1);

        // Only treat it as a version prefix if it actually looks like one. Otherwise the real problem is
        // that the body has the wrong length, and that is the more useful thing to report.
        if (! prefix.startsWithChar ('V') || ! (digits.isEmpty() || digits.containsOnly ("0123456789")))
            return ParseResult::badLength;

        if (digits.isEmpty())
            return ParseResult::badVersion;    // "V" with no number

        generatorVersion = digits.getIntValue();

        if (generatorVersion < 1 || generatorVersion > currentGeneratorVersion)
            return ParseResult::badVersion;

        cleaned = cleaned.substring (cleaned.length() - payloadLength);
    }
    else if (cleaned.length() < payloadLength)
    {
        return ParseResult::badLength;
    }

    // A bare 7-character body is read as the current version (D-30). Note that a body may legitimately
    // start with 'V', so length decides, never the leading character.

    std::uint64_t bits = 0;

    for (int i = 0; i < payloadLength; ++i)
    {
        const auto digit = decodeCharacterImpl (cleaned[i]);

        if (digit < 0)
            return ParseResult::badCharacter;

        bits = (bits << 5) | static_cast<std::uint64_t> (digit);
    }

    const auto value    = static_cast<std::uint32_t> (bits >> checksumBits);
    const auto checksum = static_cast<std::uint32_t> (bits & 0x7u);

    if (checksum != checksumOf (value))
        return ParseResult::badChecksum;

    out.value = value;
    out.generatorVersion = generatorVersion;

    return ParseResult::ok;
}

bool isValid (const juce::String& text)
{
    Parsed parsed;
    return parse (text, parsed) == ParseResult::ok;
}

std::uint32_t nextForShuffle (std::uint32_t value) noexcept
{
    return withMode (static_cast<std::uint32_t> (splitmix64 (value) >> 32), modeOf (value));
}

} // namespace seed
} // namespace shufflefx
