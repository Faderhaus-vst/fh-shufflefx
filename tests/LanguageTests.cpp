// English and German (D-136, D-138, D-139, Kit I18N.md).
//
// English is the default and German comes from the setting all Faderhaus plugins share. What must not move
// with the language: seed strings, preset files, and the keys the overrides are stored under.

#include <catch2/catch_test_macros.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/SeedDelta.h"
#include "gui/FooterBar.h"
#include "gui/ModuleModel.h"
#include "gui/Theme.h"
#include "i18n/PbI18n.h"
#include "persist/Preset.h"

#include <cstdlib>

using namespace shufflefx;

namespace
{

/** Every test case starts in English, whatever the machine's own setting says and whatever the case before
    it left behind. Nothing is written: the tests never touch the user's settings file. */
class StartInEnglish final : public Catch::EventListenerBase
{
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testCaseStarting (const Catch::TestCaseInfo&) override
    {
        pb::i18n::setLanguage (pb::Language::english, false);
    }
};

CATCH_REGISTER_LISTENER (StartInEnglish)

struct German
{
    German()  { pb::i18n::setLanguage (pb::Language::german, false); }
    ~German() { pb::i18n::setLanguage (pb::Language::english, false); }
};

} // namespace

TEST_CASE ("The panel speaks English by default and German when chosen", "[language]")
{
    gui::FooterBar footer;
    footer.setHostInfo (48000.0, 252);

    CHECK (pb::tr ("seed.load") == "LOAD");
    CHECK (pb::tr ("header.unlockAll") == "UNLOCK ALL");
    CHECK (gui::model::shapeName (0) == "RAMP DOWN");
    CHECK (footer.rateText() == "48.0 kHz");
    CHECK (footer.latencyText() == theme::utf8 ("LATENCY 252 SMP · 5.25 ms"));

    {
        const German german;

        CHECK (pb::tr ("seed.load") == "LADEN");
        CHECK (pb::tr ("header.unlockAll") == theme::utf8 ("ALLE LÖSEN"));
        CHECK (gui::model::shapeName (0) == "RAMPE AB");
        CHECK (footer.rateText() == "48,0 kHz");
        CHECK (footer.latencyText() == theme::utf8 ("LATENZ 252 SMP · 5,25 ms"));

        // A class name with an umlaut, in capitals.
        CHECK (theme::upper (pb::tr (theme::utf8 ("Höhe"))) == theme::utf8 ("HÖHE"));
    }

    CHECK (pb::tr (theme::utf8 ("Höhe")) == "Pitch");

    // A key nobody wrote down comes back as it is, so a missing entry shows up as its key and not as nothing.
    CHECK (pb::tr ("no.such.key") == "no.such.key");
}

TEST_CASE ("The setting is the one all Faderhaus plugins share", "[language]")
{
    // %APPDATA%\Faderhaus\settings.json, key "pluginLanguage" - unless a test points somewhere else (D-139).
    // While only the file of the old brand folder exists, that one is read, so the user's choice moves along.
    if (juce::SystemStats::getEnvironmentVariable ("PB_SETTINGS_FILE", {}).isEmpty())
    {
        const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        const bool onlyOld = ! appData.getChildFile ("Faderhaus").getChildFile ("settings.json").existsAsFile()
                          && appData.getChildFile ("Patchbay").getChildFile ("settings.json").existsAsFile();
        const auto file = pb::i18n::settingsFile();
        CHECK (file.getFileName() == "settings.json");
        CHECK (file.getParentDirectory().getFileName() == (onlyOld ? "Patchbay" : "Faderhaus"));
    }

    CHECK (pb::i18n::code (pb::Language::german) == "de");
    CHECK (pb::i18n::fromCode ("de") == pb::Language::german);
    CHECK (pb::i18n::fromCode ("en") == pb::Language::english);
    CHECK (pb::i18n::fromCode ("") == pb::Language::english);
}

TEST_CASE ("The panel has no language switch: the Faderhaus app chooses", "[language][footer]")
{
    // D-138: the choice lives in the Faderhaus app only. A click anywhere in the footer, where the EN / DE keys were,
    // changes nothing and writes nothing. The settings file points at a scratch file for the length of the
    // case, so even a switch that came back could not touch the user's own.
    const auto scratch = juce::File::createTempFile (".json");
    const auto before = juce::SystemStats::getEnvironmentVariable ("PB_SETTINGS_FILE", {});
    const auto point = [] (const juce::String& value)
    {
       #if JUCE_WINDOWS
        _putenv_s ("PB_SETTINGS_FILE", value.toRawUTF8());
       #else
        if (value.isEmpty()) unsetenv ("PB_SETTINGS_FILE"); else setenv ("PB_SETTINGS_FILE", value.toRawUTF8(), 1);
       #endif
    };
    point (scratch.getFullPathName());

    gui::FooterBar footer;
    footer.setSize (960, 26);
    footer.setChain (RecipeGenerator::generate (0x5EED1234u), Overrides {});
    footer.setHostInfo (48000.0, 252);

    juce::Image image (juce::Image::ARGB, footer.getWidth(), footer.getHeight(), true);
    {
        juce::Graphics g (image);
        footer.paintEntireComponent (g, false);
    }

    for (int x = 0; x < footer.getWidth(); x += 2)
    {
        const juce::Point<float> at (static_cast<float> (x), 13.0f);
        const juce::MouseEvent event (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(),
                                      1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &footer, &footer, juce::Time(), at, juce::Time(),
                                      1, false);
        footer.mouseDown (event);
        footer.mouseUp (event);
    }

    const auto language = pb::i18n::current();
    const auto written = scratch.existsAsFile();
    point (before);
    scratch.deleteFile();

    CHECK (language == pb::Language::english);
    CHECK_FALSE (written);
}

TEST_CASE ("Seeds and presets do not depend on the language", "[language][preset]")
{
    const auto seedValue = 0x5EED1234u;
    const auto recipe = RecipeGenerator::generate (seedValue);

    ModuleId module = ModuleId::glue;

    for (int i = 0; i < numEffectModules && module == ModuleId::glue; ++i)
        if (recipe.isActive (static_cast<ModuleId> (i)) && static_cast<ModuleId> (i) != ModuleId::time)
            module = static_cast<ModuleId> (i);

    REQUIRE (module != ModuleId::glue);

    Overrides stored;
    overrides::toggleLock (stored, recipe, module);
    overrides::setParam (stored, module, paramTable (module).specs[1].name, 0.25);

    persist::Preset preset;
    preset.name = "Test";
    preset.state.seed = seed::toString (seedValue);
    preset.state.overrides = stored;

    const auto seedEnglish = delta::toString (seedValue, recipe, stored);
    const auto presetEnglish = persist::toJson (preset);

    const German german;

    CHECK (delta::toString (seedValue, recipe, stored) == seedEnglish);
    CHECK (persist::toJson (preset) == presetEnglish);

    // And a preset written in one language loads in the other, with the same values.
    persist::Preset loaded;
    REQUIRE (persist::fromJson (presetEnglish, loaded));
    CHECK (loaded.state.overrides == stored);
}
