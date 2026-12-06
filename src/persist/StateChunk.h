#pragma once

#include "core/ChainState.h"

namespace shufflefx::persist
{

enum class ParseResult
{
    ok,
    malformedJson,        // not parseable or root is not an object
    unsupportedVersion    // "version" is newer than ChainState::schemaVersion
};

/** Serialises a ChainState to the JSON document stored in the host project (DESIGN.md 10.1, 13).
    Output is canonical: fixed key order, doubles rounded to 6 decimals, only non-default overrides written.
    Therefore toJson (fromJson (toJson (s))) == toJson (s). */
juce::String toJson (const ChainState& state);

/** Restores a complete ChainState from JSON alone (CLAUDE.md, Persistenz).
    Unknown fields are ignored, missing fields are filled with defaults, the version field is checked.
    On failure `out` is reset to defaults. */
ParseResult fromJson (const juce::String& json, ChainState& out);

/** Convenience wrappers for AudioProcessor::get/setStateInformation. The block holds the UTF-8 JSON text. */
void toMemoryBlock (const ChainState& state, juce::MemoryBlock& dest);
ParseResult fromMemoryBlock (const void* data, int sizeInBytes, ChainState& out);

} // namespace shufflefx::persist
