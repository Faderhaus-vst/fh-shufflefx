#include "PluginEditor.h"
#include "i18n/PbI18n.h"

#include "core/OverrideRules.h"
#include "core/SeedDelta.h"
#include "gui/Theme.h"
#include "persist/Preset.h"

#include <algorithm>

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
    : AudioProcessorEditor (&p), shuffleProcessor (p),
      frames (this, [this] { pollShuffle(); machine.advance (juce::Time::getMillisecondCounterHiRes()); })
{
    setOpaque (true);
    addAndMakeVisible (sheet);
    sheet.setSize (theme::size::windowWidth, theme::size::windowHeight);
    sheet.addAndMakeVisible (machine);
    sheet.addChildComponent (panel);
    sheet.addChildComponent (addMenu);
    sheet.addChildComponent (seedMenu);
    seedMenu.setBounds (sheet.getLocalBounds());

    connectMachine();
    connectPanel();
    connectSeedMenu();
    refreshFromProcessor();

    // The machine is a picture: it keeps its shape. It opens as large as the screen comfortably has room for,
    // or as the user left it.
    auto width = shuffleProcessor.editorWidth;

    if (width <= 0)
    {
        width = theme::size::windowWidth;

        if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto room = display->userBounds.toDouble();
            const auto fits = juce::jmin (room.getWidth() * 0.92 / theme::size::windowWidth, room.getHeight() * 0.84 / theme::size::windowHeight);
            width = juce::roundToInt (theme::size::windowWidth * juce::jlimit (0.5, 1.0, fits));
        }
    }

    constexpr auto aspect = static_cast<double> (theme::size::windowWidth) / theme::size::windowHeight;
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (aspect);
    setResizeLimits (theme::size::windowWidth / 2, theme::size::windowHeight / 2, theme::size::windowWidth * 2, theme::size::windowHeight * 2);
    setSize (width, juce::roundToInt (width / aspect));

    startTimerHz (30);
    timerCallback();
}

ShuffleFXEditor::~ShuffleFXEditor() { shuffleProcessor.stopShuffling(); }

void ShuffleFXEditor::pollShuffle()
{
    if (shuffleProcessor.finishShuffle())
        refreshFromProcessor (spinMotion);
}

void ShuffleFXEditor::connectMachine()
{
    using Control = gui::SlotMachine::Control;

    machine.onSpin = [this] (gui::Motion motion)
    {
        closeOverlays();
        spinMotion = motion;

        // Prepared, it is there at once. If not, the reels turn already while it is worked out (D-146).
        if (shuffleProcessor.requestShuffle())
            refreshFromProcessor (motion);
        else
            machine.spinBlind();
    };

    machine.onInstantToggled = [this] (bool on) { shuffleProcessor.setInstantSpin (on); machine.setInstant (on); };
    machine.onSeeds = [this] { seedMenu.isVisible() ? closeOverlays() : showSeedMenu(); };
    machine.onUndo = [this] { shuffleProcessor.undo(); refreshFromProcessor(); };
    machine.onRedo = [this] { shuffleProcessor.redo(); refreshFromProcessor(); };
    machine.onReleaseAll = [this] { shuffleProcessor.unlockAll(); refreshFromProcessor(); };
    machine.onAdd = [this] { showAddMenu(); };
    machine.onOpen = [this] (ModuleId module) { openModule (module); };
    machine.onModeChosen = [this] (Mode mode) { shuffleProcessor.setNextMode (mode); refreshFromProcessor(); };

    machine.onToggleHold = [this] (ModuleId module) { shuffleProcessor.toggleLock (module); refreshFromProcessor(); };
    machine.onToggleBypass = [this] (ModuleId module) { shuffleProcessor.toggleBypass (module); refreshFromProcessor(); };
    machine.onReroll = [this] (ModuleId module) { shuffleProcessor.rerollModule (module); refreshFromProcessor (gui::Motion::single, module); };
    machine.onRemove = [this] (ModuleId module) { shuffleProcessor.removeModule (module); refreshFromProcessor(); };
    machine.onRestore = [this] (ModuleId module) { shuffleProcessor.restoreModule (module); refreshFromProcessor(); };
    machine.onReorder = [this] (ModuleId module, int toIndex) { shuffleProcessor.reorderModule (module, toIndex); refreshFromProcessor(); };

    machine.onParamChanged = [this] (ModuleId module, const juce::String& key, double value) { shuffleProcessor.setParam (module, key, value); refreshFromProcessor(); };
    machine.onParamReset = [this] (ModuleId module, const juce::String& key) { shuffleProcessor.clearParam (module, key); refreshFromProcessor(); };
    machine.onEditFinished = [this] { shuffleProcessor.finishEdit(); refreshFromProcessor(); };

    machine.onValueChange = [this] (Control control, double value)
    {
        if (auto* parameter = parameterFor (control))
            parameter->setValueNotifyingHost (static_cast<float> (value));
    };
    machine.onGestureStart = [this] (Control control)
    {
        if (auto* parameter = parameterFor (control))
            parameter->beginChangeGesture();
    };
    machine.onGestureEnd = [this] (Control control)
    {
        if (auto* parameter = parameterFor (control))
            parameter->endChangeGesture();
    };
    machine.onDefaultRequested = [this] (Control control)
    {
        // The double click comes inside the gesture its second press has opened.
        if (auto* parameter = parameterFor (control))
            parameter->setValueNotifyingHost (parameter->getDefaultValue());
    };
    machine.onHostMenuRequested = [this] (Control control)
    {
        // The host's own menu - automation, MIDI learn. Not ours to build (D-123).
        auto* parameter = parameterFor (control);
        auto* context = getHostContext();

        if (parameter == nullptr || context == nullptr)
            return;

        if (auto menu = context->getContextMenuForParameter (parameter))
            menu->showNativeMenu (getMouseXYRelative());
    };
}

void ShuffleFXEditor::connectPanel()
{
    panel.onClose = [this] { closeOverlays(); };
    panel.onToggleHold = [this] (ModuleId module) { shuffleProcessor.toggleLock (module); refreshFromProcessor(); };
    panel.onToggleBypass = [this] (ModuleId module) { shuffleProcessor.toggleBypass (module); refreshFromProcessor(); };
    panel.onReroll = [this] (ModuleId module) { shuffleProcessor.rerollModule (module); refreshFromProcessor(); };
    panel.onReset = [this] (ModuleId module) { shuffleProcessor.resetModule (module); refreshFromProcessor(); };
    panel.onParamChanged = machine.onParamChanged;
    panel.onParamReset = machine.onParamReset;
    panel.onEditFinished = machine.onEditFinished;

    addMenu.onAdd = [this] (ModuleId module)
    {
        shuffleProcessor.addModule (module);
        closeOverlays();
        refreshFromProcessor (gui::Motion::single, module);
    };
    addMenu.onRandom = [this]
    {
        const auto module = shuffleProcessor.addRandomModule();
        closeOverlays();
        refreshFromProcessor (gui::Motion::single, module);
    };
    addMenu.onDismiss = [this] { closeOverlays(); };
}

void ShuffleFXEditor::connectSeedMenu()
{
    seedMenu.onLoad = [this] (const juce::String& text)
    {
        if (! shuffleProcessor.setSeedText (text))
            return false;

        closeOverlays();
        refreshFromProcessor();
        return true;
    };
    seedMenu.onLoadFavorite = [this] (const persist::Favorites::Entry& entry)
    {
        if (! shuffleProcessor.loadFavorite (entry))
            return false;

        closeOverlays();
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

                                      closeOverlays();
                                      refreshFromProcessor();
                                  });
    };
    seedMenu.onDismiss = [this] { closeOverlays(); };
}

void ShuffleFXEditor::refreshFromProcessor (gui::Motion motion, ModuleId moved)
{
    const auto modified = shuffleProcessor.getModifiedSeedText();
    const auto& playing = shuffleProcessor.getEffectiveRecipe();
    const auto& rolled = shuffleProcessor.getRecipe();
    const auto* stored = &shuffleProcessor.getOverrides();

    machine.setSeedText (shuffleProcessor.getSeedText());
    machine.setEdited (modified != shuffleProcessor.getSeedText());
    machine.setMode (shuffleProcessor.getNextMode());
    machine.setInstant (shuffleProcessor.isInstantSpin());
    machine.setUndoState (shuffleProcessor.canUndo(), shuffleProcessor.canRedo());
    machine.setHostInfo (shuffleProcessor.getSampleRate(), shuffleProcessor.getLatencySamples());

    seedMenu.setSeedText (shuffleProcessor.getSeedText(), modified);

    lastAmount = shuffleProcessor.getParameterHandles().amount->get();
    machine.setChain (playing, rolled, stored, lastAmount, motion, moved);

    // Something else was loaded before the shuffle came.
    if (machine.isBlind() && ! shuffleProcessor.isShufflePending())
        machine.standStill();

    addMenu.setUnits (machine.getUnits());

    // The open module follows, and closes when its reel has gone.
    if (panel.isVisible())
    {
        const auto module = panel.getModule();
        const auto& units = machine.getUnits();
        const auto unit = std::find_if (units.begin(), units.end(), [module] (const auto& u) { return u.module == module && ! u.removedByHand; });

        if (unit == units.end())
            panel.setVisible (false);
        else
            panel.setModule (*unit, gui::model::buildFields (playing, rolled, module, stored, lastAmount), playing);
    }
}

void ShuffleFXEditor::showSeedMenu()
{
    closeOverlays();

    // Both lists are read when the menu opens, not held: another instance may have shuffled or saved
    // something since (D-118).
    seedMenu.setHistory (shuffleProcessor.getSeedHistory (gui::SeedMenu::maxRows));
    seedMenu.setFavorites (shuffleProcessor.getFavorites());
    seedMenu.setSeedText (shuffleProcessor.getSeedText(), shuffleProcessor.getModifiedSeedText());
    seedMenu.prepareToShow();
    seedMenu.setVisible (true);
}

void ShuffleFXEditor::showAddMenu()
{
    closeOverlays();
    addMenu.setVisible (true);
}

void ShuffleFXEditor::openModule (ModuleId module)
{
    closeOverlays();

    for (const auto& unit : machine.getUnits())
        if (unit.module == module && ! unit.removedByHand)
        {
            const auto& playing = shuffleProcessor.getEffectiveRecipe();
            panel.setModule (unit, gui::model::buildFields (playing, shuffleProcessor.getRecipe(), module, &shuffleProcessor.getOverrides(), lastAmount), playing);
            panel.setVisible (true);
        }
}

void ShuffleFXEditor::closeOverlays()
{
    seedMenu.setVisible (false);
    addMenu.setVisible (false);
    panel.setVisible (false);
}

juce::AudioProcessorParameter* ShuffleFXEditor::parameterFor (gui::SlotMachine::Control control) const noexcept
{
    const auto& handles = shuffleProcessor.getParameterHandles();

    switch (control)
    {
        case gui::SlotMachine::Control::globalMix: return handles.globalMix;
        case gui::SlotMachine::Control::amount:    return handles.amount;
        case gui::SlotMachine::Control::width:     return handles.width;
        case gui::SlotMachine::Control::inGain:    return handles.inGain;
        case gui::SlotMachine::Control::outGain:   return handles.outGain;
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
    using Control = gui::SlotMachine::Control;
    const auto& handles = shuffleProcessor.getParameterHandles();
    constexpr auto gainOrigin = 24.0 / 36.0;

    machine.setControl (Control::globalMix, normalised (handles.globalMix), 0.0, percent (handles.globalMix->get() * 100.0));
    machine.setControl (Control::amount, normalised (handles.amount), 0.0, percent (handles.amount->get() * 100.0));
    machine.setControl (Control::width, normalised (handles.width), 0.0, percent (handles.width->get()));
    machine.setControl (Control::inGain, normalised (handles.inGain), gainOrigin, decibels (handles.inGain->get()));
    machine.setControl (Control::outGain, normalised (handles.outGain), gainOrigin, decibels (handles.outGain->get()));

    pollShuffle();
    shuffleProcessor.prepareShuffle (juce::Time::getMillisecondCounterHiRes());

    if (machine.isBlind() && ! shuffleProcessor.isShufflePending())
        refreshFromProcessor();

    // Amount is a host parameter and moves what the knobs and sliders show (DESIGN.md 9.2).
    if (! juce::exactlyEqual (static_cast<double> (handles.amount->get()), lastAmount))
        refreshFromProcessor();

    // The signal tap: the last 72 points of input and output, and the output peaks with a falling meter.
    std::vector<float> in (72), out (72);
    shuffleProcessor.getScopeTap().history (72, [&] (int i, float a, float b)
    {
        in[static_cast<size_t> (i)] = a;
        out[static_cast<size_t> (i)] = b;
    });
    machine.setSignal (in, out);

    const auto toMeter = [] (float peak)
    {
        // -48 dBFS to 0 dBFS over the segments.
        const auto db = juce::Decibels::gainToDecibels (peak, -100.0f);
        return juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    };

    levelLeft = juce::jmax (toMeter (shuffleProcessor.getScopeTap().takePeak (0)), levelLeft - 0.04f);
    levelRight = juce::jmax (toMeter (shuffleProcessor.getScopeTap().takePeak (1)), levelRight - 0.04f);
    machine.setLevels (levelLeft, levelRight);
}

void ShuffleFXEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::colour::bg);
}

void ShuffleFXEditor::resized()
{
    sheet.setTransform (juce::AffineTransform::scale (static_cast<float> (getWidth()) / theme::size::windowWidth));
    shuffleProcessor.editorWidth = getWidth();
}

} // namespace shufflefx
