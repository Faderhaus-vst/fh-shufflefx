// Seed string codec: Crockford base32, version prefix, mode bits, checksum (DESIGN.md 4.1, D-02, D-03, D-04).

#include <catch2/catch_test_macros.hpp>

#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "core/Hash.h"

#include <set>

using namespace shufflefx;
using seed::ParseResult;

TEST_CASE ("The alphabet is Crockford base32", "[seed]")
{
    const juce::String alphabet { seed::alphabet };

    REQUIRE (alphabet.length() == 32);

    // The four characters Crockford leaves out are exactly the ones that misread.
    for (auto c : { 'I', 'L', 'O', 'U' })
        CHECK_FALSE (alphabet.containsChar (c));

    std::set<juce::juce_wchar> unique;
    for (int i = 0; i < alphabet.length(); ++i)
        unique.insert (alphabet[i]);

    CHECK (unique.size() == 32);
}

TEST_CASE ("Formatted seeds have the documented shape", "[seed]")
{
    const auto text = seed::toString (0x12345678u);
    const auto prefix = "V" + juce::String (currentGeneratorVersion) + "-";

    INFO ("formatted: " << text);
    CHECK (text.startsWith (prefix));
    CHECK (text.substring (prefix.length()).length() == 8);    // "XXXX-XXX", however long the version is
    CHECK (text.substring (prefix.length())[4] == '-');
}

TEST_CASE ("Every seed value survives a string round trip", "[seed]")
{
    // Walk the whole 32-bit space in strides that hit every bit pattern of interest without taking minutes.
    for (std::uint64_t v = 0; v <= 0xFFFFFFFFull; v += 0x10001)
    {
        const auto value = static_cast<std::uint32_t> (v);

        seed::Parsed parsed;
        REQUIRE (seed::parse (seed::toString (value), parsed) == ParseResult::ok);
        REQUIRE (parsed.value == value);
    }

    for (std::uint32_t value : { 0u, 1u, 0x3FFFFFFFu, 0x40000000u, 0x7FFFFFFFu,
                                 0x80000000u, 0xBFFFFFFFu, 0xC0000000u, 0xFFFFFFFFu })
    {
        seed::Parsed parsed;
        REQUIRE (seed::parse (seed::toString (value), parsed) == ParseResult::ok);
        REQUIRE (parsed.value == value);
    }
}

TEST_CASE ("Input is case insensitive and dashes are optional", "[seed]")
{
    const auto value = 0xDEADBEEFu;
    const auto canonical = seed::toString (value);
    const auto body = canonical.removeCharacters ("-").getLastCharacters (7);

    for (const auto& variant : { canonical,
                                 canonical.toLowerCase(),
                                 canonical.removeCharacters ("-"),
                                 "  " + canonical + "  ",
                                 "V1" + body,
                                 body,                       // bare body, no version prefix
                                 body.toLowerCase(),
                                 "v1-" + body.substring (0, 2) + "-" + body.substring (2) })
    {
        seed::Parsed parsed;
        INFO ("variant: " << variant);
        REQUIRE (seed::parse (variant, parsed) == ParseResult::ok);
        CHECK (parsed.value == value);
    }
}

TEST_CASE ("Confusable characters are accepted as their look-alikes", "[seed]")
{
    // A seed body containing 0 or 1 must also parse when the user types the letters those digits look
    // like. Check each substitution against a body that actually contains the digit in question.
    int checkedZero = 0, checkedOne = 0;

    for (std::uint32_t value = 0; value < 20000 && (checkedZero < 3 || checkedOne < 3); ++value)
    {
        const auto body = seed::toString (value).removeCharacters ("-").getLastCharacters (7);

        seed::Parsed parsed;

        if (body.containsChar ('0') && checkedZero < 3)
        {
            const auto typed = body.replaceCharacter ('0', 'O');
            INFO ("body " << body << " typed as " << typed);
            REQUIRE (seed::parse ("V1-" + typed, parsed) == ParseResult::ok);
            CHECK (parsed.value == value);
            ++checkedZero;
        }

        if (body.containsChar ('1') && checkedOne < 3)
        {
            for (auto letter : { 'I', 'L' })
            {
                const auto typed = body.replaceCharacter ('1', static_cast<juce::juce_wchar> (letter));
                INFO ("body " << body << " typed as " << typed);
                REQUIRE (seed::parse ("V1-" + typed, parsed) == ParseResult::ok);
                CHECK (parsed.value == value);
            }

            ++checkedOne;
        }
    }

    CHECK (checkedZero == 3);
    CHECK (checkedOne == 3);
}

TEST_CASE ("A bare body starting with V is not mistaken for a version prefix", "[seed]")
{
    // 'V' is a Crockford character, so seed bodies beginning with it exist. Length decides, not the
    // leading character. The first body character carries the top five bits of the seed, and 'V' is
    // alphabet index 27, so such seeds live at 27 << 27 and above.
    constexpr std::uint32_t firstWithV = 27u << 27;
    int checked = 0;

    for (std::uint32_t value = firstWithV; value < firstWithV + 64; ++value)
    {
        const auto body = seed::toString (value).removeCharacters ("-").getLastCharacters (7);
        REQUIRE (body.startsWithChar ('V'));

        seed::Parsed parsed;
        INFO ("bare body " << body);
        REQUIRE (seed::parse (body, parsed) == ParseResult::ok);
        CHECK (parsed.value == value);
        ++checked;
    }

    CHECK (checked == 64);
}

TEST_CASE ("Bad input is rejected with a specific reason", "[seed]")
{
    seed::Parsed parsed;

    CHECK (seed::parse ("", parsed) == ParseResult::empty);
    CHECK (seed::parse ("   ", parsed) == ParseResult::empty);
    CHECK (seed::parse ("V1-ABC", parsed) == ParseResult::badLength);
    CHECK (seed::parse ("V1-ABCDEFGH", parsed) == ParseResult::badLength);
    CHECK (seed::parse ("V1-ABCDEFU", parsed) == ParseResult::badCharacter);   // U is not in the alphabet
    CHECK (seed::parse ("V1-ABCDE!G", parsed) == ParseResult::badCharacter);
    // One past the version this build produces: a seed from a future build must be refused, not guessed at.
    CHECK (seed::parse ("V" + juce::String (currentGeneratorVersion + 1) + "-ABCDEFG", parsed)
           == ParseResult::badVersion);
    // Version 1 still parses: it was retired, not made invalid, and it renders with the current rules (D-74).
    CHECK (seed::parse ("V1-28T5-CY7", parsed) == ParseResult::ok);
    CHECK (seed::parse ("V0-ABCDEFG", parsed) == ParseResult::badVersion);
    CHECK (seed::parse ("V-ABCDEFG", parsed) == ParseResult::badVersion);
}

TEST_CASE ("The checksum rejects most mistyped seeds", "[seed]")
{
    // Every single-character substitution should be caught roughly seven times out of eight.
    const auto value = 0x12345678u;
    const auto body = seed::toString (value).removeCharacters ("-").getLastCharacters (7);

    int tried = 0, rejected = 0;

    for (int position = 0; position < body.length(); ++position)
        for (int digit = 0; digit < 32; ++digit)
        {
            if (body[position] == seed::alphabet[digit])
                continue;

            auto typo = body;
            typo = typo.replaceSection (position, 1, juce::String::charToString (static_cast<juce::juce_wchar> (seed::alphabet[digit])));

            seed::Parsed parsed;
            ++tried;

            if (seed::parse ("V1-" + typo, parsed) != ParseResult::ok)
                ++rejected;
        }

    INFO ("rejected " << rejected << " of " << tried << " single-character typos");
    CHECK (tried == 7 * 31);
    CHECK (rejected > (tried * 3) / 4);
}

TEST_CASE ("The checksum is the low three bits of splitmix64", "[seed]")
{
    for (std::uint32_t value : { 0u, 1u, 0x12345678u, 0xFFFFFFFFu })
        CHECK (seed::checksumOf (value) == static_cast<std::uint32_t> (splitmix64 (value) & 0x7u));
}

TEST_CASE ("Mode lives in the top two bits", "[seed]")
{
    CHECK (seed::modeOf (0x00000000u) == Mode::subtle);
    CHECK (seed::modeOf (0x40000000u) == Mode::rhythmic);
    CHECK (seed::modeOf (0x80000000u) == Mode::dirty);
    CHECK (seed::modeOf (0xC0000000u) == Mode::chaos);
}

TEST_CASE ("Switching mode keeps the lower thirty bits", "[seed]")
{
    // The same roll heard in another character (D-04).
    const auto original = 0x2ABCDEF0u;

    for (int m = 0; m < 4; ++m)
    {
        const auto mode = static_cast<Mode> (m);
        const auto switched = seed::withMode (original, mode);

        CHECK (seed::modeOf (switched) == mode);
        CHECK ((switched & 0x3FFFFFFFu) == (original & 0x3FFFFFFFu));

        // And the switched value is still a well-formed seed string.
        seed::Parsed parsed;
        REQUIRE (seed::parse (seed::toString (switched), parsed) == ParseResult::ok);
        CHECK (parsed.value == switched);
    }

    CHECK (seed::withMode (original, seed::modeOf (original)) == original);
}

TEST_CASE ("Mode names are stable", "[seed]")
{
    CHECK (toString (Mode::subtle)   == "Subtle");
    CHECK (toString (Mode::rhythmic) == "Rhythmic");
    CHECK (toString (Mode::dirty)    == "Dirty");
    CHECK (toString (Mode::chaos)    == "Chaos");
}

TEST_CASE ("isValid agrees with parse", "[seed]")
{
    CHECK (seed::isValid (seed::toString (0x0BADC0DEu)));
    CHECK_FALSE (seed::isValid ("V1-ZZZZ-ZZZ"));    // valid characters, wrong checksum
    CHECK_FALSE (seed::isValid ("not a seed"));
}

TEST_CASE ("The mode dropdown rewrites two bits and nothing else", "[seed]")
{
    // D-04, checked rather than assumed: the mode is the top two bits of the seed and the dropdown writes
    // exactly those. The lower thirty stay, so the four modes are the **same roll in a different
    // character** and can be compared directly. A new draw would make the dropdown a shuffle button with
    // four labels, which is the thing that decision was taken to avoid.
    constexpr std::uint32_t value = 0x5EED1234u;

    for (int i = 0; i < 4; ++i)
    {
        const auto mode = static_cast<Mode> (i);
        const auto changed = seed::withMode (value, mode);

        INFO (toString (mode) << ": " << juce::String::toHexString (static_cast<int> (changed)));

        CHECK (seed::modeOf (changed) == mode);
        CHECK ((changed & 0x3FFFFFFFu) == (value & 0x3FFFFFFFu));
    }

    const auto subtle = RecipeGenerator::generate (seed::withMode (value, Mode::subtle));
    const auto chaos = RecipeGenerator::generate (seed::withMode (value, Mode::chaos));

    CHECK (subtle.mode == Mode::subtle);
    CHECK (chaos.mode == Mode::chaos);

    // **And the two really are the same roll** (D-119, generator version 4). Every sub-seed is a function
    // of the lower thirty bits only, so the mode changes the weights and the limits and nothing about the
    // sequence of draws. Until version 3 this was false and the line below was commented out with a note
    // saying so; it is the whole point of the bump that it can be switched on.
    CHECK (subtle.swing == chaos.swing);

    // Round trip through the string, because that is what the dropdown actually produces.
    seed::Parsed parsed;
    REQUIRE (seed::parse (seed::toString (seed::withMode (value, Mode::dirty)), parsed)
               == seed::ParseResult::ok);

    CHECK (seed::modeOf (parsed.value) == Mode::dirty);
    CHECK ((parsed.value & 0x3FFFFFFFu) == (value & 0x3FFFFFFFu));
}
