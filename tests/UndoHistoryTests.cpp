// Undo and redo for one instance (DESIGN.md 12.5, D-25).
//
// The thing that can go wrong here is not the stack - it is what a step contains. A step that held the seed
// and a step that held the overrides would let undo produce a pair that never existed, and no amount of
// correct stack arithmetic would save it.

#include <catch2/catch_test_macros.hpp>

#include "core/UndoHistory.h"

using namespace shufflefx;

namespace
{

ChainState stateWith (const juce::String& seed, const juce::String& module = {}, double value = 0.0)
{
    ChainState state;
    state.seed = seed;

    if (module.isNotEmpty())
        state.overrides.modules[module].params["Mix"] = value;

    return state;
}

} // namespace

TEST_CASE ("Seed and overrides move together, one step at a time", "[undo]")
{
    // The rule the user set: a shuffle and a parameter edit are each one step, and a step is the whole
    // state. Undoing the shuffle must not leave this seed's chain with the previous seed's edits.
    const auto start = stateWith ("V1-AAAA-AAA");
    const auto edited = stateWith ("V1-AAAA-AAA", "gate", 0.42);
    const auto shuffled = stateWith ("V1-BBBB-BBB", "gate", 0.42);

    UndoHistory history;
    history.reset (start);
    history.record (edited);
    history.record (shuffled);

    CHECK (history.getStepCount() == 3);

    CHECK (history.undo() == edited);
    CHECK (history.undo() == start);
    CHECK (! history.canUndo());

    // And back up again, still in pairs.
    CHECK (history.redo() == edited);
    CHECK (history.redo() == shuffled);
    CHECK (! history.canRedo());
}

TEST_CASE ("A state that did not change costs no step", "[undo]")
{
    // Setting a slider to the value it already has is not an action, and a stack full of them would make
    // undo feel broken - several presses for one visible change.
    UndoHistory history;
    history.reset (stateWith ("V1-AAAA-AAA"));

    history.record (stateWith ("V1-AAAA-AAA"));
    history.record (stateWith ("V1-AAAA-AAA"));

    CHECK (history.getStepCount() == 1);
    CHECK (! history.canUndo());
}

TEST_CASE ("Recording after an undo throws the redos away", "[undo]")
{
    UndoHistory history;
    history.reset (stateWith ("V1-AAAA-AAA"));
    history.record (stateWith ("V1-BBBB-BBB"));
    history.record (stateWith ("V1-CCCC-CCC"));

    history.undo();
    REQUIRE (history.canRedo());

    history.record (stateWith ("V1-DDDD-DDD"));

    CHECK (! history.canRedo());
    CHECK (history.current() == stateWith ("V1-DDDD-DDD"));
    CHECK (history.undo() == stateWith ("V1-BBBB-BBB"));
}

TEST_CASE ("The stack stops growing at its limit and keeps the newest", "[undo]")
{
    UndoHistory history;
    history.reset (stateWith ("V1-AAAA-AAA"));

    for (int i = 0; i < UndoHistory::capacity * 2; ++i)
        history.record (stateWith ("V1-AAAA-" + juce::String (i).paddedLeft ('0', 3)));

    CHECK (history.getStepCount() == UndoHistory::capacity);
    CHECK (history.current().seed == "V1-AAAA-" + juce::String (UndoHistory::capacity * 2 - 1)
                                                      .paddedLeft ('0', 3));

    // The oldest is gone, so the cursor cannot walk off the front.
    for (int i = 0; i < UndoHistory::capacity * 2; ++i)
        history.undo();

    CHECK (history.getCursor() == 0);
}

TEST_CASE ("Undo at the ends returns the state it is on", "[undo]")
{
    // A caller that ignores canUndo must not be able to land outside the stack - the alternative is a
    // crash in a host, which is the worst place for one.
    UndoHistory history;
    history.reset (stateWith ("V1-AAAA-AAA"));

    CHECK (history.undo() == stateWith ("V1-AAAA-AAA"));
    CHECK (history.redo() == stateWith ("V1-AAAA-AAA"));
}
