#include "core/OverrideRules.h"

#include <algorithm>

namespace shufflefx::overrides
{

namespace
{

int positionOf (const Recipe& recipe, ModuleId module) noexcept
{
    for (int i = 0; i < recipe.orderLength; ++i)
        if (recipe.order[i] == static_cast<std::uint8_t> (module))
            return i;

    return -1;
}

/** The place of a module in the chain, counted from the top without Glue; -1 when it is not in it. */
int placeOf (const Recipe& recipe, ModuleId module) noexcept
{
    auto place = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto entry = static_cast<ModuleId> (recipe.order[i]);

        if (entry == module)
            return module == ModuleId::glue ? -1 : place;

        if (entry != ModuleId::glue)
            ++place;
    }

    return -1;
}

const ModuleOverride* find (const Overrides& stored, ModuleId module)
{
    const auto entry = stored.modules.find (info (module).id);
    return entry == stored.modules.end() ? nullptr : &entry->second;
}

} // namespace

RecipeGenerator::Locks locksFor (const Overrides& stored, const Recipe& previous)
{
    RecipeGenerator::Locks locks;

    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto* entry = find (stored, module);

        if (entry == nullptr)
            continue;

        // A released hold is still in this result exactly as it was held; the shuffle is what drops it.
        locks.locked[i] = entry->locked || entry->released;
        locks.added[i] = entry->added;
        locks.removed[i] = entry->removed;

        // The place the lock holds; without one yet, where the module is now.
        if (locks.locked[i])
            locks.position[i] = entry->place >= 0 ? entry->place : positionOf (previous, module);
    }

    return locks;
}

Overrides afterShuffle (const Overrides& stored)
{
    Overrides result;

    // The hand-dragged order goes (D-142, reversing D-116): a shuffle orders the unlocked modules anew.
    // What the user wants to keep where it is, they lock - and a lock carries its own place, which a drag
    // writes (D-137), so a locked module stays exactly where it was dragged to.

    //
    // **Only a held reel survives a spin** (D-145), with its values and its place. A removal ends with it
    // (D-142), and so does a module put in by hand: its reel stays on the machine and is rolled like the
    // others. Bypass is project state and is cleared (DESIGN.md 10.2, D-29.4), and values set by hand on a
    // reel that was not held go with it - keeping them would be a shuffle of everything except the part
    // the user had touched.
    for (const auto& [id, entry] : stored.modules)
        if (entry.locked && ! entry.removed)
        {
            auto& kept = result.modules[id];
            kept.locked = true;
            kept.params = entry.params;
            kept.place = entry.place;
        }

    return result;
}

Overrides forSeedLoad (const Overrides& stored, const Overrides& loaded)
{
    // The same hold a shuffle gives: locks keep their values, unlocked edits and bypass go. A seed string
    // carries no locks (D-117), so a lock is only kept by not letting the pasted string overwrite it.
    auto result = loaded;

    for (const auto& [id, entry] : afterShuffle (stored).modules)
        result.modules[id] = entry;

    return result;
}

bool lockWasHonoured (const Overrides& stored, const Recipe& previous, const Recipe& result,
                      ModuleId module)
{
    const auto* entry = find (stored, module);

    if (entry == nullptr || ! entry->locked)
        return true;      // nothing was asked for, so nothing was denied

    // Glue is the documented exception: it is the last link and a lock on its position is ignored, which
    // is not a broken promise but a rule that was never up for negotiation (D-42, D-113).
    if (module == ModuleId::glue)
        return true;

    const auto asked = positionOf (previous, module);
    return asked < 0 || asked == positionOf (result, module);
}

void remove (Overrides& stored, ModuleId module)
{
    auto& entry = stored.modules[info (module).id];

    entry.removed = true;
    entry.added = false;
    entry.released = false;
    entry.locked = false;   // a removed module holds nothing; the removal itself ends with the next shuffle
    entry.place = -1;

    // The values go with it. They described a module that is no longer in the chain, and keeping them
    // would quietly reapply them if it ever came back.
    entry.params.clear();
}

void add (Overrides& stored, const Recipe& current, ModuleId module)
{
    auto& entry = stored.modules[info (module).id];

    // Everything else about it starts fresh. No values are stored: they come from the sub-seed every time,
    // which is what makes adding the same module twice give the same result (DESIGN.md 10.5).
    entry = {};
    entry.added = true;

    // The new reel stands at the right end, before Glue, and nothing else moves (D-145). That is a place
    // chosen by hand, so it is written down as one. A module taken out keeps its place in the list.
    if (stored.order.empty())
        for (int i = 0; i < current.orderLength; ++i)
            if (static_cast<ModuleId> (current.order[i]) != ModuleId::glue)
                stored.order.push_back (info (static_cast<ModuleId> (current.order[i])).id);

    const auto id = juce::String (info (module).id);
    stored.order.erase (std::remove (stored.order.begin(), stored.order.end(), id), stored.order.end());
    stored.order.push_back (id);
}

void restore (Overrides& stored, std::uint32_t seed, const Recipe& current, ModuleId module)
{
    const auto found = stored.modules.find (juce::String (info (module).id));

    if (found == stored.modules.end() || ! found->second.removed)
        return;

    found->second.removed = false;

    if (! RecipeGenerator::generate (seed, locksFor (stored, current)).isActive (module))
        found->second.added = true;
    else if (found->second == ModuleOverride {})
        stored.modules.erase (found);   // nothing is left that differs from the seed
}

namespace
{

/** Lets go of one hold without changing what is heard (D-145). When the seed alone plays the module the
    same way, nothing is left behind; otherwise it stays as `released` until the next shuffle. */
void release (Overrides& stored, const Recipe& rolled, const Recipe& effective, ModuleId module)
{
    const auto id = juce::String (info (module).id);
    const auto plays = [&] (const Overrides& candidate)
    {
        auto recipe = RecipeGenerator::generate (rolled.seed, locksFor (candidate, rolled));
        recipe.generatorVersion = rolled.generatorVersion;
        applyOrder (recipe, candidate);
        return applyTo (recipe, candidate);
    };

    auto without = stored;
    auto& bare = without.modules[id];
    bare.locked = bare.released = false;
    bare.place = -1;
    bare.params.clear();

    const auto now = plays (without);
    auto same = now.orderLength == effective.orderLength && now.slotCount == effective.slotCount;

    for (int i = 0; same && i < now.orderLength; ++i)
        same = now.order[i] == effective.order[i];

    for (int m = 0; same && m < numModules; ++m)
    {
        const auto each = static_cast<ModuleId> (m);

        for (int p = 0; same && p < paramTable (each).count; ++p)
            same = juce::exactlyEqual (paramValue (now, each, p), paramValue (effective, each, p))
                && now.param (each, p) == effective.param (each, p);
    }

    for (int i = 0; same && i < now.slotCount; ++i)
        same = now.slots[i] == effective.slots[i];

    if (same)
    {
        if (bare == ModuleOverride {})
            without.modules.erase (id);

        stored = without;
        return;
    }

    auto& entry = stored.modules[id];
    entry.locked = false;
    entry.released = true;
}

} // namespace

void toggleLock (Overrides& stored, const Recipe& rolled, const Recipe& effective, ModuleId module)
{
    auto& entry = stored.modules[info (module).id];

    if (entry.locked)
    {
        release (stored, rolled, effective, module);
        return;
    }

    entry.locked = true;

    if (! entry.released)
        entry.place = -1;      // taken from the rolled chain by `holdLocks`

    entry.released = false;

    // The values, so the padlock holds the sound and not only the name (DESIGN.md 10.2).
    captureValues (stored, effective, module);
}

void captureValues (Overrides& stored, const Recipe& current, ModuleId module)
{
    auto& entry = stored.modules[info (module).id];

    if (module == ModuleId::time)
    {
        // How many slots, too: a new seed may draw one where the locked Time had two, and the lock would
        // then hold half its sound (D-134). Read back first by `applyTo`.
        entry.params["slots"] = current.slotCount;

        for (int slot = 0; slot < current.slotCount; ++slot)
        {
            const auto& source = current.slots[slot];
            const auto prefix = "slot" + juce::String (slot) + ".";

            entry.params[prefix + "mode"] = source.mode;
            entry.params[prefix + "position"] = source.position;
            entry.params[prefix + "length"] = source.length;
            entry.params[prefix + "every"] = source.every;
            entry.params[prefix + "speed"] = source.speed;
            entry.params[prefix + "smooth"] = source.smooth;
        }

        return;
    }

    const auto table = paramTable (module);

    for (int p = 0; p < table.count; ++p)
        entry.params[table.specs[p].name] = table.specs[p].kind == ParamKind::choice
                                              ? static_cast<double> (current.param (module, p))
                                              : paramValue (current, module, p);
}

bool holdLocks (Overrides& stored, const Recipe& rolled, const Recipe& effective)
{
    auto changed = false;

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);
        const auto found = stored.modules.find (juce::String (info (module).id));

        if (found == stored.modules.end())
            continue;

        // `rolled`, not `effective`: a bypassed module is inactive in the effective recipe and still has
        // its values there.
        if (! found->second.locked || found->second.removed || ! rolled.isActive (module))
            continue;

        // And the place, for a lock that has none yet - one locked while bypassed.
        if (found->second.place < 0 && module != ModuleId::glue)
        {
            found->second.place = placeOf (rolled, module);
            changed = changed || found->second.place >= 0;
        }

        Overrides full;
        captureValues (full, effective, module);

        for (const auto& [name, value] : full.modules[juce::String (info (module).id)].params)
            if (found->second.params.find (name) == found->second.params.end())
            {
                found->second.params[name] = value;
                changed = true;
            }
    }

    return changed;
}

bool isLocked (const Overrides& stored, ModuleId module)
{
    const auto* entry = find (stored, module);
    return entry != nullptr && entry->locked;
}

// --- the four things the panel does --------------------------------------------------------------------

void setParam (Overrides& stored, ModuleId module, const juce::String& name, double value)
{
    stored.modules[juce::String (info (module).id)].params[name] = value;
}

void clearParam (Overrides& stored, ModuleId module, const juce::String& name)
{
    const auto found = stored.modules.find (juce::String (info (module).id));

    if (found != stored.modules.end())
        found->second.params.erase (name);
}

void reset (Overrides& stored, ModuleId module)
{
    const auto found = stored.modules.find (juce::String (info (module).id));

    if (found == stored.modules.end())
        return;

    found->second.params.clear();
    found->second.rerollCount = 0;
    found->second.bypassed = false;
}

void toggleBypass (Overrides& stored, ModuleId module)
{
    auto& entry = stored.modules[juce::String (info (module).id)];
    entry.bypassed = ! entry.bypassed;
}

void reroll (Overrides& stored, ModuleId module)
{
    auto& entry = stored.modules[juce::String (info (module).id)];

    ++entry.rerollCount;
    entry.params.clear();
}

void reorder (Overrides& stored, const Recipe& current, ModuleId module, int toIndex)
{
    if (module == ModuleId::glue)
        return;                       // Glue is always last and cannot be moved (CLAUDE.md).

    // The order as it stands now, without Glue - it is appended at the end and never moves.
    std::vector<ModuleId> chain;

    for (int i = 0; i < current.orderLength; ++i)
    {
        const auto entry = static_cast<ModuleId> (current.order[i]);

        if (entry != ModuleId::glue)
            chain.push_back (entry);
    }

    const auto from = std::find (chain.begin(), chain.end(), module);

    if (from == chain.end())
        return;

    auto target = juce::jlimit (0, static_cast<int> (chain.size()), toIndex);
    const auto fromIndex = static_cast<int> (std::distance (chain.begin(), from));

    // Taking it out first shifts everything after it one to the left, so an insertion point beyond its old
    // place means one less than it said.
    if (fromIndex < target)
        --target;

    chain.erase (from);
    chain.insert (chain.begin() + juce::jlimit (0, static_cast<int> (chain.size()), target), module);

    stored.order.clear();

    for (const auto entry : chain)
        stored.order.push_back (juce::String (info (entry).id));

    // A drag is the user saying where things go, so every lock holds the place it has after it (D-137).
    for (size_t i = 0; i < chain.size(); ++i)
    {
        const auto held = stored.modules.find (juce::String (info (chain[i]).id));

        if (held != stored.modules.end() && (held->second.locked || held->second.released))
            held->second.place = static_cast<int> (i);
    }
}

namespace
{

/** Puts every locked module on the place its lock holds (D-137).

    Last, after the generator and after a dragged order, because both move things: the generator shuffles
    the rest and applies its precedence rules, and a dragged order names only the modules it knew. The
    others keep their order among themselves and fill the places around the locked ones. A chain shorter
    than a held place puts the module at its end - and the place is not forgotten, so it is back where it
    was as soon as the chain is long enough again. */
void pinLocks (Recipe& recipe, const Overrides& stored)
{
    struct Held { int place; std::uint8_t module; };
    std::vector<Held> held;
    std::vector<std::uint8_t> chain;

    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto module = static_cast<ModuleId> (recipe.order[i]);

        if (module == ModuleId::glue)
            continue;

        const auto* entry = find (stored, module);

        if (entry != nullptr && (entry->locked || entry->released) && ! entry->removed && entry->place >= 0)
            held.push_back ({ entry->place, recipe.order[i] });
        else
            chain.push_back (recipe.order[i]);
    }

    if (held.empty())
        return;

    std::stable_sort (held.begin(), held.end(), [] (const Held& a, const Held& b) { return a.place < b.place; });

    for (const auto& entry : held)
        chain.insert (chain.begin() + juce::jlimit (0, static_cast<int> (chain.size()), entry.place), entry.module);

    auto write = 0;

    for (const auto module : chain)
        recipe.order[write++] = module;

    if (recipe.isActive (ModuleId::glue))
        recipe.order[write++] = static_cast<std::uint8_t> (ModuleId::glue);

    recipe.orderLength = static_cast<std::uint8_t> (write);
}

void applyDraggedOrder (Recipe& recipe, const Overrides& stored)
{
    if (stored.order.empty())
        return;

    std::vector<std::uint8_t> result;

    // The user's order first, for whatever the seed actually drew this time (D-116).
    for (const auto& id : stored.order)
        for (int m = 0; m < numModules; ++m)
        {
            const auto module = static_cast<ModuleId> (m);

            if (module != ModuleId::glue && id == info (module).id && recipe.isActive (module))
                result.push_back (static_cast<std::uint8_t> (m));
        }

    // Then anything active the stored order does not name - a module the last chain did not have.
    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto entry = recipe.order[i];

        if (static_cast<ModuleId> (entry) == ModuleId::glue)
            continue;

        if (std::find (result.begin(), result.end(), entry) == result.end())
            result.push_back (entry);
    }

    if (recipe.isActive (ModuleId::glue))
        result.push_back (static_cast<std::uint8_t> (ModuleId::glue));

    recipe.orderLength = static_cast<std::uint8_t> (juce::jmin (static_cast<int> (result.size()),
                                                                numModules));

    for (int i = 0; i < recipe.orderLength; ++i)
        recipe.order[i] = result[static_cast<size_t> (i)];
}

} // namespace

void applyOrder (Recipe& recipe, const Overrides& stored)
{
    applyDraggedOrder (recipe, stored);
    pinLocks (recipe, stored);
}

void unlockAll (Overrides& stored, const Recipe& rolled, const Recipe& effective)
{
    // Only the holds, one after the other. What is in the chain, in which order and with which values is
    // what the user hears now, and the button says nothing about that (D-145).
    for (int m = 0; m < numModules; ++m)
        if (isLocked (stored, static_cast<ModuleId> (m)))
            release (stored, rolled, effective, static_cast<ModuleId> (m));
}

int lockedCount (const Overrides& stored)
{
    auto count = 0;

    for (const auto& [id, entry] : stored.modules)
    {
        juce::ignoreUnused (id);

        if (entry.locked)
            ++count;
    }

    return count;
}

namespace
{

/** One "slotN.field" override, written into the slot it names.

    Clamped on the way in rather than trusted: the keys come out of a project file, which a user can edit,
    and a length index past the end of a mode's list would otherwise reach the engine. */
void applySlotOverride (Recipe& recipe, const juce::String& key, double value)
{
    if (! key.startsWith ("slot"))
        return;

    const auto slot = key.substring (4, 5).getIntValue();
    const auto field = key.fromFirstOccurrenceOf (".", false, false);

    if (slot < 0 || slot >= recipe.slotCount)
        return;

    auto& target = recipe.slots[slot];
    const auto whole = juce::roundToInt (value);

    if (field == "mode")
    {
        target.mode = static_cast<std::uint8_t> (juce::jlimit (0, numTimeModes - 1, whole));

        // A mode change shortens the length list, and an index past its end would be clamped silently by
        // the engine - the panel would then show one thing and the chain play another.
        const auto count = timeLengthCount (static_cast<TimeMode> (target.mode));
        target.length = static_cast<std::uint8_t> (juce::jlimit (0, count - 1,
                                                                 static_cast<int> (target.length)));
    }
    else if (field == "position")
        target.position = static_cast<std::uint8_t> (juce::jlimit (0, numTimePositions - 1, whole));
    else if (field == "length")
    {
        const auto count = timeLengthCount (static_cast<TimeMode> (target.mode));
        target.length = static_cast<std::uint8_t> (juce::jlimit (0, count - 1, whole));
    }
    else if (field == "every")
        target.every = static_cast<std::uint8_t> (juce::jlimit (0, 2, whole));
    else if (field == "speed")
        target.speed = static_cast<std::uint16_t> (juce::jlimit (0, rangedSteps - 1, whole));
    else if (field == "smooth")
        target.smooth = static_cast<std::uint16_t> (juce::jlimit (0, rangedSteps - 1, whole));
}

} // namespace

Recipe applyTo (const Recipe& generated, const Overrides& stored)
{
    auto result = generated;

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);
        const auto found = stored.modules.find (juce::String (info (module).id));

        if (found == stored.modules.end())
            continue;

        const auto& entry = found->second;

        if (! result.isActive (module))
            continue;

        if (entry.rerollCount > 0)
            RecipeGenerator::drawModule (result, result.seed, module, entry.rerollCount);

        // Time keeps slots instead of a parameter table, so its overrides are keyed "slot0.mode" and go
        // into the slot rather than into the quantised parameters (DESIGN.md 12.4, D-15).
        if (module == ModuleId::time)
        {
            // The slot count first, so the fields of a second slot have a slot to go into.
            if (const auto count = entry.params.find ("slots"); count != entry.params.end())
                result.slotCount = static_cast<std::uint8_t> (juce::jlimit (1, 2, juce::roundToInt (count->second)));

            // Modes before everything else: a length is an index into the list of its mode, and applied
            // under the seed's mode it was clamped to that list - a locked Time came back shorter (D-134).
            for (const auto& [name, value] : entry.params)
                if (name.endsWith (".mode"))
                    applySlotOverride (result, name, value);

            for (const auto& [name, value] : entry.params)
                if (name != "slots" && ! name.endsWith (".mode"))
                    applySlotOverride (result, name, value);

            continue;
        }

        const auto table = paramTable (module);

        for (const auto& [name, value] : entry.params)
        {
            const auto index = [&]
            {
                for (int i = 0; i < table.count; ++i)
                    if (name == table.specs[i].name)
                        return i;

                return -1;
            }();

            if (index < 0)
                continue;   // a parameter that no longer exists, from an older project

            if (table.specs[index].kind == ParamKind::choice)
                result.modules[m].params[index] =
                    static_cast<std::uint16_t> (juce::jlimit (0, table.specs[index].steps - 1,
                                                              static_cast<int> (value)));
            else
            {
                result.modules[m].hasEdit[index] = true;
                result.modules[m].edited[index] = value;
            }
        }
    }

    // Bypass last, so that a bypassed module still gets its edits - they are what it plays again when the
    // bypass comes off, and they are what the panel shows in the meantime.
    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);
        const auto found = stored.modules.find (juce::String (info (module).id));

        if (found == stored.modules.end() || ! found->second.bypassed || ! result.isActive (module))
            continue;

        result.modules[m].active = false;

        auto write = 0;

        for (int i = 0; i < result.orderLength; ++i)
            if (result.order[i] != m)
                result.order[write++] = result.order[i];

        result.orderLength = static_cast<std::uint8_t> (write);
    }

    return result;
}

} // namespace shufflefx::overrides
