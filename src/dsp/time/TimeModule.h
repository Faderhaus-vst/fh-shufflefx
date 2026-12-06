#pragma once

#include "core/Recipe.h"
#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Gross-Beat-style slot effects on a two bar ring buffer (docs/DSP_NOTES.md 15, DESIGN.md 5.2 Time,
    D-15, D-105).

    **Everything is derived from the song position, nothing is carried.** The write index is
    `position mod ringLength`, so the same musical position always lands in the same place and a loop jump
    needs no clearing (DESIGN.md 11.3). The read pointer is computed from the slot and the position in
    every block; it is never accumulated, which is the same rule D-93 applied to the noise event list.

    **What the ring cannot give, it says so.** After a jump to a position that was never played, the memory
    at that index holds whatever was there before. A timestamp per 64-sample granule records which absolute
    position each granule was written at, and a read is only used when the stamp matches. When it does not,
    the slot does not engage and the input passes through - the first pass through a loop may be missing
    its repeat, and from the second it is there. */
class TimeModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::time; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override {}
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    /** It reads only the past, so it needs no lookahead. */
    int getLatencySamples() const override { return 0; }

    /** One slot with everything resolved out of the recipe: positions in quarter notes from the bar start,
        times in seconds. The module never sees a quantised index. */
    struct Slot
    {
        TimeMode mode = TimeMode::repeat;
        double startInQuarters = 0.0;
        double endInQuarters = 0.0;     ///< bar end, or the next slot's start
        double grainInQuarters = 0.5;
        int every = 1;                  ///< plays when barIndex % every == 0
        double speed = 1.0;             ///< stutter shortening, or the tape stop brake as a fraction
        double smoothSeconds = 0.005;
        bool active = false;
    };

    /** Message-thread values applied on the audio thread. Arithmetic into a fixed array, no allocation. */
    void setSlots (const Slot* newSlots, int count) noexcept;

    /** The two probes the build was asked to carry (docs/DSP_NOTES.md 15.7).

        `atSlotPosition` puts the read pointer at the slot position instead of one grain before it, which
        asks for material that has not been played yet. `stampsAlwaysValid` reports every granule as
        written, which is how a jump into never-played memory sounds. Both must break tests. */
    enum class Probe { none, atSlotPosition, stampsAlwaysValid };

    void setProbe (Probe newProbe) noexcept { probe = newProbe; }

    /** Granule size for the timestamps. 64 samples is 1.3 ms; the shortest grain is a 1/16, which is 86 ms
        even at 174 bpm. */
    static constexpr int granuleSamples = 64;

    /** The ring holds eight seconds, which is two bars at 60 bpm. Slower than that it holds less than two
        bars, and nothing breaks: the furthest any mode reaches back is under one bar - a tape stop lags by
        at most two thirds of its brake time - and beyond that the stamps report the material as missing. */
    static constexpr double ringSeconds = 8.0;

private:
    /** Whether position `p` holds audio that was actually played. */
    bool isValid (std::int64_t p) const noexcept;

    /** Catmull-Rom over four samples, or false when any of the four is not available. */
    bool readAt (double position, int channel, float& out) const noexcept;

    /** Read position for `mode` at `samplesIntoSlot`, in absolute samples. Returns false when the mode has
        run out - a tape stop past its brake, which is silence rather than a sample. */
    bool readPositionFor (const Slot& slot, std::int64_t slotStartSample, double samplesIntoSlot,
                          double grainSamples, double slotSamples, double& out) const noexcept;

    double sampleRate = 44100.0;
    int preparedChannels = 0;
    int ringLength = 1;

    std::array<std::vector<float>, 2> ring {};
    std::vector<std::int64_t> stamps;

    /** The highest position written so far, so a read cannot take a sample the write has not reached. */
    std::int64_t writePosition = 0;
    bool everWritten = false;

    std::array<Slot, 2> slots {};
    int slotCount = 0;

    Probe probe = Probe::none;
};

} // namespace shufflefx
