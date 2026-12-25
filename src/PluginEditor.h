#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "i18n/PbI18n.h"
#include "gui/AddModuleMenu.h"
#include "gui/MachineArt.h"
#include "gui/ModulePanel.h"
#include "gui/SeedMenu.h"
#include "gui/SlotMachine.h"

namespace shufflefx
{

/** The editor: the slot machine (DESIGN.md 12, D-145).

    The machine, and over it the open module, the add menu and the seeds. They are drawn on a sheet of fixed
    size; the window scales the sheet as a whole. The components draw and report; this class maps what they
    report onto the processor and the host parameters. The GUI reads state and writes overrides; it never
    touches a DSP object (CLAUDE.md, GUI). */
class ShuffleFXEditor final : public juce::AudioProcessorEditor,
                             private juce::Timer,
                             private pb::i18n::Listener
{
public:
    explicit ShuffleFXEditor (ShuffleFXProcessor&);
    ~ShuffleFXEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Hands the current state to every child. Called after anything that can change the chain. `motion` says
        how the machine gets there. */
    void refreshFromProcessor (gui::Motion motion = gui::Motion::none, ModuleId moved = ModuleId::glue);

    /** Which host parameter a master control writes. The one place the mapping lives. */
    juce::AudioProcessorParameter* parameterFor (gui::SlotMachine::Control control) const noexcept;

    /** A shuffle the machine is already spinning for has arrived: the reels learn where to stop. */
    void pollShuffle();

    void connectMachine();
    void connectPanel();
    void connectSeedMenu();

    void showSeedMenu();
    void showAddMenu();
    void openModule (ModuleId module);
    void closeOverlays();

    /** Reads the host parameters (the host can move them without telling us) and the signal tap, thirty times
        a second. */
    void timerCallback() override;

    /** English or German was chosen, here or in another Faderhaus plugin: every text is read again (D-136). */
    void languageChanged() override;

    ShuffleFXProcessor& shuffleProcessor;

    gui::MachineArt art;
    juce::Component sheet;                    ///< the machine's own coordinates, 1414 x 820
    gui::SlotMachine machine { art };
    gui::ModulePanel panel { art };
    gui::AddModuleMenu addMenu { art };
    gui::SeedMenu seedMenu;
    juce::TooltipWindow tooltips { this, 900 };

    std::unique_ptr<juce::FileChooser> fileChooser;   ///< preset export and import, alive while open

    /** Drives the reels, the lever and the bulbs, once per picture of the screen. */
    juce::VBlankAttachment frames;

    float levelLeft = 0.0f, levelRight = 0.0f;
    double lastAmount = -1.0;
    gui::Motion spinMotion = gui::Motion::lever;      ///< how the pending spin ends

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShuffleFXEditor)
};

} // namespace shufflefx
