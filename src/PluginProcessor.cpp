#include "PluginProcessor.h"
#include "core/OverrideRules.h"
#include "core/SeedDelta.h"
#include "PluginEditor.h"
#include "core/Hash.h"
#include "core/RecipeGenerator.h"
#include "persist/Preset.h"
#include "persist/StateChunk.h"

namespace shufflefx
{

juce::String ShuffleFXProcessor::exportPreset (const juce::String& name) const
{
    persist::Preset preset;
    preset.name = name;
    preset.state = chainState;
    preset.amount = parameters.amount->get();
    preset.mix = parameters.globalMix->get();
    preset.inGainDb = parameters.inGain->get();
    preset.outGainDb = parameters.outGain->get();
    preset.widthPercent = parameters.width->get();
    preset.chainOrder = persist::chainOrderOf (recipe);
    return persist::toJson (preset);
}

bool ShuffleFXProcessor::importPreset (const juce::String& json)
{
    persist::Preset preset;

    if (! persist::fromJson (json, preset))
        return false;

    seed::Parsed parsed;

    if (seed::parse (preset.state.seed, parsed) != seed::ParseResult::ok)
        return false;

    applyState (preset.state);

    // Locks ask for the slot of the previous recipe, which this machine does not have. When that gives a
    // different order than the one saved, the saved one is held as a hand order (D-134).
    if (! preset.chainOrder.empty() && persist::chainOrderOf (recipe) != preset.chainOrder)
    {
        chainState.overrides.order = preset.chainOrder;
        refreshRecipe();
    }

    recordUndoStep();
    seedHistory.add (chainState.seed);

    // The host parameters, each as one gesture so the host records the change like a knob turn.
    const auto set = [] (juce::AudioParameterFloat* parameter, float value)
    {
        parameter->beginChangeGesture();
        *parameter = value;
        parameter->endChangeGesture();
    };

    set (parameters.amount, preset.amount);
    set (parameters.globalMix, preset.mix);
    set (parameters.inGain, preset.inGainDb);
    set (parameters.outGain, preset.outGainDb);
    set (parameters.width, preset.widthPercent);
    return true;
}

namespace
{
/** The seed a fresh instance starts on. Fixed, because there is no permitted source of entropy and no
    reason to want one: the same empty project gives the same first sound (D-76). */
constexpr std::uint32_t initialSeedValue = 0x2A6B1D07u;

/** Ranges from D-24. The units are spelled out so the automation lane in the host reads as dB and percent
    rather than as a bare number (D-80). */
juce::AudioParameterFloat* addFloat (juce::AudioProcessor& processor, const char* id, const char* name,
                                     juce::NormalisableRange<float> range, float defaultValue,
                                     const juce::String& unit)
{
    auto* parameter = new juce::AudioParameterFloat (juce::ParameterID { id, 1 }, name, range, defaultValue,
                                                     juce::AudioParameterFloatAttributes().withLabel (unit));
    processor.addParameter (parameter);
    return parameter;
}
}

ShuffleFXProcessor::ShuffleFXProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // Ranges and defaults from D-24. Amount and Global Mix are shown as percent because that is how they
    // are discussed everywhere else in the design; the value the host automates is still 0 to 1.
    parameters.amount    = addFloat (*this, "amount",  "Amount",    { 0.0f, 1.0f },      1.0f,   "");
    parameters.globalMix = addFloat (*this, "mix",     "Global Mix",{ 0.0f, 1.0f },      1.0f,   "");
    parameters.inGain    = addFloat (*this, "inGain",  "In Gain",   { -24.0f, 12.0f, 0.1f },  0.0f,   "dB");
    parameters.outGain   = addFloat (*this, "outGain", "Out Gain",  { -24.0f, 12.0f, 0.1f },  0.0f,   "dB");
    parameters.width     = addFloat (*this, "width",   "Width",     { 0.0f, 200.0f, 0.1f }, 100.0f, "%");

    seedValue = initialSeedValue;
    chainState.seed = seed::toString (seedValue, seedVersion);
    refreshRecipe();

    undoHistory.reset (chainState);
}

PerformanceControls ShuffleFXProcessor::readControls() const noexcept
{
    // AudioParameterFloat::get() reads a std::atomic<float>, so this is the atomic read per block that the
    // audio thread is allowed to do. No locks, no allocation, no message-thread hop.
    return { parameters.amount->get(),
             parameters.globalMix->get(),
             parameters.inGain->get(),
             parameters.outGain->get(),
             parameters.width->get() };
}

void ShuffleFXProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    scopeTap.reset();

    // Latency is constant per sample rate and set only here (CLAUDE.md, Latenz). It is the sum over every
    // registered module, not over the active ones, so it does not move when the seed changes.
    setLatencySamples (engine.getLatencySamples());
}

void ShuffleFXProcessor::releaseResources()
{
    engine.reset();
}

bool ShuffleFXProcessor::saveFavorite (const juce::String& name)
{
    // The modified seed, not the plain one: what is worth keeping is the chain as it stands, and a
    // favourite that dropped the edits would be a different chain under the same name. The seed string
    // carries no lock (D-117), so the whole chain goes along with it and brings the locks back (D-140).
    return favorites.add (name.trim(), getModifiedSeedText(), juce::Time::currentTimeMillis(),
                          persist::toJson (chainState));
}

bool ShuffleFXProcessor::loadFavorite (const persist::Favorites::Entry& entry)
{
    // A favourite saved with its chain comes back as it was saved, locks included (D-140). One without -
    // a star on a history row, or one from before - is a seed string like any other.
    ChainState state;
    seed::Parsed parsed;

    if (entry.chain.isEmpty() || persist::fromJson (entry.chain, state) != persist::ParseResult::ok
        || seed::parse (state.seed, parsed) != seed::ParseResult::ok)
        return setSeedText (entry.seedString);

    applyState (state);
    recordUndoStep();
    return true;
}

juce::String ShuffleFXProcessor::getModifiedSeedText() const
{
    return delta::toString (seedValue, recipe, chainState.overrides);
}

bool ShuffleFXProcessor::setSeedText (const juce::String& text)
{
    delta::Parsed parsed;
    delta::ParseResult deltaResult {};

    if (delta::fromString (text, parsed, deltaResult) != seed::ParseResult::ok)
        return false;

    // A delta that does not parse takes the whole string with it. Accepting the seed and dropping the
    // overrides would load a chain that is neither what was pasted nor what was there before.
    if (parsed.hadDelta && deltaResult != delta::ParseResult::ok)
        return false;

    seedValue = parsed.seedValue;
    seedVersion = parsed.generatorVersion;
    chainState.seed = seed::toString (seedValue, seedVersion);

    // What the user locked stays locked and keeps its values, as through a shuffle; the seed string itself
    // carries no lock (D-117, D-140).
    chainState.overrides = overrides::forSeedLoad (chainState.overrides, effective, parsed.overrides);

    refreshRecipe();
    recordUndoStep();
    return true;
}

void ShuffleFXProcessor::shuffle()
{
    // No entropy source is permitted anywhere (CLAUDE.md, Determinismus), so the next seed is derived from
    // the current one. The walk is unpredictable to the ear and reproducible on paper (D-76). The mode stays
    // what the user chose: a shuffle draws within it and never changes it (D-134).
    // A shuffle always lands on the current generator version.
    seedVersion = currentGeneratorVersion;

    // Near-duplicate rejection (D-141): walk on along the same deterministic path until the result is far
    // enough from the last few, or take the most distant of the candidates tried. The colour modules are
    // part of the module recipe since D-142, so the fingerprint sees them like everything else.
    //
    // And every new candidate is rendered over a short probe and listened to (D-143): a chain that clips,
    // rings on, runs away or loses its bass or highs is skipped for the next one along the same walk. The
    // locked modules are in every candidate as they are, so the check only ever rolls the rest again.
    //
    // What the user asked to keep, keeps - values included, also for modules added by hand; edits on
    // unlocked modules lapse; bypass is cleared (D-29.4, D-134).
    const auto kept = overrides::forShuffle (chainState.overrides, effective);

    if (qualityChecker == nullptr)
        qualityChecker = std::make_unique<quality::Pool>();

    seedValue = quality::pickShuffle (seedValue, varietyHistory, kept, recipe, *qualityChecker);
    chainState.seed = seed::toString (seedValue, seedVersion);
    chainState.overrides = kept;

    refreshRecipe();
    recordUndoStep();

    // The list every instance shares, on disk. Not the same thing as undo, which is this instance's own
    // path and lives only as long as the editor (D-25).
    seedHistory.add (chainState.seed);
}

void ShuffleFXProcessor::reorderModule (ModuleId module, int toIndex)
{
    overrides::reorder (chainState.overrides, recipe, module, toIndex);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::unlockAll()
{
    overrides::unlockAll (chainState.overrides);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::undo()
{
    applyState (undoHistory.undo());
}

void ShuffleFXProcessor::redo()
{
    applyState (undoHistory.redo());
}

void ShuffleFXProcessor::applyState (const ChainState& state)
{
    chainState = state;

    seed::Parsed parsed;
    if (seed::parse (chainState.seed, parsed) == seed::ParseResult::ok)
    {
        seedValue = parsed.value;
        seedVersion = parsed.generatorVersion;
    }

    refreshRecipe();
}

void ShuffleFXProcessor::setMode (Mode mode)
{
    const auto next = seed::withMode (seedValue, mode);

    if (next == seedValue)
        return;

    seedValue = next;
    chainState.seed = seed::toString (seedValue, seedVersion);

    refreshRecipe();
    recordUndoStep();

    // A new seed string, so it belongs in the list like any other (DESIGN.md 4.1: "Ergebnis ist ein neuer
    // Seed-String mit History-Eintrag, undo-fähig").
    seedHistory.add (chainState.seed);
}

void ShuffleFXProcessor::removeModule (ModuleId module)
{
    overrides::remove (chainState.overrides, module);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::addModule (ModuleId module)
{
    overrides::add (chainState.overrides, module);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::toggleLock (ModuleId module)
{
    // Locking writes the module's current values into the override, so that the padlock holds the sound
    // and not just the name (DESIGN.md 10.2). The *effective* recipe is the one that has them.
    overrides::toggleLock (chainState.overrides, effective, module);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::toggleBypass (ModuleId module)
{
    overrides::toggleBypass (chainState.overrides, module);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::rerollModule (ModuleId module)
{
    overrides::reroll (chainState.overrides, module);
    refreshRecipe();

    // A re-roll clears the stored values and draws new ones. On a locked module the padlock would then be
    // holding a set of values that is no longer what plays, so the new ones are written back.
    if (overrides::isLocked (chainState.overrides, module))
    {
        overrides::captureValues (chainState.overrides, effective, module);
        refreshRecipe();
    }

    recordUndoStep();
}

void ShuffleFXProcessor::resetModule (ModuleId module)
{
    overrides::reset (chainState.overrides, module);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::setParam (ModuleId module, const juce::String& name, double value)
{
    overrides::setParam (chainState.overrides, module, name, value);
    refreshRecipe();

    // A drag is many calls and one action. `record` drops a state that equals the one on top, but a drag
    // does change the value each time, so this would be a step per pixel - which is why the editor calls
    // `recordUndoStep` when the mouse comes up and not here.
}

void ShuffleFXProcessor::clearParam (ModuleId module, const juce::String& name)
{
    overrides::clearParam (chainState.overrides, module, name);
    refreshRecipe();
    recordUndoStep();
}

void ShuffleFXProcessor::refreshRecipe()
{
    // The locks ask for the positions the modules have now, which is the only position the user can have
    // meant (DESIGN.md 10.2); so they are read from the recipe that is still standing.
    const auto locks = overrides::locksFor (chainState.overrides, recipe);

    recipe = RecipeGenerator::generate (seedValue, locks);

    recipe.generatorVersion = seedVersion;

    // A hand-dragged order goes on after the generator's own rules, and beats them (DESIGN.md 8, D-113).
    overrides::applyOrder (recipe, chainState.overrides);

    effective = overrides::applyTo (recipe, chainState.overrides);

    // Every lock carries the whole module from here on, so nothing that moves the seed later - a shuffle,
    // a mode change - can roll part of it again (D-135).
    if (overrides::holdLocks (chainState.overrides, recipe, effective))
        effective = overrides::applyTo (recipe, chainState.overrides);

    engine.setRecipe (effective);
}

bool ShuffleFXProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // Stereo in/out is the target (DESIGN.md 11.7). Mono input is duplicated onto both output channels.
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void ShuffleFXProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midi*/)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numInputs  = getTotalNumInputChannels();
    const auto numOutputs = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    // Duplicate the mono input onto extra output channels, clear anything beyond that. This happens before
    // the chain so that every module sees the same two channels the width and ping-pong stages expect.
    for (int ch = numInputs; ch < numOutputs; ++ch)
    {
        if (numInputs > 0)
            buffer.copyFrom (ch, 0, buffer, 0, 0, numSamples);
        else
            buffer.clear (ch, 0, numSamples);
    }

    // The tap only reads; the chain never sees it (D-133).
    scopeTap.readInput (buffer, numSamples);
    engine.process (buffer, getPlayHead(), readControls());
    scopeTap.readOutput (buffer, numSamples);
}

juce::AudioProcessorEditor* ShuffleFXProcessor::createEditor()
{
    return new ShuffleFXEditor (*this);
}

void ShuffleFXProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    persist::toMemoryBlock (chainState, destData);
}

void ShuffleFXProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // fromMemoryBlock resets to defaults on failure, so the state is always complete afterwards.
    persist::fromMemoryBlock (data, sizeInBytes, chainState);

    // A restored state carries a seed string; an empty or unreadable one falls back to the initial seed
    // rather than to silence.
    seed::Parsed parsed;

    if (seed::parse (chainState.seed, parsed) == seed::ParseResult::ok)
    {
        seedValue = parsed.value;
        seedVersion = parsed.generatorVersion;
    }
    else
    {
        seedValue = initialSeedValue;
        seedVersion = currentGeneratorVersion;
    }

    chainState.seed = seed::toString (seedValue, seedVersion);
    varietyHistory.clear();
    refreshRecipe();

    // A restored project is a fresh start: the host has its own undo and a stack carried over from the
    // previous state would undo into a project that is no longer open (D-25).
    undoHistory.reset (chainState);
}

} // namespace shufflefx

// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new shufflefx::ShuffleFXProcessor();
}
