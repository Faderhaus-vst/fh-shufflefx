#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "core/ChainState.h"
#include "core/Recipe.h"
#include "core/UndoHistory.h"
#include "core/Variety.h"
#include "dsp/ScopeTap.h"
#include "dsp/NextShuffle.h"
#include "dsp/ShuffleEngine.h"
#include "persist/Favorites.h"
#include "persist/History.h"

namespace shufflefx
{

/** The plugin: host concerns on the outside, ShuffleEngine on the inside.

    The processor owns the seed and the project state, turns a seed into a Recipe, and hands that to the
    engine. It does not touch a module or a buffer itself beyond duplicating a mono input. */
class ShuffleFXProcessor final : public juce::AudioProcessor
{
public:
    ShuffleFXProcessor();

    /** With files of its own for the seed history and the favourites, for tests and tools: the real ones are
        shared by every instance on the machine and belong to the user. */
    ShuffleFXProcessor (const juce::File& historyFile, const juce::File& favoritesFile);

    ~ShuffleFXProcessor() override = default;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Message-thread only. */
    const ChainState& getChainState() const noexcept { return chainState; }

    /** The seed as displayed, e.g. "V3-K7M3-QX9". Message thread. */
    juce::String getSeedText() const { return chainState.seed; }

    /** The same seed with the overrides that sound appended: "V3-K7M3-QX9*7FA2C1" (DESIGN.md 4.1, 10.6).

        Identical to `getSeedText()` when nothing has been changed, so a copy of an untouched chain is a
        plain seed and not one with an empty tail. */
    juce::String getModifiedSeedText() const;

    /** Message thread. Takes a seed string **or a modified seed**; returns false and changes nothing if it
        does not parse. Locked, added and removed modules keep what they hold (D-140). A delta that fails its checksum takes the whole string down with it: half a delta
        would be a chain nobody can name (docs/SEED_FORMAT.md). */
    bool setSeedText (const juce::String& text);

    /** Message thread. SHUFFLE: steps to the next seed (D-76) and rebuilds the chain. True when that has
        happened. False when the next seed is not known yet: then it is being worked out, and `finishShuffle`
        says when it has happened (D-146). Asking again before that is still one shuffle. */
    bool requestShuffle();

    /** Message thread, regularly while a shuffle is pending. True once, when it has happened. */
    bool finishShuffle();

    bool isShufflePending() const noexcept { return shuffleWanted; }

    /** Message thread, regularly while the editor is open: prepares the next shuffle once things are quiet.
        True when it is prepared. */
    bool prepareShuffle (double nowMs);

    /** Message thread, when the editor closes: drops a pending shuffle and what was prepared, and waits for
        the thread. */
    void stopShuffling();

    /** The style the next shuffle rolls in (D-145). What plays does not change. */
    void setNextMode (Mode mode) { chainState.nextMode = mode; recordUndoStep(); }
    Mode getNextMode() const noexcept { return chainState.nextMode; }

    /** INSTANT: the lever spins short (D-145). Saved with the project; no undo step and no host parameter. */
    void setInstantSpin (bool on) noexcept { chainState.instantSpin = on; }
    bool isInstantSpin() const noexcept { return chainState.instantSpin; }

    /** How many reels the machine has: the modules in the chain, bypassed ones too, without Glue. */
    int reelCount() const noexcept;

    /** What the current seed produces, before the user's changes. The chain bar reads this: a bypassed
        module keeps its place here, which is what DESIGN.md 10.4 asks for. Message thread. */
    const Recipe& getRecipe() const noexcept { return recipe; }

    /** What actually plays: the same recipe with the overrides written into it. The panel reads this, so
        that a re-rolled module shows the values it now has rather than the ones the seed drew. */
    const Recipe& getEffectiveRecipe() const noexcept { return effective; }

    const Overrides& getOverrides() const noexcept { return chainState.overrides; }

    /** The eight things the GUI can do to a module (DESIGN.md 10.2 to 10.5). Each applies a rule from
        `overrides::` and then rebuilds the chain; none of them touches a DSP object. Message thread. */
    void removeModule (ModuleId);
    void addModule (ModuleId);
    ModuleId addRandomModule();      ///< RANDOM in the add menu; returns what came, Glue when nothing did
    void restoreModule (ModuleId);   ///< takes a removal back, without a lock (D-144)
    void toggleLock (ModuleId);
    void toggleBypass (ModuleId);
    void rerollModule (ModuleId);
    void resetModule (ModuleId);
    void setParam (ModuleId, const juce::String& name, double value);
    void clearParam (ModuleId, const juce::String& name);

    /** Takes every lock off and leaves the values alone (DESIGN.md 10.2). */
    /** Moves a module in the chain by hand. Beats the ordering rules, unlike a lock (D-113, D-116). */
    void reorderModule (ModuleId, int toIndex);

    void unlockAll();

    /** Undo and redo, per instance and runtime only (D-25). A step is seed and overrides together. */
    bool canUndo() const noexcept { return undoHistory.canUndo(); }
    bool canRedo() const noexcept { return undoHistory.canRedo(); }
    void undo();
    void redo();

    /** Whether a shuffle right now would be held back, and whether one already is (D-100).

        Carried whether or not the GUI shows it. Message thread; the value comes from an atomic the audio
        thread writes once per block. */
    ShuffleEngine::CrossfadeStatus getCrossfadeStatus() const noexcept
    {
        return engine.getCrossfadeStatus();
    }

    /** The seeds this and every other instance has shuffled through, newest first (DESIGN.md 12.5). */
    juce::StringArray getSeedHistory (int count = 50) const { return seedHistory.recent (count); }

    /** The saved chains, newest first. Read from disk each time: another instance may have added one
        (D-118). */
    std::vector<persist::Favorites::Entry> getFavorites() const { return favorites.all(); }

    /** Keeps the current chain, edits and locks and all, under a name. Returns whether it arrived. */
    bool saveFavorite (const juce::String& name);

    /** Loads a favourite: the saved chain with its locks when it has one, otherwise its seed string through
        `setSeedText` (D-140). Returns false and changes nothing when neither parses. Message thread. */
    bool loadFavorite (const persist::Favorites::Entry& entry);

    bool removeFavorite (const juce::String& name) { return favorites.remove (name); }

    /** Keeps a given seed string as a favourite, for the star on a history row. The current chain goes
        through `saveFavorite`, which stores the modified seed. */
    bool saveFavoriteSeed (const juce::String& name, const juce::String& seedText)
    {
        return favorites.add (name.trim(), seedText.trim(), juce::Time::currentTimeMillis());
    }

    /** A preset file of the chain as it stands, with the five host parameters (D-134). */
    juce::String exportPreset (const juce::String& name) const;

    /** Loads a preset file: chain and host parameters. False, and nothing changed, when it is not one. */
    bool importPreset (const juce::String& json);

    /** The input and output history and the output peaks for the master display. Read only (D-133). */
    ScopeTap& getScopeTap() noexcept { return scopeTap; }

    /** A drag finished. `setParam` deliberately records nothing - a drag is many calls and one action, and
        a step per pixel would make undo useless - so the editor says when the mouse came up. */
    void finishEdit() { recordUndoStep(); }

    /** The five performance controls, as host parameters (DESIGN.md 4.5, D-80). They are the single source
        of truth for these values: the state chunk does not carry them, and neither does the ChainState. */
    struct Parameters
    {
        juce::AudioParameterFloat* amount = nullptr;
        juce::AudioParameterFloat* globalMix = nullptr;
        juce::AudioParameterFloat* inGain = nullptr;
        juce::AudioParameterFloat* outGain = nullptr;
        juce::AudioParameterFloat* width = nullptr;
    };

    const Parameters& getParameterHandles() const noexcept { return parameters; }

    /** How wide the user made the editor, for as long as this instance lives. 0 = never opened. */
    int editorWidth = 0;

    /** The generator version of the current seed. */
    int getSeedVersion() const noexcept { return seedVersion; }

private:
    /** Regenerates the recipe from the current seed and hands it to the engine. Message thread. */
    void refreshRecipe();

    /** Puts a whole `ChainState` back - seed and overrides together, which is the only pair that ever
        existed at one moment (D-25). Used by undo, redo and by the host restoring a project. */
    void applyState (const ChainState& state);

    /** One user action finished. Everything the GUI can do calls this, which is what makes a step a step
        rather than a keystroke. */
    void recordUndoStep() { undoHistory.record (chainState); }

    /** Audio thread. One atomic read per parameter, once per block. */
    PerformanceControls readControls() const noexcept;

    ChainState chainState;
    UndoHistory undoHistory;
    persist::History seedHistory;
    persist::Favorites favorites;
    ShuffleEngine engine;
    ScopeTap scopeTap;
    Parameters parameters;

    std::uint32_t seedValue = 0;
    std::uint32_t randomRound = 0;   ///< how often RANDOM was asked, so it does not repeat itself

    /** The generator version the seed was drawn with. A seed keeps its version through edits and mode
        changes; only SHUFFLE moves to the current one (D-141). */
    int seedVersion = currentGeneratorVersion;

    /** The fingerprints of the last results, for the near-duplicate check in `shuffle` (D-141). */
    variety::History varietyHistory;

    /** What a shuffle would have to answer right now. */
    NextShuffle::Question shuffleQuestion() const;

    /** Renders the shuffle candidates on its own thread (D-143, D-146). Knows nothing of this object. */
    NextShuffle nextShuffle;
    std::atomic<bool> shuffleWanted { false };

    Recipe recipe;
    Recipe effective;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShuffleFXProcessor)
};

} // namespace shufflefx
