// Integer contract of the seed engine: hashing, PRNG, and the committed golden reference.
//
// The golden file exists so that a disagreement between MSVC and clang shows up as a handful of numbers
// rather than as a wrong-sounding recipe (docs/DECISIONS.md D-09, D-30). The test recomputes every value
// from the inputs recorded in the file, so it never needs to know how the file was generated.

#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#include "core/Hash.h"
#include "core/Prng.h"
#include "core/Seed.h"

#include <bit>
#include <set>

using namespace shufflefx;

namespace
{

juce::File goldenFile()
{
    return juce::File (SHUFFLEFX_GOLDEN_DIR).getChildFile ("hashes_v1.json");
}

std::uint64_t fromHex64 (const juce::var& v)
{
    return static_cast<std::uint64_t> (v.toString().getHexValue64());
}

std::uint32_t fromHex32 (const juce::var& v)
{
    return static_cast<std::uint32_t> (v.toString().getHexValue64());
}

} // namespace

// -------------------------------------------------------------------------------------------------------
// Hashing
// -------------------------------------------------------------------------------------------------------

TEST_CASE ("splitmix64 matches its published reference values", "[hash]")
{
    // The standard splitmix64 sequence for an initial state of 0.
    CHECK (splitmix64 (0) == 0xE220A8397B1DCDAFULL);
    CHECK (splitmix64 (0x9E3779B97F4A7C15ULL) == 0x6E789E6AA1B965F4ULL);
}

TEST_CASE ("splitmix64 never maps a small input to itself", "[hash]")
{
    for (std::uint64_t i = 0; i < 1000; ++i)
        REQUIRE (splitmix64 (i) != i);
}

TEST_CASE ("splitmix64 avalanches", "[hash]")
{
    // Flipping one input bit should change roughly half the output bits. A weak mixer would make locked
    // modules correlate with each other.
    for (int bit = 0; bit < 64; ++bit)
    {
        const auto a = splitmix64 (0x0123456789ABCDEFULL);
        const auto b = splitmix64 (0x0123456789ABCDEFULL ^ (1ULL << bit));
        const auto differing = std::popcount (a ^ b);

        REQUIRE (differing > 16);
        REQUIRE (differing < 48);
    }
}

TEST_CASE ("fnv1a64 matches its published reference values", "[hash]")
{
    CHECK (fnv1a64 ("") == 0xCBF29CE484222325ULL);
    CHECK (fnv1a64 ("a") == 0xAF63DC4C8601EC8CULL);
    CHECK (fnv1a64 ("foobar") == 0x85944171F73967E8ULL);
}

TEST_CASE ("fnv1a64 treats bytes as unsigned", "[hash]")
{
    // A sign-extended byte would change the hash of any id containing a high byte. No module id has one
    // today, but the contract should not depend on that.
    const char high[] = { static_cast<char> (0x80), '\0' };
    CHECK (fnv1a64 (high) == ((0xCBF29CE484222325ULL ^ 0x80ULL) * 0x100000001B3ULL));
}

TEST_CASE ("subSeed separates modules, purposes and seeds", "[hash]")
{
    const char* const ids[] = { "time", "gate", "filter", "character", "distortion",
                                "noise", "space", "modulation", "delay", "reverb", "glue" };

    std::set<std::uint64_t> seen;

    for (std::uint32_t seedValue : { 0u, 1u, 0xDEADBEEFu })
        for (const auto* id : ids)
            for (std::uint32_t purpose = 0; purpose < 16; ++purpose)
                seen.insert (subSeed (seedValue, id, purpose));

    // 3 seeds x 11 modules x 16 purposes, all distinct.
    CHECK (seen.size() == 3 * 11 * 16);
}

TEST_CASE ("subSeed is not symmetric in seed and purpose", "[hash]")
{
    // The original XOR-based formula satisfied subSeed(a, id, b) == subSeed(b, id, a), so two different
    // seeds produced identical settings for different decisions (docs/DECISIONS.md D-32).
    for (std::uint32_t a = 0; a < 32; ++a)
        for (std::uint32_t b = a + 1; b < 32; ++b)
            REQUIRE (subSeed (a, "gate", b) != subSeed (b, "gate", a));
}

TEST_CASE ("subSeed changes for a one-bit seed change", "[hash]")
{
    CHECK (subSeed (0, "gate", 0) != subSeed (1, "gate", 0));
    CHECK (subSeed (0, "gate", 0) != subSeed (0, "gata", 0));
    CHECK (subSeed (0, "gate", 0) != subSeed (0, "gate", 1));
}

// -------------------------------------------------------------------------------------------------------
// PRNG
// -------------------------------------------------------------------------------------------------------

TEST_CASE ("Pcg32 is reproducible and seed dependent", "[prng]")
{
    Pcg32 a { 12345 };
    Pcg32 b { 12345 };
    Pcg32 c { 12346 };

    bool anyDifference = false;

    for (int i = 0; i < 64; ++i)
    {
        const auto x = a.nextUInt32();
        REQUIRE (x == b.nextUInt32());
        anyDifference = anyDifference || (x != c.nextUInt32());
    }

    CHECK (anyDifference);
}

TEST_CASE ("Pcg32 does not repeat itself quickly", "[prng]")
{
    Pcg32 p { 0 };
    std::set<std::uint32_t> seen;

    for (int i = 0; i < 20000; ++i)
        seen.insert (p.nextUInt32());

    // A few collisions are expected in 20000 draws from 2^32; a broken generator collapses far harder.
    CHECK (seen.size() > 19990);
}

TEST_CASE ("nextBelow stays in range", "[prng]")
{
    Pcg32 p { 0xABCDEF };

    for (std::uint32_t bound : { 1u, 2u, 3u, 7u, 100u, 1000u, 0x7FFFFFFFu, 0xFFFFFFFFu })
        for (int i = 0; i < 2000; ++i)
            REQUIRE (p.nextBelow (bound) < bound);

    CHECK (p.nextBelow (0) == 0);
}

TEST_CASE ("nextBelow is close to uniform", "[prng]")
{
    // 60000 draws into 6 buckets: each bucket should land near 10000. A modulo-biased implementation with
    // an awkward bound drifts well outside this window.
    constexpr int draws = 60000;
    constexpr std::uint32_t bound = 6;

    Pcg32 p { 0x5EED };
    int counts[bound] = {};

    for (int i = 0; i < draws; ++i)
        ++counts[p.nextBelow (bound)];

    for (auto count : counts)
    {
        REQUIRE (count > 9400);
        REQUIRE (count < 10600);
    }
}

TEST_CASE ("nextInRange is inclusive at both ends", "[prng]")
{
    Pcg32 p { 7 };
    bool sawMin = false, sawMax = false;

    for (int i = 0; i < 2000; ++i)
    {
        const auto v = p.nextInRange (10, 13);
        REQUIRE (v >= 10);
        REQUIRE (v <= 13);
        sawMin = sawMin || v == 10;
        sawMax = sawMax || v == 13;
    }

    CHECK (sawMin);
    CHECK (sawMax);
    CHECK (p.nextInRange (5, 5) == 5);
    CHECK (p.nextInRange (9, 4) == 9);    // degenerate range collapses to the minimum
}

// -------------------------------------------------------------------------------------------------------
// Golden reference. This is the test the user runs on Windows.
// -------------------------------------------------------------------------------------------------------

TEST_CASE ("Golden hash file matches this build", "[hash][golden]")
{
    const auto file = goldenFile();
    INFO ("golden file: " << file.getFullPathName());
    REQUIRE (file.existsAsFile());

    juce::var root;
    REQUIRE (juce::JSON::parse (file.loadFileAsString(), root).wasOk());
    REQUIRE (root.getDynamicObject() != nullptr);
    REQUIRE (static_cast<int> (root["format"]) == 1);

    auto* boundsArray = root["prngBoundedBounds"].getArray();
    REQUIRE (boundsArray != nullptr);

    auto* cases = root["hashCases"].getArray();
    REQUIRE (cases != nullptr);
    REQUIRE (cases->size() == 50);

    for (const auto& c : *cases)
    {
        const auto seedValue = fromHex32 (c["seed"]);
        const auto moduleId  = c["moduleId"].toString();
        const auto purpose   = fromHex32 (c["purpose"]);

        INFO ("case seed=" << c["seed"].toString() << " moduleId=" << moduleId
                           << " purpose=" << c["purpose"].toString());

        const auto id = moduleId.toRawUTF8();

        REQUIRE (splitmix64 (seedValue) == fromHex64 (c["splitmix64OfSeed"]));
        REQUIRE (fnv1a64 (id) == fromHex64 (c["fnv1a64OfModuleId"]));
        REQUIRE (splitmix64 (purpose) == fromHex64 (c["splitmix64OfPurpose"]));

        const auto sub = subSeed (seedValue, id, purpose);
        REQUIRE (sub == fromHex64 (c["subSeed"]));

        auto* draws = c["prng"].getArray();
        REQUIRE (draws != nullptr);

        Pcg32 raw { sub };
        for (const auto& expected : *draws)
            REQUIRE (raw.nextUInt32() == fromHex32 (expected));

        auto* bounded = c["prngBounded"].getArray();
        REQUIRE (bounded != nullptr);
        REQUIRE (bounded->size() == boundsArray->size());

        for (int i = 0; i < bounded->size(); ++i)
        {
            Pcg32 p { sub };
            REQUIRE (p.nextBelow (fromHex32 ((*boundsArray)[i])) == static_cast<std::uint32_t> (static_cast<int> ((*bounded)[i])));
        }
    }
}

TEST_CASE ("Golden seed strings match this build", "[seed][golden]")
{
    const auto file = goldenFile();
    REQUIRE (file.existsAsFile());

    juce::var root;
    REQUIRE (juce::JSON::parse (file.loadFileAsString(), root).wasOk());

    auto* entries = root["seedStrings"].getArray();
    REQUIRE (entries != nullptr);
    REQUIRE (entries->size() > 0);

    for (const auto& e : *entries)
    {
        const auto value = fromHex32 (e["value"]);
        const auto text  = e["text"].toString();

        INFO ("seed value " << e["value"].toString() << " -> " << text);

        CHECK (seed::toString (value) == text);
        CHECK (static_cast<int> (seed::modeOf (value)) == static_cast<int> (e["mode"]));
        CHECK (static_cast<int> (seed::checksumOf (value)) == static_cast<int> (e["checksum"]));

        seed::Parsed parsed;
        REQUIRE (seed::parse (text, parsed) == seed::ParseResult::ok);
        CHECK (parsed.value == value);
    }
}
