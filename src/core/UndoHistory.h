#pragma once

#include "core/ChainState.h"

namespace shufflefx
{

/** Undo and redo for one plugin instance (DESIGN.md 12.5, D-25).

    **Seed and overrides move together.** A step is one whole `ChainState`, not a seed here and a set of
    overrides there: a shuffle changes the seed and clears the lapsed overrides in the same breath, and a
    parameter edit changes the overrides against the seed that was there. Splitting them would let undo
    produce a pair that never existed - last shuffle's seed with this shuffle's edits.

    **Per instance, and only while the plugin is open.** Two ShuffleFX in one project have separate
    histories, and neither is written to the project: FL calls `setStateInformation` for its own undo, so a
    stack in the chunk would be a second history fighting the host's (D-25). The seed menu's list is a
    different thing again - that one is global and on disk.

    The shape is a stack with a cursor. Recording after an undo throws the redos away, which is what every
    text editor does and what makes "undo, change something else" mean what people expect. */
class UndoHistory
{
public:
    /** How far back it goes. A hundred steps is more than a session's worth of shuffles and still nothing
        in memory; the limit exists so that a stuck automation cannot grow it without end. */
    static constexpr int capacity = 100;

    /** The state the plugin starts in. Call it once, before anything can be undone. */
    void reset (const ChainState& state);

    /** One user action finished. Nothing is recorded when the state did not actually change, so a click
        that hits the same value twice does not cost a step. */
    void record (const ChainState& state);

    bool canUndo() const noexcept { return cursor > 0; }
    bool canRedo() const noexcept { return cursor + 1 < static_cast<int> (steps.size()); }

    /** Moves the cursor and returns the state to restore. Returns the current one when there is nowhere
        to go, so a caller that ignores `canUndo` cannot land outside the stack. */
    const ChainState& undo();
    const ChainState& redo();

    const ChainState& current() const;

    int getStepCount() const noexcept { return static_cast<int> (steps.size()); }
    int getCursor() const noexcept { return cursor; }

private:
    std::vector<ChainState> steps { ChainState {} };
    int cursor = 0;
};

} // namespace shufflefx
