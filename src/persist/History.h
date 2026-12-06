#pragma once

#include <juce_core/juce_core.h>

namespace shufflefx::persist
{

/** The list of seeds the user has shuffled through, shared by every instance (DESIGN.md 13, 12.5, D-25).

    One line of JSON per shuffle in `~/Library/Application Support/ShuffleFX/history.jsonl`, newest last,
    at most 500 kept. The seed menu shows the last 50 of them.

    **Global on purpose, and that is what makes it the opposite of `UndoHistory`.** Undo is one instance's
    own path through its own edits; this is "what seeds have I tried lately", and the answer should not
    depend on which of three plugins in the project is asking.

    The file is written the way everything else is: to `.tmp` and then renamed, so a crash halfway through
    leaves the old file rather than half of a new one.

    **And the read-change-write happens inside an `InterProcessLock`** (D-118). Atomic writing keeps anyone
    from reading half a file; it does nothing about two instances that both read the old list and both
    write their own version of the new one, and the first addition simply disappears. This was built
    without the lock in Phase 4 and is the same pattern as `Favorites`, so it is fixed here too rather than
    only where it was noticed. */
class History
{
public:
    /** The default location. A parameter rather than a constant so a test can write somewhere harmless and
        still go through this class rather than a copy of it (CLAUDE.md 1.3). */
    static juce::File defaultFile();

    explicit History (juce::File file = defaultFile());

    /** Adds a seed, unless it is already the newest one - shuffling twice to the same seed cannot happen,
        but loading a project and shuffling can put the same string on top twice. */
    void add (const juce::String& seedText);

    /** Newest first, at most `count`. */
    juce::StringArray recent (int count = 50) const;

    static constexpr int maxLines = 500;

    /** How long a write waits for the lock before giving up. A lost seed in a list of five hundred is a
        smaller loss than taking someone else's away. */
    static constexpr int lockTimeoutMs = 2000;

private:
    juce::File path;
};

} // namespace shufflefx::persist
