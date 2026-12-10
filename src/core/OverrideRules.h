#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "core/RecipeGenerator.h"

namespace shufflefx::overrides
{

/** What the stored overrides mean when the user shuffles (DESIGN.md 10.2 to 10.5).

    Kept apart from both the generator and the GUI. The generator takes `Locks` and knows nothing about
    who set them; the GUI sets flags and should not have to remember which of them survive a shuffle. The
    rules in between are this file, and they are the part with an answer a test can check. */

/** The locks the generator reads, from what the user did.

    `previous` supplies the positions: a lock asks for the slot the module has **now**, which is the only
    position the user can have meant. */
RecipeGenerator::Locks locksFor (const Overrides& stored, const Recipe& previous);

/** The overrides that survive a shuffle (DESIGN.md 10.2).

    Three rules, and each of them is a line in that table:

    - **Bypass is not an override.** It is project state and it is cleared (D-29.4).
    - **Edited parameters lapse unless the module is locked.** The table says an unlocked module is rolled
      again and its override falls away; keeping the values would make the shuffle a half shuffle.
    - **Removed lapses** (D-142): taking a module out holds for the result in front of the user, and the
      next shuffle may draw it again.
    - **The dragged order lapses** (D-142): the unlocked modules are ordered anew; a locked module keeps
      the place its lock holds, which a drag updates.
    - Locks and added modules are what the user asked to keep, and they stay. */
Overrides afterShuffle (const Overrides& stored);

/** What SHUFFLE does to the overrides: `afterShuffle`, after first writing the current values of every
    module that was added by hand and not yet locked into its override. An added module carries the automatic
    lock, and a lock holds the sound, not only the name (D-134). `effective` is the recipe that plays now. */
Overrides forShuffle (const Overrides& stored, const Recipe& effective);

/** What loading a seed string does to the overrides (D-140): the pasted seed brings its own edits, and
    **what the user holds stays held**, exactly as through a shuffle. A locked, added or removed module keeps
    its override - values, place and all - whatever the seed says about it; a hand-dragged order stays
    unless the seed brings one. Everything else comes from `loaded`. Without a lock this is `loaded`, apart
    from a dragged order. `effective` is the recipe that plays now. */
Overrides forSeedLoad (const Overrides& stored, const Recipe& effective, const Overrides& loaded);

/** Whether a locked module ended up where it asked to be (DESIGN.md 8, D-113).

    A lock yields to the precedence rules, so it can be moved. The GUI shows that rather than correcting it
    silently, which is what this answers. */
bool lockWasHonoured (const Overrides& stored, const Recipe& previous, const Recipe& result,
                      ModuleId module);

// --- the three things the chain bar does ---------------------------------------------------------------
//
// They live here rather than in the bar because they are rules, not drawing, and because a rule that only
// exists inside a mouse handler cannot be tested without a mouse.

/** Takes a module out of the chain, for this result only: re-rolls, edits and locks elsewhere keep it out,
    the next shuffle may draw it again (D-142). Any lock on it goes with it. */
void remove (Overrides& stored, ModuleId module);

/** Puts a module in, with the values its sub-seed holds. An implicit lock as well. */
void add (Overrides& stored, ModuleId module);

/** Turns the lock on or off.

    **Locking writes the module's current values into the override** (DESIGN.md 10.2). Without that the
    lock would keep the module in the chain and let the next shuffle give it different values - a padlock
    that holds the name and not the sound. Unlocking drops them again: they were only ever there to serve
    the lock, and keeping them would silently turn a lock into a permanent edit. */
void toggleLock (Overrides& stored, const Recipe& current, ModuleId module);

/** Writes a module's current values into the override, which is what a lock needs to hold the sound.

    Separate from `toggleLock` because a re-roll on a locked module needs it too: the re-roll clears the
    stored values and draws new ones, and without this the padlock would go on holding a set of values that
    is no longer what plays.

    **Time is stored by slot**, keyed "slot0.mode" and so on, because it has no parameter table (D-15). The
    first version of this only walked `paramTable`, which is empty for Time - so locking Time stored
    nothing at all and the next shuffle rolled its slots again under an intact padlock. */
void captureValues (Overrides& stored, const Recipe& current, ModuleId module);

/** Makes every lock hold everything: fills in whatever a locked or added module does not carry yet.

    A lock is a promise about the whole module - type, mode, choices, slots, rate - and it has to hold
    whatever happens next: a shuffle, a mode change, a pasted seed. So the values are written down while
    they still play, after every change, and not at the moment the seed moves (D-135). Values already
    stored stay as they are. Returns true when something was added. */
bool holdLocks (Overrides& stored, const Recipe& rolled, const Recipe& effective);

/** Whether the module shows a padlock, and whether it is the dimmed implicit kind (DESIGN.md 10.2). */
bool isLocked (const Overrides& stored, ModuleId module);
bool isImplicitLock (const Overrides& stored, ModuleId module);

// --- the four things the panel does --------------------------------------------------------------------

/** Sets one parameter by hand, or takes the setting back. `name` is the parameter's name from its spec.

    Storing the value rather than an index, because the panel's slider reaches further than the range the
    generator draws from and a value out there has no index (D-114). */
void setParam (Overrides& stored, ModuleId module, const juce::String& name, double value);
void clearParam (Overrides& stored, ModuleId module, const juce::String& name);

/** Puts the module back to what the seed says: no edits, no re-rolls, no bypass.

    **The lock survives it, and so do added and removed.** Reset is about values; whether the module is in
    the chain at all is a different question and the user answered it with a different control. */
void reset (Overrides& stored, ModuleId module);

/** Bypass on or off. Project state, never part of the seed, cleared by the next shuffle (D-29.4). */
void toggleBypass (Overrides& stored, ModuleId module);

/** Rolls this module again, from the same seed and a new purpose (DESIGN.md 10.5).

    **Hand-set values are dropped.** A re-roll that kept them would be a re-roll of the parts the user did
    not care about, which is not what the button says. */
void reroll (Overrides& stored, ModuleId module);

/** Moves a module to `toIndex` in the chain, by hand (DESIGN.md 8, D-113).

    **This is the second stage and it beats the ordering rules.** A lock asks for a position and yields when
    a rule from DESIGN 8 says otherwise; a drag does not. Someone who pulls Time behind Reverb gets Time
    behind Reverb, and the rule that says otherwise is overruled for this chain.

    Glue is the one exception, and it is not a rule about taste: it is always the last link and no code path
    may change that (CLAUDE.md, Modul-Grenzen). It cannot be dragged and nothing can be dragged past it.

    `toIndex` is an **insertion point in the chain as it stands**, which is what the bar can see: 0 is
    before everything and `count` is after everything. A module moving to the right therefore lands one
    place earlier than the number says, because it is taken out of the list before it goes back in - the
    adjustment is here rather than in the bar, so the bar can report what the pointer did and nothing more.

    Stored as a list of module ids, so it can be applied to whatever the next seed draws (D-116). */
void reorder (Overrides& stored, const Recipe& current, ModuleId module, int toIndex);

/** Puts the stored order onto a freshly generated recipe, after its own rules have run.

    Called on the **generated** recipe rather than inside the generator: the rules there are the generator's
    business and this deliberately overrules them, which is easier to read - and to undo - as a separate
    step than as a special case inside the ordering pass. */
void applyOrder (Recipe& recipe, const Overrides& stored);

/** Takes every lock off, explicit and implicit, and leaves the values alone (DESIGN.md 10.2).

    The hand-dragged order goes with them (D-116): it is a hold against the rules from DESIGN 8, which is
    exactly what the button promises to let go of.

    Removing `added` and `removed` is what makes it *all* locks: those two are the implicit kind, and a
    module that is only held in or out by one of them is free again afterwards. `params` and `bypassed`
    stay - "Unlock all" says nothing about what anything sounds like. */
void unlockAll (Overrides& stored);

/** How many modules carry a lock of either kind. The header greys out "Unlock all" when this is zero. */
int lockedCount (const Overrides& stored);

/** The recipe the engine gets: what the seed says, with what the user changed written into it.

    Kept apart from `RecipeGenerator::generate` on purpose. A generated recipe is what a seed means and
    nothing else - that is what makes "same seed, same bytes" true and the golden files worth having. This
    returns a **copy** with the edits in it, and only the copy reaches the audio.

    Three things happen here:

    - a re-rolled module is drawn again with its counter,
    - a choice the user picked goes into the quantised index, which can always hold it,
    - a value the user set goes into `ModuleRecipe::edited`, which can hold what an index cannot,
    - a bypassed module leaves the chain order, keeping its place in the recipe the GUI reads. */
Recipe applyTo (const Recipe& generated, const Overrides& stored);

} // namespace shufflefx::overrides
