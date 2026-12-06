#pragma once

#include "core/ChainState.h"
#include "core/Recipe.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace shufflefx::persist
{

/** A preset file (D-134): everything that decides the sound, so that it plays the same on another machine.

    The chain is the same document the host project stores (`StateChunk`: seed, locks, edits, order). The five
    performance controls are host parameters and therefore *not* in that document (D-80) - a preset carries
    them anyway, because Amount and Width change what is heard and a preset that dropped them would sound
    different elsewhere. File extension `.shufflefx`, UTF-8 JSON. */
struct Preset
{
    juce::String name;
    ChainState state;

    float amount = 1.0f;      ///< 0..1
    float mix = 1.0f;         ///< 0..1
    float inGainDb = 0.0f;
    float outGainDb = 0.0f;
    float widthPercent = 100.0f;

    /** The order the chain played in when it was saved, module ids without Glue. A lock asks for the slot its
        module had in the *previous* recipe, and on another machine there is no previous recipe - so the
        importer holds this order when the regenerated one differs. */
    std::vector<juce::String> chainOrder;

    static constexpr int formatVersion = 1;
    static constexpr const char* fileExtension = ".shufflefx";
};

juce::String toJson (const Preset& preset);

/** False when the text is not a ShuffleFX preset or comes from a newer format. `out` is untouched then. */
bool fromJson (const juce::String& json, Preset& out);

/** The module ids of a recipe in chain order, without Glue: what `Preset::chainOrder` holds. */
std::vector<juce::String> chainOrderOf (const Recipe& recipe);

} // namespace shufflefx::persist
