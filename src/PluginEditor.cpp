#include "PluginEditor.h"
#include "i18n/PbI18n.h"

#include "core/OverrideRules.h"
#include "core/SeedDelta.h"
#include "gui/Layout.h"
#include "gui/Theme.h"
#include "persist/Preset.h"

namespace shufflefx
{

namespace
{

juce::String percent (double value) { return juce::String (juce::roundToInt (value)) + " %"; }

/** The normalised value. `getValue` is public on the base and private on the float subclass. */
double normalised (const juce::AudioProcessorParameter* parameter) { return parameter->getValue(); }

juce::String decibels (double value)
{
    const auto rounded = std::round (value * 10.0) / 10.0;
    const auto text = juce::String (rounded, 1);
    return (rounded > 0.0 ? "+" : "")
         + (pb::i18n::current() == pb::Language::german ? text.replaceCharacter ('.', ',') : text) + " dB";
}

} // namespace

ShuffleFXEditor::ShuffleFXEditor (ShuffleFXProcessor& p)
    : AudioProcessorEditor (&p), shuffleProcessor (p)
{
    // --- header ----------------------------------------------------------------------------------------
    header.onPress = [this] (gui::HeaderBar::Button button)
    {
        switch (button)
        {
            case gui::HeaderBar::Button::shuffle:
                shuffleProcessor.shuffle();
                hideSeedMenu();
                break;

            case gui::HeaderBar::Button::seeds:
                if (seedMenu.isVisible())
                    hideSeedMenu();
                else
                    showSeedMenu();
                return;

            case gui::HeaderBar::Button::undo:      shuffleProcessor.undo(); break;
            case gui::HeaderBar::Button::redo:      shuffleProcessor.redo(); break;
            case gui::HeaderBar::Button::unlockAll: shuffleProcessor.unlockAll(); break;
        }

        refreshFromProcessor();
    };

    header.onModeChosen = [this] (Mode mode)
    {
        shuffleProcessor.setMode (mode);
        refreshFromProcessor();
    };

    addAndMakeVisible (header);

    // --- master ----------------------------------------------------------------------------------------
    master.onValueChange = [this] (gui::MasterSection::Control control, double normalised)
    {
        if (auto* parameter = parameterFor (control))
            parameter->setValueNotifyingHost (static_cast<float> (normalised));
    };
    master.onGestureStart = [this] (gui::MasterSection::Control control)
    {
        if (auto* parameter = parameterFor (control))
            parameter->beginChangeGesture();
    };
    master.onGestureEnd = [this] (gui::MasterSection::Control control)
    {
        if (auto* parameter = parameterFor (control))
            parameter->endChangeGesture();
    };
    master.onDefaultRequested = [this] (gui::MasterSection::Control control)
    {
        if (auto* parameter = parameterFor (control))
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (parameter->getDefaultValue());
            parameter->endChangeGesture();
        }
    };
    master.onHostMenuRequested = [this] (gui::MasterSection::Control control)
    {
        // The host's own menu - automation, MIDI learn. Not ours to build (D-123).
        auto* parameter = parameterFor (control);
        auto* context = getHostContext();

        if (parameter == nullptr || context == nullptr)
            return;

        if (auto menu = context->getContextMenuForParameter (parameter))
            menu->showNativeMenu (getMouseXYRelative());
    };

    addAndMakeVisible (master);

    // --- rack ------------------------------------------------------------------------------------------
    const auto act = [this] (void (ShuffleFXProcessor::*method) (ModuleId))
    {
        return [this, method] (ModuleId module)
        {
            (shuffleProcessor.*method) (module);
            refreshFromProcessor();
        };
    };

    rack.onToggleBypass = act (&ShuffleFXProcessor::toggleBypass);
    rack.onToggleLock = act (&ShuffleFXProcessor::toggleLock);
    rack.onReroll = act (&ShuffleFXProcessor::rerollModule);
    rack.onRemove = act (&ShuffleFXProcessor::removeModule);
    rack.onRestore = act (&ShuffleFXProcessor::addModule);
    rack.onReset = act (&ShuffleFXProcessor::resetModule);

    rack.onReorder = [this] (ModuleId module, int toIndex)
    {
        shuffleProcessor.reorderModule (module, toIndex);
        refreshFromProcessor();
    };
    rack.onParamChanged = [this] (ModuleId module, const juce::String& key, double value)
    {
        shuffleProcessor.setParam (module, key, value);
        refreshFromProcessor();
    };
    rack.onParamReset = [this] (ModuleId module, const juce::String& key)
    {
        shuffleProcessor.clearParam (module, key);
        refreshFromProcessor();
    };
    rack.onEditFinished = [this] { shuffleProcessor.finishEdit(); refreshFromProcessor(); };
    rack.onAddRequested = [this] { showAddMenu(); };
    rack.onOpenChanged = [] (std::optional<ModuleId>) {};

    addAndMakeVisible (rack);
    addAndMakeVisible (footer);

    // --- seeds popover ---------------------------------------------------------------------------------
    seedMenu.onLoad = [this] (const juce::String& text)
    {
        if (! shuffleProcessor.setSeedText (text))
            return false;

        hideSeedMenu();
        refreshFromProcessor();
        return true;
    };
    seedMenu.onLoadFavorite = [this] (const persist::Favorites::Entry& entry)
    {
        if (! shuffleProcessor.loadFavorite (entry))
            return false;

        hideSeedMenu();
        refreshFromProcessor();
        return true;
    };
    seedMenu.onCopy = [this]
    {
        // The chain as it stands, edits included: a plain seed when there are none (DESIGN.md 12.5).
        juce::SystemClipboard::copyTextToClipboard (shuffleProcessor.getModifiedSeedText());
    };
    seedMenu.onToggleFavorite = [this] (const juce::String& seedText)
    {
        bool removed = false;

        for (const auto& entry : shuffleProcessor.getFavorites())
            if (entry.seedString == seedText)
            {
                shuffleProcessor.removeFavorite (entry.name);
                removed = true;
            }

        if (! removed)
            shuffleProcessor.saveFavoriteSeed (seedText, seedText);

        seedMenu.setFavorites (shuffleProcessor.getFavorites());
    };
    seedMenu.onSaveFavorite = [this] (const juce::String& typed)
    {
        // A name the user gives, or the seed itself. Saving under an existing name replaces that favourite:
        // the user asked for this chain under this name (D-134).
        const auto name = typed.isNotEmpty() ? typed : shuffleProcessor.getModifiedSeedText();

        if (! shuffleProcessor.saveFavorite (name))
        {
            shuffleProcessor.removeFavorite (name);
            shuffleProcessor.saveFavorite (name);
        }

        seedMenu.setFavorites (shuffleProcessor.getFavorites());
        seedMenu.setTab (gui::SeedMenu::Tab::favorites);
    };
    seedMenu.onExport = [this] (const juce::String& typed)
    {
        const auto name = typed.isNotEmpty() ? typed : shuffleProcessor.getSeedText();
        const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                               .getChildFile (juce::File::createLegalFileName (name) + persist::Preset::fileExtension);

        fileChooser = std::make_unique<juce::FileChooser> (pb::tr ("preset.export"), start,
                                                           juce::String ("*") + persist::Preset::fileExtension);
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, name] (const juce::FileChooser& chooser)
                                  {
                                      auto file = chooser.getResult();

                                      if (file == juce::File())
                                          return;

                                      file = file.withFileExtension (persist::Preset::fileExtension);
                                      file.replaceWithText (shuffleProcessor.exportPreset (name), false, false, "\n");
                                  });
    };
    seedMenu.onImport = [this]
    {
        fileChooser = std::make_unique<juce::FileChooser> (pb::tr ("preset.import"),
                                                           juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                           juce::String ("*") + persist::Preset::fileExtension);
        fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
                                  {
                                      const auto file = chooser.getResult();

                                      if (file == juce::File() || ! shuffleProcessor.importPreset (file.loadFileAsString()))
                                          return;

                                      hideSeedMenu();
                                      refreshFromProcessor();
                                  });
    };
    seedMenu.onDismiss = [this] { hideSeedMenu(); };
    addChildComponent (seedMenu);

    // --- add menu --------------------------------------------------------------------------------------
    addMenu.onAdd = [this] (ModuleId module)
    {
        shuffleProcessor.addModule (module);
        hideAddMenu();
        refreshFromProcessor();
    };
    addMenu.onDismiss = [this] { hideAddMenu(); };
    addChildComponent (addMenu);

    setResizable (false, false);
    setSize (theme::size::windowWidth, theme::size::windowHeight);

    refreshFromProcessor();

    openedAtMs = juce::Time::currentTimeMillis();
    startTimerHz (30);
    timerCallback();
}

void ShuffleFXEditor::refreshFromProcessor()
{
    const auto modified = shuffleProcessor.getModifiedSeedText();

    header.setSeedText (shuffleProcessor.getSeedText());
    header.setEdited (modified != shuffleProcessor.getSeedText());
    header.setMode (shuffleProcessor.getRecipe().mode);
    header.setUndoState (shuffleProcessor.canUndo(), shuffleProcessor.canRedo());
    header.setLockedCount (overrides::lockedCount (shuffleProcessor.getOverrides()));

    seedMenu.setSeedText (shuffleProcessor.getSeedText(), modified);

    footer.setChain (shuffleProcessor.getRecipe(), shuffleProcessor.getOverrides());
    footer.setHostInfo (shuffleProcessor.getSampleRate(), shuffleProcessor.getLatencySamples());

    lastAmount = shuffleProcessor.getParameterHandles().amount->get();
    rack.setChain (shuffleProcessor.getEffectiveRecipe(), shuffleProcessor.getRecipe(), &shuffleProcessor.getOverrides(), lastAmount);
    addMenu.setUnits (rack.getUnits());

    repaint();
}

void ShuffleFXEditor::showSeedMenu()
{
    hideAddMenu();

    // Both lists are read when the menu opens, not held: another instance may have shuffled or saved
    // something since (D-118).
    seedMenu.setHistory (shuffleProcessor.getSeedHistory (gui::SeedMenu::maxRows));
    seedMenu.setFavorites (shuffleProcessor.getFavorites());
    seedMenu.setSeedText (shuffleProcessor.getSeedText(), shuffleProcessor.getModifiedSeedText());
    seedMenu.setAnchor ({ header.seedBounds().getX() - 2, gui::Layout::headerHeight - 6 });
    seedMenu.prepareToShow();

    seedMenu.setVisible (true);
    seedMenu.toFront (true);
    header.setSeedsOpen (true);
}

void ShuffleFXEditor::hideSeedMenu()
{
    seedMenu.setVisible (false);
    header.setSeedsOpen (false);
}

void ShuffleFXEditor::showAddMenu()
{
    hideSeedMenu();
    addMenu.setUnits (rack.getUnits());
    addMenu.setVisible (true);
    addMenu.toFront (false);
    rack.setAddMenuOpen (true);
}

void ShuffleFXEditor::hideAddMenu()
{
    addMenu.setVisible (false);
    rack.setAddMenuOpen (false);
}

juce::AudioProcessorParameter* ShuffleFXEditor::parameterFor (gui::MasterSection::Control control) const noexcept
{
    const auto& handles = shuffleProcessor.getParameterHandles();

    switch (control)
    {
        case gui::MasterSection::Control::globalMix: return handles.globalMix;
        case gui::MasterSection::Control::amount:    return handles.amount;
        case gui::MasterSection::Control::width:     return handles.width;
        case gui::MasterSection::Control::inGain:    return handles.inGain;
        case gui::MasterSection::Control::outGain:   return handles.outGain;
    }

    return nullptr;
}

void ShuffleFXEditor::languageChanged()
{
    refreshFromProcessor();
    pb::applyLanguage (*this);
}

void ShuffleFXEditor::timerCallback()
{
    using Control = gui::MasterSection::Control;
    const auto& handles = shuffleProcessor.getParameterHandles();
    constexpr auto gainOrigin = 24.0 / 36.0;

    master.setControl (Control::globalMix, normalised (handles.globalMix), 0.0, percent (handles.globalMix->get() * 100.0));
    master.setControl (Control::amount, normalised (handles.amount), 0.0, percent (handles.amount->get() * 100.0));
    master.setControl (Control::width, normalised (handles.width), 0.0, percent (handles.width->get()));
    master.setControl (Control::inGain, normalised (handles.inGain), gainOrigin, decibels (handles.inGain->get()));
    master.setControl (Control::outGain, normalised (handles.outGain), gainOrigin, decibels (handles.outGain->get()));

    // Amount is a host parameter and moves what the knobs and sliders show (DESIGN.md 9.2).
    if (! juce::exactlyEqual (static_cast<double> (handles.amount->get()), lastAmount))
        refreshFromProcessor();

    // The signal tap: the last 72 points of input and output, and the output peaks with a falling meter.
    {
        std::vector<float> in (72), out (72);
        shuffleProcessor.getScopeTap().history (72, [&] (int i, float a, float b)
        {
            in[static_cast<size_t> (i)] = a;
            out[static_cast<size_t> (i)] = b;
        });
        master.setSignal (in, out);

        const auto toMeter = [] (float peak)
        {
            // -48 dBFS to 0 dBFS over the segments.
            const auto db = juce::Decibels::gainToDecibels (peak, -100.0f);
            return juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
        };

        levelLeft = juce::jmax (toMeter (shuffleProcessor.getScopeTap().takePeak (0)), levelLeft - 0.04f);
        levelRight = juce::jmax (toMeter (shuffleProcessor.getScopeTap().takePeak (1)), levelRight - 0.04f);
        master.setLevels (levelLeft, levelRight);
    }

    header.setShufflePending (shuffleProcessor.getCrossfadeStatus().pending);
    rack.setClock (static_cast<double> (juce::Time::currentTimeMillis() - openedAtMs) * 0.001, 2.0);
}

void ShuffleFXEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::colour::bg);
}

void ShuffleFXEditor::resized()
{
    const auto layout = gui::Layout::forWindow (getLocalBounds());

    header.setBounds (layout.header);
    master.setBounds (layout.master);
    rack.setBounds (layout.rack);
    footer.setBounds (layout.footer);

    seedMenu.setBounds (getLocalBounds());
    addMenu.setBounds (getLocalBounds());
}

} // namespace shufflefx
