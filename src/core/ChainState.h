#pragma once

#include "core/Overrides.h"
#include "core/Seed.h"

#include <juce_core/juce_core.h>

namespace shufflefx
{

/** The complete per-instance state that is stored in the host project (DESIGN.md 3, 10.1).
    Message-thread data; the audio thread never touches this struct directly. */
struct ChainState
{
    /** Schema version of the state chunk. Independent of the generator version in the seed (D-29.5).

        Version 2 dropped the five performance controls. They are host parameters now, and the host saves
        and restores those itself; keeping a second copy here made the result depend on whether a given host
        restores parameters or the chunk first, which differs per host (D-80). A version 1 chunk still
        loads - the fields are simply ignored, like any unknown field. */
    static constexpr int schemaVersion = 2;

    /** Seed string as displayed, e.g. "V2-K7M3-QX9". */
    juce::String seed;

    // No performance controls here. Amount, Global Mix, In Gain, Out Gain and Width are
    // AudioProcessorParameters, owned by the processor, and this struct must not hold a second opinion
    // about them (D-80).

    Overrides overrides;

    /** The style the next shuffle rolls in (D-145). Choosing one changes nothing that plays: the seed names
        the chain that stands, and its own two mode bits stay as they were drawn. */
    Mode nextMode = Mode::subtle;

    /** INSTANT on the machine (D-145): the lever spins short. A switch of the machine, not a step in the
        sound: it is saved with the project, but the comparison below leaves it out, so undo neither records
        nor moves it. */
    bool instantSpin = false;

    /** Exact comparison of everything that makes the sound, and the style. */
    bool operator== (const ChainState& o) const
    {
        return seed == o.seed && overrides == o.overrides && nextMode == o.nextMode;
    }

    bool operator!= (const ChainState& o) const { return ! (*this == o); }
};

} // namespace shufflefx
