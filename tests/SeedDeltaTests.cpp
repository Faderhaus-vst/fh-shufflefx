// The modified-seed delta (DESIGN.md 4.1, 10.6, docs/SEED_FORMAT.md, D-117).
//
// The claim the whole feature rests on is one sentence from the phase's acceptance: an edited seed can be
// copied, pasted into a second instance, and sounds identical. So the tests are round trips - not "does it
// encode", but "does what comes back out produce the same chain".

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/SeedDelta.h"

using namespace shufflefx;

namespace
{

/** The chain a seed and a set of overrides actually produce - what the engine is handed. Comparing these
    is comparing the sound, which is what a shared seed promises. */
Recipe chainFor (std::uint32_t seedValue, const Overrides& stored)
{
    auto recipe = RecipeGenerator::generate (seedValue, overrides::locksFor (stored, Recipe {}));
    overrides::applyOrder (recipe, stored);

    return overrides::applyTo (recipe, stored);
}

/** A seed whose recipe has at least `count` modules besides Glue. Walked in order rather than picked, so
    the test does not depend on one that happens to work today. */
std::uint32_t seedWithChain (int count)
{
    for (std::uint32_t value = 1; value < 256; ++value)
    {
        const auto recipe = RecipeGenerator::generate (value);
        auto found = 0;

        for (int i = 0; i < recipe.orderLength; ++i)
            if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
                ++found;

        if (found >= count)
            return value;
    }

    return 1;
}

/** A ranged parameter of `module`, and a value for it that the seed did not roll.

    Not index 0: in several modules that is a choice (Gate Shape, Filter Type), and a choice set to a
    fractional value rounds straight back to what was already there - so the delta comes out empty and a
    test written on it proves nothing. Two of these started that way. */
int rangedParamOf (ModuleId module)
{
    const auto table = paramTable (module);

    for (int i = 0; i < table.count; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            return i;

    return -1;
}

double differentValueFor (const Recipe& recipe, ModuleId module, int index)
{
    const auto range = paramRange (recipe, module, index);
    const auto rolled = paramValue (recipe, module, index);
    const auto middle = (range.minimum + range.maximum) * 0.5;

    // Far enough from the rolled value that twelve bits cannot round it back.
    return std::abs (middle - rolled) > (range.maximum - range.minimum) * 0.1
             ? middle
             : range.minimum + (range.maximum - range.minimum) * 0.15;
}

ModuleId firstWithParams (const Recipe& recipe)
{
    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto module = static_cast<ModuleId> (recipe.order[i]);

        // Not a colour module: its macros span 0..1 already, so no value lies beyond what is drawn (D-142).
        if (module != ModuleId::glue && module != ModuleId::time && ! isColourModule (module)
            && paramTable (module).count > 0)
            return module;
    }

    return ModuleId::glue;
}

} // namespace

TEST_CASE ("Nothing changed means no delta at all", "[delta]")
{
    // A plain seed must stay a plain seed. A trailing "*" on an untouched chain would make every copy look
    // like an edit.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);

    CHECK (delta::encode (recipe, Overrides {}).isEmpty());
    CHECK (delta::toString (value, recipe, Overrides {}) == seed::toString (value));
    CHECK (! delta::toString (value, recipe, Overrides {}).contains ("*"));
}

TEST_CASE ("A moved slider survives the round trip", "[delta]")
{
    // The typical edit, and the one the twelve-character target in DESIGN 10.6 is about.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);
    const auto module = firstWithParams (recipe);

    REQUIRE (module != ModuleId::glue);

    const auto table = paramTable (module);
    auto index = -1;

    for (int i = 0; i < table.count; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            index = i;

    REQUIRE (index >= 0);

    // A value outside the range the generator draws from - the case the wider slider exists for (D-114),
    // and the one a delta quantised over `paramRange` would silently pull back to the edge.
    const auto drawn = paramRange (recipe, module, index);
    const auto edit = delta::editRange (recipe, module, index);
    const auto wanted = (drawn.maximum + edit.maximum) * 0.5;

    REQUIRE (wanted > drawn.maximum);

    Overrides stored;
    overrides::setParam (stored, module, table.specs[index].name, wanted);

    const auto text = delta::toString (value, recipe, stored);
    INFO (text << " (" << text.length() << " characters)");

    CHECK (text.contains ("*"));

    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    REQUIRE (delta::fromString (text, parsed, deltaResult) == seed::ParseResult::ok);
    REQUIRE (deltaResult == delta::ParseResult::ok);

    CHECK (parsed.seedValue == value);
    CHECK (parsed.hadDelta);

    // The value comes back close enough that the chain is the same chain. Twelve bits over the edit range
    // is finer than the thousand-and-twenty-four steps the recipe itself has.
    const auto& returned = parsed.overrides.modules[info (module).id].params;
    REQUIRE (returned.count (table.specs[index].name) == 1);

    const auto back = returned.at (table.specs[index].name);
    const auto tolerance = (edit.maximum - edit.minimum) / 4095.0;

    INFO ("wanted " << wanted << ", got " << back << ", tolerance " << tolerance);
    CHECK (std::abs (back - wanted) <= tolerance);

    // And it is still outside what the generator could have drawn, which is the whole point.
    CHECK (back > drawn.maximum);
}

TEST_CASE ("A typical edit fits in twelve characters", "[delta]")
{
    // The target in DESIGN 10.6, measured rather than asserted in prose. Stated as the two cases that are
    // actually typical: one slider, and one module taken out.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);
    const auto module = firstWithParams (recipe);

    REQUIRE (module != ModuleId::glue);

    const auto index = rangedParamOf (module);
    REQUIRE (index >= 0);

    Overrides oneSlider;
    overrides::setParam (oneSlider, module, paramTable (module).specs[index].name,
                         differentValueFor (recipe, module, index));

    const auto slider = delta::encode (recipe, oneSlider);
    INFO ("one slider: " << slider << " (" << slider.length() << ")");
    CHECK (slider.length() <= 12);

    Overrides oneRemoval;
    overrides::remove (oneRemoval, module);

    const auto removal = delta::encode (RecipeGenerator::generate (value, overrides::locksFor (oneRemoval, recipe)), oneRemoval);
    CHECK (removal.isNotEmpty());
    INFO ("one removal: " << removal << " (" << removal.length() << ")");
    CHECK (removal.length() <= 12);
}

TEST_CASE ("Structure, slots and order all come back", "[delta]")
{
    // Everything the format carries, in one string, checked as the chain it produces rather than as bits.
    const auto value = seedWithChain (3);
    auto recipe = RecipeGenerator::generate (value);

    Overrides stored;

    // Take one module out and put another in.
    const auto present = firstWithParams (recipe);
    REQUIRE (present != ModuleId::glue);

    overrides::remove (stored, present);

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);

        if (! recipe.isActive (module) && module != ModuleId::glue && module != ModuleId::time)
        {
            overrides::add (stored, recipe, module);
            break;
        }
    }

    // Drag the chain around.
    auto rebuilt = RecipeGenerator::generate (value, overrides::locksFor (stored, recipe));

    for (int i = 0; i < rebuilt.orderLength; ++i)
        if (static_cast<ModuleId> (rebuilt.order[i]) != ModuleId::glue)
        {
            overrides::reorder (stored, rebuilt, static_cast<ModuleId> (rebuilt.order[i]), 9);
            break;
        }

    overrides::applyOrder (rebuilt, stored);

    const auto text = delta::toString (value, rebuilt, stored);
    INFO (text << " (" << text.length() << " characters)");

    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    REQUIRE (delta::fromString (text, parsed, deltaResult) == seed::ParseResult::ok);
    REQUIRE (deltaResult == delta::ParseResult::ok);

    // The chain the receiver builds must be the chain the sender had.
    const auto sent = chainFor (value, stored);
    const auto received = chainFor (parsed.seedValue, parsed.overrides);

    CHECK (received.orderLength == sent.orderLength);

    for (int i = 0; i < sent.orderLength; ++i)
    {
        INFO ("position " << i);
        CHECK (received.order[i] == sent.order[i]);
    }

    for (int m = 0; m < numModules; ++m)
    {
        INFO (info (static_cast<ModuleId> (m)).id);
        CHECK (received.isActive (static_cast<ModuleId> (m))
                 == sent.isActive (static_cast<ModuleId> (m)));
    }
}

TEST_CASE ("A re-roll is resolved into values, not a counter", "[delta]")
{
    // D-117, point two. A counter means something different after a generator version bump, so the encoder
    // writes what came out instead. The check is that the receiver's chain matches without ever seeing the
    // count.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);
    const auto module = firstWithParams (recipe);

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::reroll (stored, module);

    const auto text = delta::toString (value, recipe, stored);

    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    REQUIRE (delta::fromString (text, parsed, deltaResult) == seed::ParseResult::ok);
    REQUIRE (deltaResult == delta::ParseResult::ok);

    // No counter travelled.
    CHECK (parsed.overrides.modules[info (module).id].rerollCount == 0);

    // The values did. Compared through `paramValue` on both chains, which is what the engine reads.
    const auto sent = chainFor (value, stored);
    const auto received = chainFor (parsed.seedValue, parsed.overrides);

    const auto table = paramTable (module);
    auto differing = 0;

    for (int p = 0; p < table.count; ++p)
    {
        if (table.specs[p].kind == ParamKind::choice)
        {
            CHECK (received.param (module, p) == sent.param (module, p));
            continue;
        }

        const auto a = paramValue (sent, module, p);
        const auto b = paramValue (received, module, p);
        // The range of what was sent: a re-roll may change the type, and with it the range a cutoff or a
        // decay is quantised over.
        const auto range = delta::editRange (sent, module, p);

        INFO (table.specs[p].name << ": sent " << a << ", received " << b);
        CHECK (std::abs (a - b) <= (range.maximum - range.minimum) / 4095.0);

        if (! juce::exactlyEqual (a, paramValue (recipe, module, p)))
            ++differing;
    }

    // The re-roll actually changed something, or this test would pass on a delta that carried nothing.
    INFO (differing << " parameters differ from the seed's own draw");
    CHECK (differing > 0);
}

TEST_CASE ("A lock does not travel", "[delta]")
{
    // D-117, point one: a lock does not sound, it decides what a future shuffle does. What it holds is in
    // `params` and travels there.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);
    const auto module = firstWithParams (recipe);

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::toggleLock (stored, recipe, recipe, module);

    // Locking stores the rolled values, which equal the seed's own - so there is nothing to say.
    CHECK (delta::encode (recipe, stored).isEmpty());

    // With a value actually changed, the value travels and the lock does not.
    const auto index = rangedParamOf (module);
    REQUIRE (index >= 0);

    overrides::setParam (stored, module, paramTable (module).specs[index].name,
                         differentValueFor (recipe, module, index));

    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    REQUIRE (delta::fromString (delta::toString (value, recipe, stored), parsed, deltaResult)
               == seed::ParseResult::ok);
    REQUIRE (deltaResult == delta::ParseResult::ok);

    CHECK (! parsed.overrides.modules[info (module).id].locked);
    CHECK (parsed.overrides.modules[info (module).id].params.count (paramTable (module).specs[index].name)
             == 1);
}

TEST_CASE ("A broken delta is refused, not repaired", "[delta]")
{
    // DESIGN 12.5, applied to the delta: a half-accepted one is a chain nobody can name.
    const auto value = seedWithChain (2);
    const auto recipe = RecipeGenerator::generate (value);
    const auto module = firstWithParams (recipe);

    const auto index = rangedParamOf (module);
    REQUIRE (index >= 0);

    Overrides stored;
    overrides::setParam (stored, module, paramTable (module).specs[index].name,
                         differentValueFor (recipe, module, index));

    const auto good = delta::toString (value, recipe, stored);
    REQUIRE (good.contains ("*"));

    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    const auto body = good.fromFirstOccurrenceOf ("*", false, false);

    // One character changed in the middle: the checksum catches it. Not the first character - those bits
    // are the format version, and the decoder says so before it gets as far as the checksum, which is the
    // more useful answer and what the first version of this check tripped over.
    const auto middle = good.indexOfChar ('*') + 1 + body.length() / 2;
    const auto flipped = good.replaceSection (middle, 1, good[middle] == '0' ? "1" : "0");

    delta::fromString (flipped, parsed, deltaResult);
    INFO ("flipped: " << flipped);
    CHECK (deltaResult == delta::ParseResult::badChecksum);

    // A version this build does not know is refused as that, not as a bad checksum: the first three bits
    // are the format version and nothing after them can be trusted to mean what it says.
    const auto otherVersion = seed::toString (value) + "*" + juce::String::charToString (
        juce::juce_wchar (seed::alphabet[28])) + body.substring (1);

    delta::fromString (otherVersion, parsed, deltaResult);
    INFO ("other version: " << otherVersion);
    CHECK (deltaResult == delta::ParseResult::badVersion);

    // Cut short: the bits run out.
    delta::fromString (good.dropLastCharacters (3), parsed, deltaResult);
    CHECK ((deltaResult == delta::ParseResult::badLength
              || deltaResult == delta::ParseResult::badChecksum));

    // A character outside the alphabet.
    delta::fromString (seed::toString (value) + "*" + body.substring (1) + "U", parsed, deltaResult);
    CHECK (deltaResult == delta::ParseResult::badCharacter);

    // A seed that does not parse is refused before the delta is even looked at.
    CHECK (delta::fromString ("nonsense*ABCD", parsed, deltaResult) != seed::ParseResult::ok);
}
