#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "i18n/PbI18n.h"
#include "gui/AddModuleMenu.h"
#include "gui/FooterBar.h"
#include "gui/HeaderBar.h"
#include "gui/MasterSection.h"
#include "gui/RackView.h"
#include "gui/SeedMenu.h"

namespace shufflefx
{

/** The editor: the "Effekt-Rack" (DESIGN.md 12, D-133).

    Header, master column, rack and footer, plus two overlays - the SEEDS popover and the add menu. The
    components draw and report; this class maps what they report onto the processor and the host
    parameters. The GUI reads state and writes overrides; it never touches a DSP object (CLAUDE.md, GUI). */
class ShuffleFXEditor final : public juce::AudioProcessorEditor,
                             private juce::Timer,
                             private pb::i18n::Listener
{
public:
    explicit ShuffleFXEditor (ShuffleFXProcessor&);
    ~ShuffleFXEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Hands the current state to every child and repaints. Called after anything that can change the chain. */
    void refreshFromProcessor();

    /** Which host parameter a master control writes. The one place the mapping lives. */
    juce::AudioProcessorParameter* parameterFor (gui::MasterSection::Control control) const noexcept;

    void showSeedMenu();
    void hideSeedMenu();
    void showAddMenu();
    void hideAddMenu();

    /** Reads the host parameters (the host can move them without telling us), the signal tap and the
        clock, thirty times a second. */
    void timerCallback() override;

    /** English or German was chosen, here or in another Faderhaus plugin: every text is read again (D-136). */
    void languageChanged() override;

    ShuffleFXProcessor& shuffleProcessor;

    gui::HeaderBar header;
    gui::MasterSection master;
    gui::RackView rack;
    gui::FooterBar footer;
    gui::SeedMenu seedMenu;
    gui::AddModuleMenu addMenu;

    std::unique_ptr<juce::FileChooser> fileChooser;   ///< preset export and import, alive while open

    juce::int64 openedAtMs = 0;
    float levelLeft = 0.0f, levelRight = 0.0f;
    double lastAmount = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShuffleFXEditor)
};

} // namespace shufflefx
