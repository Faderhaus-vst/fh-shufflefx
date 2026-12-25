#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "core/Seed.h"

namespace shufflefx::delta
{

/** The override delta that turns a seed string into a modified seed (DESIGN.md 4.1, 10.6).

    The layout is written out in `docs/SEED_FORMAT.md` and is **frozen once a seed has been shared**. What
    goes in is decided by one question - does it change the sound? - and the answer is in that document
    field by field (D-117). Locks stay out because a lock does not sound; bypass stays out because it is
    project state and never in a seed (D-29.4); a re-roll is resolved into plain values on the way in,
    because a counter means something different after a generator version bump and a shared seed must not
    quietly change with one.

    Encoding and decoding both quantise against `ModulePanel::editRange`'s rule rather than the range the
    generator draws from (D-114): the panel's slider reaches further, and a value out there has no index in
    the recipe's own quantisation. That is also why they must be given the **same** recipe - the one the
    seed generates before any override is applied. */

/** Everything that can go wrong with a delta. Rejected, never repaired - a half-accepted delta is a chain
    nobody can name (DESIGN.md 12.5). */
enum class ParseResult
{
    ok,
    badVersion,        ///< a format version this build does not know
    badCharacter,      ///< something outside the Crockford alphabet
    badLength,         ///< the bits ran out before a section was finished
    badChecksum,
    badField           ///< a module or parameter id that does not exist
};

/** The value range a delta quantises a parameter over. Wider than `paramRange` for the reason in D-114.

    Lives here rather than in the panel because the format depends on it: the GUI can be rewritten, the
    encoding cannot. `ModulePanel::editRange` forwards to this. */
Range editRange (const Recipe& recipe, ModuleId module, int index) noexcept;

/** This document's version, written into every delta. Version 2 (D-134): the rate lists grew from eight to
    eleven options. Version 3 (D-135): filter type, delay time and modulation rate grew by options set by
    hand. Version 4 (D-145): room for eight reels with every value changed, and the slot count of Time. Older
    deltas are still read, each over the lists and widths of its own time. */
inline constexpr int formatVersion = 4;

/** The delta body, without the leading `*`. Empty when there is nothing to say.

    `generated` is the chain as it stands: generated under `overrides::locksFor` and put in order. Which
    modules were added or taken out is read from it, against what the seed alone draws (D-145). */
juce::String encode (const Recipe& generated, const Overrides& stored, int asVersion = formatVersion);

/** Reads a delta body onto `out`, which must already carry the structure section's effect - see
    `fromString`, which does both halves in the right order. */
ParseResult decode (const juce::String& body, const Recipe& generated, Overrides& out);

/** The whole string: `V3-K7M3-QXE` when nothing differs, `V3-K7M3-QXE*7FA2C1` when something does. */
juce::String toString (std::uint32_t seedValue, const Recipe& generated, const Overrides& stored,
                     int asVersion = formatVersion);

/** The other direction, and the only entry point that gets the order right: the structure section decides
    which modules the recipe has, so it is read before the recipe is generated, and everything else is read
    against that recipe. */
struct Parsed
{
    std::uint32_t seedValue = 0;
    int generatorVersion = currentGeneratorVersion;
    Overrides overrides;
    bool hadDelta = false;
};

seed::ParseResult fromString (const juce::String& text, Parsed& out, ParseResult& deltaResult);


} // namespace shufflefx::delta
