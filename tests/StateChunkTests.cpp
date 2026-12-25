// State chunk round-trip tests (DESIGN.md 14: "State → JSON → State, byte-identisch").

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "core/UndoHistory.h"
#include "persist/StateChunk.h"

using namespace shufflefx;
using persist::ParseResult;

namespace
{

ChainState makePopulatedState()
{
    ChainState s;
    s.seed = "V2-K7M3-QX9";

    s.overrides.order = { "time", "gate", "filter", "delay", "glue" };

    ModuleOverride filter;
    filter.locked = true;
    filter.params["cutoff"] = 840.0;
    filter.params["resonance"] = 1.25;
    s.overrides.modules["filter"] = filter;

    ModuleOverride reverb;
    reverb.removed = true;
    reverb.locked  = true;
    s.overrides.modules["reverb"] = reverb;

    ModuleOverride noise;
    noise.added  = true;
    noise.locked = true;
    s.overrides.modules["noise"] = noise;

    ModuleOverride gate;
    gate.bypassed = true;
    s.overrides.modules["gate"] = gate;

    return s;
}

} // namespace

TEST_CASE ("Default state survives a JSON round trip", "[state]")
{
    const ChainState original;
    ChainState restored;

    REQUIRE (persist::fromJson (persist::toJson (original), restored) == ParseResult::ok);
    CHECK (restored == original);
}

TEST_CASE ("Populated state survives a JSON round trip", "[state]")
{
    const auto original = makePopulatedState();
    ChainState restored;

    REQUIRE (persist::fromJson (persist::toJson (original), restored) == ParseResult::ok);
    CHECK (restored == original);
}

TEST_CASE ("JSON is canonical: write -> read -> write is byte-identical", "[state]")
{
    const auto original = makePopulatedState();
    const auto json1 = persist::toJson (original);

    ChainState restored;
    REQUIRE (persist::fromJson (json1, restored) == ParseResult::ok);

    const auto json2 = persist::toJson (restored);
    CHECK (json1 == json2);
}

TEST_CASE ("Override values that are not exactly representable still round trip", "[state]")
{
    // The performance controls moved to host parameters (D-80), so the only doubles left in the chunk are
    // the override values - and they are the ones that matter most, because a seed plus its overrides has
    // to reproduce a sound exactly.
    ChainState s;

    ModuleOverride filter;
    filter.params["cutoff"] = 0.1 + 0.2;                 // 0.30000000000000004
    filter.params["resonance"] = -3.14159265358979;
    s.overrides.modules["filter"] = filter;

    ChainState restored;
    REQUIRE (persist::fromJson (persist::toJson (s), restored) == ParseResult::ok);

    const auto& values = restored.overrides.modules.at ("filter").params;
    CHECK_THAT (values.at ("cutoff"),    Catch::Matchers::WithinAbs (0.3, 1.0e-6));
    CHECK_THAT (values.at ("resonance"), Catch::Matchers::WithinAbs (-3.141593, 1.0e-9));

    // And the second pass is exact.
    ChainState again;
    REQUIRE (persist::fromJson (persist::toJson (restored), again) == ParseResult::ok);
    CHECK (again == restored);
}

TEST_CASE ("Memory block round trip matches JSON round trip", "[state]")
{
    const auto original = makePopulatedState();

    juce::MemoryBlock block;
    persist::toMemoryBlock (original, block);
    REQUIRE (block.getSize() > 0);

    ChainState restored;
    REQUIRE (persist::fromMemoryBlock (block.getData(), static_cast<int> (block.getSize()), restored) == ParseResult::ok);
    CHECK (restored == original);
}

TEST_CASE ("Unknown fields are ignored and missing fields get defaults", "[state]")
{
    const juce::String json = R"({
        "version": 1,
        "seed": "V1-ABCD-EFG",
        "amount": 0.5,
        "futureField": { "nested": [1, 2, 3] },
        "overrides": {
            "modules": {
                "delay": { "locked": true, "someNewFlag": 42, "params": { "feedback": 0.3, "label": "not a number" } }
            }
        }
    })";

    ChainState s;
    REQUIRE (persist::fromJson (json, s) == ParseResult::ok);

    CHECK (s.seed == "V1-ABCD-EFG");
    CHECK (s.overrides.order.empty());

    REQUIRE (s.overrides.modules.count ("delay") == 1);
    const auto& delay = s.overrides.modules.at ("delay");
    CHECK (delay.locked);
    CHECK_FALSE (delay.removed);
    REQUIRE (delay.params.size() == 1);
    CHECK (juce::exactlyEqual (delay.params.at ("feedback"), 0.3));
}

TEST_CASE ("Missing version is treated as schema version 1", "[state]")
{
    ChainState s;
    REQUIRE (persist::fromJson (R"({ "seed": "V1-AAAA-AAA" })", s) == ParseResult::ok);
    CHECK (s.seed == "V1-AAAA-AAA");
}

TEST_CASE ("Newer schema version is rejected and leaves defaults", "[state]")
{
    ChainState s = makePopulatedState();
    REQUIRE (persist::fromJson (R"({ "version": 3, "seed": "V9-ZZZZ-ZZZ" })", s)
             == ParseResult::unsupportedVersion);
    CHECK (s == ChainState());
}

TEST_CASE ("A version 1 chunk loads, and its performance controls are ignored", "[state]")
{
    // The five values moved to host parameters (D-80). An old project still carries them; reading them
    // would fight whatever the host restores, and which of the two wins differs per host. So they are
    // dropped the same way any unknown field is, and the rest of the chunk still loads.
    const juce::String json = R"({
        "version": 1,
        "seed": "V1-ABCD-EFG",
        "amount": 0.5, "globalMix": 0.25, "inGain": -6.0, "outGain": 3.0, "width": 150.0,
        "overrides": { "modules": { "delay": { "locked": true } } }
    })";

    ChainState s;
    REQUIRE (persist::fromJson (json, s) == ParseResult::ok);

    CHECK (s.seed == "V1-ABCD-EFG");
    REQUIRE (s.overrides.modules.count ("delay") == 1);
    CHECK (s.overrides.modules.at ("delay").locked);

    // And writing it back produces a version 2 chunk with none of those fields in it.
    const auto written = persist::toJson (s);
    CHECK (written.contains ("\"version\": 2"));

    for (auto* gone : { "amount", "globalMix", "inGain", "outGain", "width" })
    {
        INFO ("field " << gone);
        CHECK_FALSE (written.contains (juce::String ("\"") + gone + "\""));
    }
}

TEST_CASE ("Malformed input is rejected and leaves defaults", "[state]")
{
    ChainState s = makePopulatedState();

    SECTION ("not JSON")
    {
        REQUIRE (persist::fromJson ("this is not json", s) == ParseResult::malformedJson);
        CHECK (s == ChainState());
    }

    SECTION ("JSON but not an object")
    {
        REQUIRE (persist::fromJson ("[1, 2, 3]", s) == ParseResult::malformedJson);
        CHECK (s == ChainState());
    }

    SECTION ("empty memory block")
    {
        REQUIRE (persist::fromMemoryBlock (nullptr, 0, s) == ParseResult::malformedJson);
        CHECK (s == ChainState());
    }
}

TEST_CASE ("Only deviations are written for module overrides", "[state]")
{
    ChainState s;
    ModuleOverride plain;                 // nothing set
    s.overrides.modules["space"] = plain;

    const auto json = persist::toJson (s);
    CHECK (json.contains ("\"space\""));
    CHECK_FALSE (json.contains ("\"locked\""));
    CHECK_FALSE (json.contains ("\"params\""));
}

TEST_CASE ("INSTANT is saved with the project and is no undo step", "[state][machine]")
{
    auto state = makePopulatedState();
    state.instantSpin = true;

    ChainState loaded;
    REQUIRE (persist::fromJson (persist::toJson (state), loaded) == ParseResult::ok);
    CHECK (loaded.instantSpin);

    // A project from before the switch.
    auto old = juce::JSON::parse (persist::toJson (state));
    old.getDynamicObject()->removeProperty ("instantSpin");
    REQUIRE (persist::fromJson (juce::JSON::toString (old), loaded) == ParseResult::ok);
    CHECK (! loaded.instantSpin);
    CHECK (loaded == state);

    UndoHistory history;
    history.reset (loaded);
    history.record (state);
    CHECK (! history.canUndo());
}
