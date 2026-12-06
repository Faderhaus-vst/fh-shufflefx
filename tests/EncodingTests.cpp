// Non-ASCII text in the GUI (DESIGN.md 12, CLAUDE.md GUI).
//
// `juce::String (const char*)` reads its argument as ASCII, one character per byte. A German label written
// as a plain literal therefore becomes mojibake - "ALLE LÖSEN" is drawn as "ALLE LÃ SEN" - and nothing
// warns: it compiles, it runs, and it is only visible in a screenshot. It was, in the first header.
//
// So the check is on the sources rather than on a rendering. It is a grep, and a grep is a weak instrument,
// but the alternative is a rule that lives in somebody's memory.

#include <catch2/catch_test_macros.hpp>

#include "gui/Theme.h"

#include <juce_core/juce_core.h>

using namespace shufflefx;

namespace
{

/** Everything outside comments, line by line. A crude scanner rather than a parser, but the thing it has
    to get right is small: a quoted string in code is code, the same characters in a doc block are prose.
    The first version only looked at what a line *started* with, and four comments that carry a quoted
    phrase mid-line were reported as offenders. */
class CodeOnly
{
public:
    juce::String strip (const juce::String& line)
    {
        juce::String kept;
        auto previous = juce::juce_wchar (0);

        for (auto character : line)
        {
            if (inBlock)
            {
                if (previous == '*' && character == '/')
                    inBlock = false;

                previous = character;
                continue;
            }

            if (! inString && previous == '/' && character == '*')
            {
                inBlock = true;
                kept = kept.dropLastCharacters (1);
                previous = character;
                continue;
            }

            if (! inString && previous == '/' && character == '/')
                return kept.dropLastCharacters (1);

            if (character == '"' && previous != '\\')
                inString = ! inString;

            kept += juce::String::charToString (character);
            previous = character;
        }

        return kept;
    }

private:
    bool inBlock = false;
    bool inString = false;
};

bool hasHighByteInsideQuotes (const juce::String& line)
{
    auto inside = false;

    for (auto character : line)
    {
        if (character == '"')
        {
            inside = ! inside;
            continue;
        }

        if (inside && character > 127)
            return true;
    }

    return false;
}

} // namespace

TEST_CASE ("theme::utf8 reads a literal the way it was written", "[encoding]")
{
    // The trap, stated as a measurement: the same three letters, two characters apart.
    //
    // **This also guards the compiler's reading of the file** (D-129). MSVC takes source to be in the
    // system codepage unless `/utf-8` says otherwise, and then the two bytes of `Ö` arrive here as two
    // separate characters - so `right.length()` is not 5 and this goes red before anything reaches a
    // screen. `shufflefx_source_encoding()` in CMakeLists.txt is what keeps it green; this is the check
    // that notices if that call is ever dropped.
    const auto wrong = juce::String ("LÖSEN");
    const auto right = theme::utf8 ("LÖSEN");

    INFO ("plain: " << wrong.length() << " characters, utf8: " << right.length());

    CHECK (right.length() == 5);
    CHECK (wrong.length() == 6);
    CHECK (right != wrong);

    // And for pure ASCII the two are the same, which is why most of the GUI never has to think about it.
    CHECK (theme::utf8 ("SHUFFLE") == juce::String ("SHUFFLE"));
}

TEST_CASE ("Every non-ASCII literal in the sources goes through theme::utf8", "[encoding]")
{
    const auto sources = juce::File (SHUFFLEFX_SOURCE_DIR)
                             .findChildFiles (juce::File::findFiles, true, "*.cpp;*.h");

    REQUIRE (sources.size() > 20);   // the search found the tree, not an empty directory

    juce::StringArray offenders;
    auto scanned = 0;

    for (const auto& file : sources)
    {
        // The dictionary and the copied kit code hold plain UTF-8 tables and read them with
        // `String::fromUTF8`; nothing there reaches `juce::String (const char*)`.
        if (file.getParentDirectory().getFileName() == "i18n")
            continue;

        juce::StringArray lines;
        lines.addLines (file.loadFileAsString());

        CodeOnly scanner;

        for (int i = 0; i < lines.size(); ++i)
        {
            const auto line = scanner.strip (lines[i]);
            ++scanned;

            if (! hasHighByteInsideQuotes (line))
                continue;

            if (! line.contains ("CharPointer_UTF8") && ! line.contains ("theme::utf8")
                && ! line.contains ("utf8 ("))
                offenders.add (file.getFileName() + ":" + juce::String (i + 1) + "  " + line.trim());
        }
    }

    INFO ("lines scanned: " << scanned << "\n" << offenders.joinIntoString ("\n"));
    CHECK (offenders.isEmpty());
}
