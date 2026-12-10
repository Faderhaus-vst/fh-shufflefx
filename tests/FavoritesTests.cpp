// Named seeds on disk (DESIGN.md 12.5, 13, D-118).
//
// The interesting case is not one instance writing a file. It is **two**: favorites.json is global, and two
// ShuffleFX in one project share it. Atomic writing means nobody reads half a file; it says nothing about
// two instances that both read the old list and both write their own new one.

#include <catch2/catch_test_macros.hpp>
#include <catch2/interfaces/catch_interfaces_capture.hpp>

#include "persist/Favorites.h"
#include "persist/History.h"
#include "persist/StateChunk.h"

using namespace shufflefx;

namespace
{

class TemporaryFolder
{
public:
    // One folder per test case, named after it: ctest runs the cases in parallel, and with one shared folder
    // two of them deleted and filled each other's file (seen as "3 == 2" under -j 8).
    TemporaryFolder()
        : folder (juce::File::getSpecialLocation (juce::File::tempDirectory)
                      .getChildFile ("ShuffleFX-test-favorites-"
                                     + juce::File::createLegalFileName (Catch::getResultCapture().getCurrentTestName())))
    {
        folder.deleteRecursively();
        folder.createDirectory();
    }

    ~TemporaryFolder() { folder.deleteRecursively(); }

    juce::File file() const { return folder.getChildFile ("favorites.json"); }

    juce::File folder;
};

constexpr juce::int64 someMoment = 1757800000000LL;

} // namespace

TEST_CASE ("A favourite comes back with its name and its seed", "[favorites]")
{
    TemporaryFolder temporary;
    persist::Favorites favorites (temporary.file());

    CHECK (favorites.all().empty());

    REQUIRE (favorites.add ("Fette Kette", "V3-K7M3-QX9", someMoment));
    REQUIRE (favorites.add ("Leise", "V3-AAAA-AAA*0060N6CM", someMoment + 1000));

    const auto all = favorites.all();

    REQUIRE (all.size() == 2);

    // Newest first, as the menu shows them.
    CHECK (all[0].name == "Leise");
    CHECK (all[0].seedString == "V3-AAAA-AAA*0060N6CM");
    CHECK (all[0].created == someMoment + 1000);
    CHECK (all[1].name == "Fette Kette");

    // A modified seed is kept whole - the star and everything after it is the point of saving one.
    CHECK (all[0].seedString.contains ("*"));
}

TEST_CASE ("Two instances both keep their favourite", "[favorites]")
{
    // D-118, and the reason the lock is there at all. Two objects on the same file stand for the two
    // instances; each has to read the file at the moment it writes, not remember what it saw before.
    TemporaryFolder temporary;

    persist::Favorites first (temporary.file());
    persist::Favorites second (temporary.file());

    REQUIRE (first.add ("A", "V3-AAAA-AAA", someMoment));

    // The second instance has been open the whole time and has never looked at the file since.
    REQUIRE (second.add ("B", "V3-BBBB-BBB", someMoment + 1));

    const auto all = first.all();

    juce::StringArray names;

    for (const auto& entry : all)
        names.add (entry.name);

    INFO ("file holds: " << names.joinIntoString (", "));

    REQUIRE (all.size() == 2);
    CHECK (names.contains ("A"));
    CHECK (names.contains ("B"));
}

TEST_CASE ("The same name replaces rather than doubling", "[favorites]")
{
    // A name is a handle. Two rows called "Fette Kette" would be two rows nobody can tell apart.
    TemporaryFolder temporary;
    persist::Favorites favorites (temporary.file());

    REQUIRE (favorites.add ("Fette Kette", "V3-AAAA-AAA", someMoment));
    REQUIRE (favorites.add ("Fette Kette", "V3-BBBB-BBB", someMoment + 1));

    const auto all = favorites.all();

    REQUIRE (all.size() == 1);
    CHECK (all[0].seedString == "V3-BBBB-BBB");
}

TEST_CASE ("Removing takes the row out and says whether it did", "[favorites]")
{
    TemporaryFolder temporary;
    persist::Favorites favorites (temporary.file());

    REQUIRE (favorites.add ("A", "V3-AAAA-AAA", someMoment));
    REQUIRE (favorites.add ("B", "V3-BBBB-BBB", someMoment + 1));

    CHECK (favorites.remove ("A"));
    CHECK (favorites.all().size() == 1);

    // A name that is not there is not an error, but it is not a change either.
    CHECK (! favorites.remove ("A"));
    CHECK (favorites.all().size() == 1);
}

TEST_CASE ("The previous contents are kept once, and nothing is left behind", "[favorites]")
{
    // DESIGN.md 13: atomic write, backup beside it. A leftover `.tmp` is the sign the rename did not
    // happen, and the next read would be of a file nobody finished writing.
    TemporaryFolder temporary;
    persist::Favorites favorites (temporary.file());

    REQUIRE (favorites.add ("A", "V3-AAAA-AAA", someMoment));

    // Nothing to back up before the first write.
    CHECK (! favorites.backupFile().existsAsFile());

    REQUIRE (favorites.add ("B", "V3-BBBB-BBB", someMoment + 1));

    CHECK (favorites.backupFile().existsAsFile());
    CHECK (favorites.backupFile().loadFileAsString().contains ("V3-AAAA-AAA"));
    CHECK (! favorites.backupFile().loadFileAsString().contains ("V3-BBBB-BBB"));

    // Once per process: a third write must not overwrite the backup with the second state, or the backup
    // is only ever one step old and useless after two mistakes.
    REQUIRE (favorites.add ("C", "V3-CCCC-CCC", someMoment + 2));
    CHECK (! favorites.backupFile().loadFileAsString().contains ("V3-BBBB-BBB"));

    CHECK (temporary.file().existsAsFile());
    CHECK (! temporary.file().getSiblingFile ("favorites.json.tmp").exists());
}

TEST_CASE ("A hand-edited file loses only the broken rows", "[favorites]")
{
    // The file is on disk and a user can open it. A row without a name would be a menu entry that does
    // nothing when clicked.
    TemporaryFolder temporary;

    temporary.file().replaceWithText (
        R"([{"name":"Gut","seedString":"V3-AAAA-AAA","created":1},)"
        R"({"seedString":"V3-BBBB-BBB","created":2},)"
        R"({"name":"Ohne Seed","created":3}])");

    persist::Favorites favorites (temporary.file());
    const auto all = favorites.all();

    REQUIRE (all.size() == 1);
    CHECK (all[0].name == "Gut");
}

TEST_CASE ("Nothing rejected, nothing written", "[favorites]")
{
    TemporaryFolder temporary;
    persist::Favorites favorites (temporary.file());

    CHECK (! favorites.add ("", "V3-AAAA-AAA", someMoment));
    CHECK (! favorites.add ("A", "", someMoment));
    CHECK (! temporary.file().existsAsFile());
}

TEST_CASE ("A favourite keeps the chain with its locks, and older rows still read", "[favorites][locks]")
{
    // The seed string carries no lock (D-117), so a favourite stores the chain beside it (D-140). Rows from
    // before, and stars on history rows, have no chain and load as a seed string.
    TemporaryFolder temporary;

    ChainState state;
    state.seed = "V3-K7M3-QX9";
    state.overrides.modules["filter"].locked = true;
    state.overrides.modules["filter"].place = 2;
    state.overrides.modules["filter"].params["Cutoff"] = 840.0;
    state.overrides.modules["reverb"].removed = true;
    state.overrides.order = { "time", "filter", "delay" };

    temporary.file().replaceWithText (R"([{"name":"Alt","seedString":"V3-AAAA-AAA","created":1}])");

    persist::Favorites favorites (temporary.file());
    REQUIRE (favorites.add ("Mit Schloss", "V3-K7M3-QX9", someMoment, persist::toJson (state)));
    REQUIRE (favorites.add ("Stern", "V3-BBBB-BBB", someMoment + 1));

    const auto all = favorites.all();
    REQUIRE (all.size() == 3);

    CHECK (all[0].name == "Stern");
    CHECK (all[0].chain.isEmpty());
    CHECK (all[2].name == "Alt");
    CHECK (all[2].chain.isEmpty());

    REQUIRE (all[1].name == "Mit Schloss");
    ChainState back;
    REQUIRE (persist::fromJson (all[1].chain, back) == persist::ParseResult::ok);
    CHECK (back == state);

    // Stored as an object in the file, not as text inside text.
    CHECK (juce::JSON::parse (temporary.file().loadFileAsString())[1].getProperty ("chain", {}).isObject());
}
