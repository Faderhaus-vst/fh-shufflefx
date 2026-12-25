#pragma once

#include <juce_core/juce_core.h>

#include <algorithm>
#include <map>
#include <vector>

/** What the user changed on top of the seed (DESIGN.md 10.1, 10.2).

    Its own file because it is a structure with its own rules, used from the generator, the engine, the
    persistence layer, the delta encoder and four GUI classes - and because CLAUDE.md 3 has named it as one
    since the skeleton, while it lived inside `ChainState.h` until 2026-09-14 (D-94). What the rules *do*
    is in `core/OverrideRules.h`; this is only the data. */

namespace shufflefx
{

/** Deviations of one module from what the seed would produce (DESIGN.md 10.1, 10.2).
    Only deviations are stored; a default-constructed ModuleOverride means "as rolled by the seed". */
struct ModuleOverride
{
    bool locked   = false;   // HOLD: stays through every shuffle (DESIGN.md 10.2)
    bool removed  = false;   // taken out by hand, for this result (D-142)

    /** In the chain by hand although the seed alone would not draw it - put in with ADD MODULE, or brought
        back by RESTORE (D-144). **Not a lock** (D-145): it is there for this result, and the next shuffle
        rolls its reel like any other. */
    bool added = false;

    /** A hold that was let go within the same result (D-145). The module still plays what it held, because
        letting go must not change what is heard; the next shuffle rolls it. */
    bool released = false;

    bool bypassed = false;   // project state only, never in the seed, cleared on shuffle (D-29.4)

    /** User-set parameter values, keyed by parameter id. Stores the *set* value, not the amount-scaled
        one (DESIGN.md 9.2). */
    std::map<juce::String, double> params;

    /** How often this module has been re-rolled from the panel (DESIGN.md 10.5).

        A counter rather than a stored set of values: the roll is a pure function of seed, module and
        purpose, so the count is enough to reproduce it, and it survives a save and reload for the same
        reason the seed does. Zero means the values the generator itself drew. */
    int rerollCount = 0;

    /** The place in the chain a lock holds, counted from the top without Glue; -1 when none is held.

        Written when the lock is set and when the user drags a module, and kept through every shuffle. The
        position of the previous recipe is not enough: it was clamped whenever a shorter chain came up and
        never went back, so a locked module crept towards the top (third listening test, D-137). */
    int place = -1;

    bool operator== (const ModuleOverride& o) const
    {
        if (locked != o.locked || removed != o.removed || added != o.added || released != o.released || bypassed != o.bypassed
            || rerollCount != o.rerollCount || place != o.place || params.size() != o.params.size())
            return false;

        return std::equal (params.begin(), params.end(), o.params.begin(),
                           [] (const auto& a, const auto& b)
                           {
                               return a.first == b.first && juce::exactlyEqual (a.second, b.second);
                           });
    }

    bool operator!= (const ModuleOverride& o) const { return ! (*this == o); }
};

/** Everything the user changed on top of the seed. */
struct Overrides
{
    std::vector<juce::String> order;                  // empty = chain order from the recipe
    std::map<juce::String, ModuleOverride> modules;   // keyed by module id ("time", "gate", ...)

    bool operator== (const Overrides&) const = default;
};

/** The key a Time slot field is stored under: `slotKey (0, "mode")` is the "slot0" entry for its mode (D-15).
    One place that spells it, so the panel does not carry the key as a literal of its own. */
inline juce::String slotKey (int slot, const char* field)
{
    return "slot" + juce::String (slot) + "." + field;
}

} // namespace shufflefx
