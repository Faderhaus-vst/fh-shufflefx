#include "persist/Favorites.h"

namespace shufflefx::persist
{

namespace
{

/** One lock name per file, so two different files do not block each other - and the same name in every
    process, which is the whole point. */
juce::String lockNameFor (const juce::File& file)
{
    return "ShuffleFX-" + juce::String::toHexString (file.getFullPathName().hashCode64());
}

std::vector<Favorites::Entry> parse (const juce::String& json)
{
    std::vector<Favorites::Entry> entries;
    const auto parsed = juce::JSON::parse (json);

    if (auto* array = parsed.getArray())
        for (const auto& item : *array)
            if (auto* object = item.getDynamicObject())
            {
                Favorites::Entry entry;
                entry.name = object->getProperty ("name").toString();
                entry.seedString = object->getProperty ("seedString").toString();
                entry.created = static_cast<juce::int64> (object->getProperty ("created"));

                // Stored as an object, so the file stays readable; handed on as the text StateChunk reads.
                if (const auto chain = object->getProperty ("chain"); chain.isObject())
                    entry.chain = juce::JSON::toString (chain, true);

                // A line without a name or a seed is not an entry. The file is on disk and a user can edit
                // it; half a favourite would be a row that does nothing when clicked.
                if (entry.name.isNotEmpty() && entry.seedString.isNotEmpty())
                    entries.push_back (entry);
            }

    return entries;
}

juce::String toJson (const std::vector<Favorites::Entry>& entries)
{
    juce::Array<juce::var> array;

    for (const auto& entry : entries)
    {
        auto* object = new juce::DynamicObject();
        object->setProperty ("name", entry.name);
        object->setProperty ("seedString", entry.seedString);
        object->setProperty ("created", entry.created);

        if (const auto chain = juce::JSON::parse (entry.chain); chain.isObject())
            object->setProperty ("chain", chain);

        array.add (juce::var (object));
    }

    return juce::JSON::toString (juce::var (array), false);
}

/** `.tmp` then rename, so a reader never sees half a file (DESIGN.md 13). */
bool writeAtomically (const juce::File& file, const juce::String& text)
{
    file.getParentDirectory().createDirectory();

    const auto temporary = file.getSiblingFile (file.getFileName() + ".tmp");
    temporary.deleteFile();

    if (! temporary.replaceWithText (text))
        return false;

    return temporary.moveFileTo (file);
}

} // namespace

juce::File Favorites::defaultFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("ShuffleFX")
               .getChildFile ("favorites.json");
}

Favorites::Favorites (juce::File file) : path (std::move (file)) {}

juce::File Favorites::backupFile() const
{
    return path.getSiblingFile ("favorites.backup.json");
}

std::vector<Favorites::Entry> Favorites::all() const
{
    // Read under the lock as well: a reader that catches the moment between the write and the rename would
    // see the old file, which is harmless, but one that catches a partial read is not.
    juce::InterProcessLock lock (lockNameFor (path));

    if (! lock.enter (lockTimeoutMs))
        return {};

    return path.existsAsFile() ? parse (path.loadFileAsString()) : std::vector<Entry> {};
}

bool Favorites::add (const juce::String& name, const juce::String& seedString, juce::int64 created,
                     const juce::String& chain)
{
    if (name.isEmpty() || seedString.isEmpty())
        return false;

    juce::InterProcessLock lock (lockNameFor (path));

    // The whole read-change-write is inside the lock. A lock around the write alone would change nothing:
    // the lost addition happens between reading the old list and writing the new one (D-118).
    if (! lock.enter (lockTimeoutMs))
        return false;

    auto entries = path.existsAsFile() ? parse (path.loadFileAsString()) : std::vector<Entry> {};

    if (! backupWritten && path.existsAsFile())
    {
        writeAtomically (backupFile(), path.loadFileAsString());
        backupWritten = true;
    }

    // A name is a handle, so a second save under the same name replaces the first rather than making two
    // rows that cannot be told apart.
    entries.erase (std::remove_if (entries.begin(), entries.end(),
                                   [&name] (const Entry& entry) { return entry.name == name; }),
                   entries.end());

    entries.insert (entries.begin(), { name, seedString, created, chain });

    return writeAtomically (path, toJson (entries));
}

bool Favorites::remove (const juce::String& name)
{
    juce::InterProcessLock lock (lockNameFor (path));

    if (! lock.enter (lockTimeoutMs))
        return false;

    if (! path.existsAsFile())
        return false;

    auto entries = parse (path.loadFileAsString());
    const auto before = entries.size();

    entries.erase (std::remove_if (entries.begin(), entries.end(),
                                   [&name] (const Entry& entry) { return entry.name == name; }),
                   entries.end());

    if (entries.size() == before)
        return false;

    if (! backupWritten)
    {
        writeAtomically (backupFile(), path.loadFileAsString());
        backupWritten = true;
    }

    return writeAtomically (path, toJson (entries));
}

} // namespace shufflefx::persist
