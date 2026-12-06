// The list of seeds every instance shares (DESIGN.md 13, 12.5, D-25).
//
// Written through the shipped class into a temporary directory rather than through a copy of its logic
// (CLAUDE.md 1.3) - which is why `History` takes its file as a parameter at all.

#include <catch2/catch_test_macros.hpp>

#include "persist/History.h"

using namespace shufflefx;

namespace
{

class TemporaryFolder
{
public:
    TemporaryFolder()
        : folder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("ShuffleFX-test-history"))
    {
        folder.deleteRecursively();
        folder.createDirectory();
    }

    ~TemporaryFolder() { folder.deleteRecursively(); }

    juce::File file() const { return folder.getChildFile ("history.jsonl"); }

    juce::File folder;
};

} // namespace

TEST_CASE ("Seeds come back newest first", "[seedhistory]")
{
    TemporaryFolder temporary;
    persist::History history (temporary.file());

    CHECK (history.recent().isEmpty());

    history.add ("V1-AAAA-AAA");
    history.add ("V1-BBBB-BBB");
    history.add ("V1-CCCC-CCC");

    const auto recent = history.recent (10);

    REQUIRE (recent.size() == 3);
    CHECK (recent[0] == "V1-CCCC-CCC");
    CHECK (recent[2] == "V1-AAAA-AAA");

    // A second instance reading the same file sees the same list - that is what "global" means here.
    persist::History other (temporary.file());
    CHECK (other.recent (10) == recent);
}

TEST_CASE ("The same seed twice in a row is one line", "[seedhistory]")
{
    // Shuffling cannot land on the same seed twice, but loading a project and shuffling can put the same
    // string on top twice, and a list with a repeat at the head reads as a bug.
    TemporaryFolder temporary;
    persist::History history (temporary.file());

    history.add ("V1-AAAA-AAA");
    history.add ("V1-AAAA-AAA");

    CHECK (history.recent().size() == 1);

    // Not the same as forbidding it altogether: coming back to a seed later is a real thing to record.
    history.add ("V1-BBBB-BBB");
    history.add ("V1-AAAA-AAA");

    CHECK (history.recent().size() == 3);
}

TEST_CASE ("The file stops at five hundred lines", "[seedhistory]")
{
    TemporaryFolder temporary;
    persist::History history (temporary.file());

    for (int i = 0; i < persist::History::maxLines + 40; ++i)
        history.add ("V1-AAAA-" + juce::String (i).paddedLeft ('0', 3));

    juce::StringArray lines;
    lines.addLines (temporary.file().loadFileAsString());
    lines.removeEmptyStrings();

    CHECK (lines.size() == persist::History::maxLines);

    // The oldest fell away, not the newest.
    const auto recent = history.recent (1);
    REQUIRE (recent.size() == 1);
    CHECK (recent[0] == "V1-AAAA-" + juce::String (persist::History::maxLines + 39).paddedLeft ('0', 3));
}

TEST_CASE ("Nothing is left behind after a write", "[seedhistory]")
{
    // Written to `.tmp` and renamed (DESIGN.md 13). A leftover temporary file is the sign that the rename
    // did not happen, and the next read would then be of a file nobody finished writing.
    TemporaryFolder temporary;
    persist::History history (temporary.file());

    history.add ("V1-AAAA-AAA");

    CHECK (temporary.file().existsAsFile());
    CHECK (! temporary.file().getSiblingFile ("history.jsonl.tmp").exists());
}

TEST_CASE ("A line that is not a seed is skipped, not shown", "[seedhistory]")
{
    // The file is on disk and a user can open it. A broken line must not become an entry that does nothing
    // when clicked.
    TemporaryFolder temporary;
    temporary.file().replaceWithText ("{\"seed\":\"V1-AAAA-AAA\"}\nnot json at all\n{}\n");

    persist::History history (temporary.file());
    const auto recent = history.recent (10);

    REQUIRE (recent.size() == 1);
    CHECK (recent[0] == "V1-AAAA-AAA");
}
