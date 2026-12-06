#include "persist/History.h"

namespace shufflefx::persist
{

namespace
{

/** One line, and it is JSON rather than a bare seed because DESIGN.md 13 says `jsonl` - which means a
    later field (a name, a timestamp with a meaning) can be added without the old lines becoming unreadable. */
juce::String lineFor (const juce::String& seedText)
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("seed", seedText);

    return juce::JSON::toString (juce::var (object), true);
}

/** One lock name per file, the same in every process - that is what makes it work at all. */
juce::String lockNameFor (const juce::File& file)
{
    return "ShuffleFX-" + juce::String::toHexString (file.getFullPathName().hashCode64());
}

juce::String seedIn (const juce::String& line)
{
    const auto parsed = juce::JSON::parse (line);

    if (auto* object = parsed.getDynamicObject())
        return object->getProperty ("seed").toString();

    return {};
}

} // namespace

juce::File History::defaultFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("ShuffleFX")
               .getChildFile (juce::String ("history") + ".jsonl");
}

History::History (juce::File file) : path (std::move (file)) {}

void History::add (const juce::String& seedText)
{
    if (seedText.isEmpty())
        return;

    juce::InterProcessLock lock (lockNameFor (path));

    // The whole read-change-write, not only the write: the lost line happens in between (D-118).
    if (! lock.enter (lockTimeoutMs))
        return;

    juce::StringArray lines;

    if (path.existsAsFile())
        lines.addLines (path.loadFileAsString());

    lines.removeEmptyStrings();

    if (lines.size() > 0 && seedIn (lines.strings.getLast()) == seedText)
        return;

    lines.add (lineFor (seedText));

    while (lines.size() > maxLines)
        lines.remove (0);

    path.getParentDirectory().createDirectory();

    // Atomic: the temporary file carries the whole content before anything replaces the real one.
    const auto temporary = path.getSiblingFile (path.getFileName() + ".tmp");
    temporary.deleteFile();

    if (temporary.replaceWithText (lines.joinIntoString ("\n") + "\n"))
        temporary.moveFileTo (path);
}

juce::StringArray History::recent (int count) const
{
    juce::InterProcessLock lock (lockNameFor (path));

    if (! lock.enter (lockTimeoutMs))
        return {};

    juce::StringArray lines, result;

    if (path.existsAsFile())
        lines.addLines (path.loadFileAsString());

    lines.removeEmptyStrings();

    for (int i = lines.size() - 1; i >= 0 && result.size() < count; --i)
    {
        const auto seedText = seedIn (lines[i]);

        if (seedText.isNotEmpty())
            result.add (seedText);
    }

    return result;
}

} // namespace shufflefx::persist
