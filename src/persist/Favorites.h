#pragma once

#include <juce_core/juce_core.h>

namespace shufflefx::persist
{

/** Named seeds the user chose to keep (DESIGN.md 12.5, 13).

    `~/Library/Application Support/ShuffleFX/favorites.json`, written atomically, with a backup of the
    previous contents beside it.

    **The file is shared and the lock is what makes "saved" mean saved** (D-118). Two ShuffleFX in one
    project write the same file, and so do two DAWs. Atomic writing keeps anyone from reading half a file;
    it does nothing about two instances that both read the old list and both write their own version of the
    new one - the first addition simply disappears. Every change therefore reads, changes and writes inside
    one `juce::InterProcessLock`, and if the lock does not come, nothing is written at all: a favourite
    that visibly did not arrive is better than a file that quietly drops someone else's. */
class Favorites
{
public:
    struct Entry
    {
        juce::String name;
        juce::String seedString;    ///< plain or modified - whatever was on screen
        juce::int64 created = 0;    ///< milliseconds since the epoch, as DESIGN.md 13 asks

        /** The whole chain as the project stores it (`StateChunk` JSON: seed, locks, edits, order), or empty.
            A seed string carries no lock (D-117); this does, so a favourite comes back locked as it was
            saved (D-140). Empty for a star on a history row and for favourites from before. */
        juce::String chain;

        bool operator== (const Entry&) const = default;
    };

    static juce::File defaultFile();

    explicit Favorites (juce::File file = defaultFile());

    /** Newest first. Reads the file each time, because another instance may have written it. */
    std::vector<Entry> all() const;

    /** Adds one and returns whether it arrived. `created` is a parameter so that a test can pin it; the
        caller passes the clock. It is a date, not a source of randomness (CLAUDE.md, Determinismus). */
    bool add (const juce::String& name, const juce::String& seedString, juce::int64 created,
              const juce::String& chain = {});

    /** Removes every entry with this name. Returns whether the file was rewritten. */
    bool remove (const juce::String& name);

    /** How long a write waits for the lock before giving up. */
    static constexpr int lockTimeoutMs = 2000;

    /** A copy of the previous contents, written once per process before the first change (DESIGN.md 13). */
    juce::File backupFile() const;

private:
    juce::File path;
    mutable bool backupWritten = false;
};

} // namespace shufflefx::persist
