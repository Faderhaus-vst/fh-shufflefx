#include "core/UndoHistory.h"

namespace shufflefx
{

void UndoHistory::reset (const ChainState& state)
{
    steps.assign (1, state);
    cursor = 0;
}

void UndoHistory::record (const ChainState& state)
{
    if (state == steps[static_cast<size_t> (cursor)])
        return;

    // Anything that was redoable is gone: the history branched here, and keeping the other branch would
    // mean a redo that undoes the change just made.
    steps.resize (static_cast<size_t> (cursor) + 1);
    steps.push_back (state);

    if (static_cast<int> (steps.size()) > capacity)
    {
        steps.erase (steps.begin());
        --cursor;
    }

    cursor = static_cast<int> (steps.size()) - 1;
}

const ChainState& UndoHistory::undo()
{
    if (canUndo())
        --cursor;

    return current();
}

const ChainState& UndoHistory::redo()
{
    if (canRedo())
        ++cursor;

    return current();
}

const ChainState& UndoHistory::current() const
{
    return steps[static_cast<size_t> (cursor)];
}

} // namespace shufflefx
