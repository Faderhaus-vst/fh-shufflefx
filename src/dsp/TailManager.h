#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace shufflefx
{

/** The 300 ms equal-power crossfade that carries a reverb tail across a shuffle
    (docs/DSP_NOTES.md 12, DESIGN.md 11.4, D-21, D-97, D-100).

    It owns the fade itself, not the chains: the engine renders the new chain into the host buffer and the
    outgoing one into `getTailBuffer()`, and this class mixes them and counts the fade down. Keeping it
    separate is what makes the gain law testable without building eleven modules first.

    **Equal power, not linear.** The two chains are uncorrelated - different filter states, different
    delay lines - so they add in power rather than in amplitude. Linear ramps would drop the sum to 0.707
    in the middle of every shuffle, which is an audible hole; `sin` and `cos` over a quarter period keep
    `g1^2 + g2^2 = 1`. */
class TailManager
{
public:
    /** DESIGN.md 11.4. Long enough for a reverb tail to become inaudible, short enough that a second
        shuffle does not feel held back (D-100). */
    static constexpr double crossfadeSeconds = 0.300;

    /** Allocates. Message thread only. */
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset() noexcept;

    /** Begins a fade from the outgoing chain to the incoming one. Audio thread; no allocation. */
    void start() noexcept;

    bool isFading() const noexcept { return position < length; }

    /** Where the outgoing chain renders. Sized in prepare, so a block never resizes it. */
    juce::AudioBuffer<float>& getTailBuffer() noexcept { return tail; }

    /** Mixes the tail into `buffer` and advances the fade. Returns true when the fade ended inside this
        block, which is the engine's signal to reset the chain that just went silent. */
    bool mix (juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    /** Only for the mutation probe: linear ramps are the obvious wrong law and the one that leaves a hole
        in the middle of the fade. */
    enum class Law { equalPower, linear };

    void setLaw (Law newLaw) noexcept { law = newLaw; }

    /** Samples of fade still to come. Exposed so a test can check the length rather than infer it. */
    int getRemainingSamples() const noexcept { return juce::jmax (0, length - position); }

private:
    juce::AudioBuffer<float> tail;

    int length = 1;
    int position = 1;        ///< equal to length means "not fading"
    Law law = Law::equalPower;
};

} // namespace shufflefx
