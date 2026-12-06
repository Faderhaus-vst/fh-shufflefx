#pragma once

#include "dsp/IEffectModule.h"

#include <array>

namespace shufflefx
{

/** Texture, coupled to the input (docs/DSP_NOTES.md 11, D-92).

    The only module with randomness at run time, and therefore the only one where determinism is a
    requirement rather than a consequence. Every sample comes from `hash(seed, "noise", sampleIndex,
    channel)`: at a given song position the value is fixed, whatever the block size and however often it
    has been rendered before (CLAUDE.md, Determinismus).

    It adds rather than replaces, so it has a level and no mix. The level follows the input envelope as
    `level * envelope^follow`, which is zero at silence for any follow above zero - the point of the
    coupling is that the pauses stay quiet.

    **The event model** (Vinyl, StaticBurst) is where that promise costs something. Whether a sample lies
    inside a crackle is decided by the start positions of the crackles around it, and the first formulation
    asked that question from scratch at every sample: look back over the longest possible event, up to 2881
    samples, twice for stereo. It was correct and it cost six times the rest of the plugin (D-93).

    What replaced it holds the events that are currently sounding in a small list and carries it from block
    to block, looking back only when the list cannot be continued - at the first block, at a jump in the
    song position, and when a parameter moves the event rate. The list is still derived from the absolute
    position and never from history, so a loop jump rebuilds it to exactly the same contents the straight
    playthrough carried into that sample. `EventMode::perSampleLookback` keeps the original formulation so
    a test can hold the two against each other, sample for sample (CLAUDE.md 1.3). */
class NoiseModule final : public IEffectModule
{
public:
    enum class Type { vinyl = 0, tapeHiss = 1, pink = 2, staticBurst = 3, radio = 4 };

    ModuleId getModuleId() const override { return ModuleId::noise; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** The seed the runtime hash is drawn from. Set when the recipe changes. */
    void setSeed (std::uint32_t newSeed) noexcept { seed = newSeed; }

    /** Only for the mutation probe: drawing from a running counter instead of the song position is the
        obvious shortcut, and it survives every test that does not change the block size or loop. */
    enum class Source { songPosition, runningCounter };

    void setSource (Source newSource) noexcept { source = newSource; }

    /** How a crackle is found. `eventList` is what ships; `perSampleLookback` is the original formulation
        from D-93, kept as the reference the list is measured against. Both must produce the same samples
        bit for bit - if they ever stop doing so, the list has grown a dependence on history. */
    enum class EventMode { eventList, perSampleLookback };

    void setEventMode (EventMode newMode) noexcept
    {
        mode = newMode;
        eventsValid = false;
    }

private:
    /** One crackle: where it began, how long it lasts, and its peak with the sign folded in. Everything
        about it follows from its start position, which is why the list can be thrown away and rebuilt. */
    struct Event
    {
        std::int64_t start = 0;
        int length = 0;
        double amplitude = 0.0;
    };

    /** Density is capped at 20 events per second and an event lasts at most 60 ms, so a little over one
        event sounds at a time on average. Sixty-four is not a limit that is reached; it is a limit that
        makes the array a fixed size. */
    static constexpr int maxConcurrentEvents = 64;

    struct EventList
    {
        Event items[maxConcurrentEvents] {};
        int count = 0;
    };

    double sampleAt (std::int64_t index, int channel) noexcept;

    int maxEventLengthSamples() const noexcept;
    bool usesEvents() const noexcept { return type == Type::vinyl || type == Type::staticBurst; }

    /** Whether an event begins at `start`, and if so what it looks like. A pure function of the position,
        the seed and the latched probability - both the rebuild and the per-sample step go through it, so
        neither can drift from the other. */
    bool eventAt (std::int64_t start, int channel, Event& out) const noexcept;

    /** Derives the sounding events at `index` from the position alone. Called when the carried list cannot
        be continued, never per sample. */
    void rebuildEvents (std::int64_t index) noexcept;

    /** Adds any event starting at `index`, sums what is sounding, and drops what has run out. Newest
        first, which is the order the per-sample lookback summed in - the same order, the same bits. */
    double advanceEvents (std::int64_t index, int channel) noexcept;

    /** The original formulation: no list, one lookback per sample. Kept for the equivalence test. */
    double lookBackAt (std::int64_t index, int channel) const noexcept;

    /** The crackles at this sample, by whichever of the two routes is selected. */
    double eventSignal (std::int64_t index, int channel) noexcept;

    /** The tilt: one zero, so it has no state a loop jump could destroy (docs/DSP_NOTES.md 11.7). What it
        needs is the previous source sample, and that is re-derived rather than carried. */
    double tiltCoefficient() const noexcept;

    struct ChannelState
    {
        double pink0 = 0.0, pink1 = 0.0, pink2 = 0.0;
        double bandState1 = 0.0, bandState2 = 0.0;
        double envelope = 0.0;
    };

    std::array<ChannelState, 2> state {};
    std::array<EventList, 2> events {};

    /** The source sample before the current one, per channel. Held, but never carried across a jump: it is
        re-derived together with the event list (docs/DSP_NOTES.md 11.7). */
    std::array<double, 2> previousSource {};

    /** What the carried list is good for: the position it expects next, and the settings it was built
        under. Any of the three moving means the list is derived again instead of continued. */
    std::int64_t nextEventIndex = 0;
    bool eventsValid = false;
    double eventProbability = 0.0;
    Type eventType = Type::tapeHiss;

    double sampleRate = 44100.0;
    std::uint32_t seed = 0;
    std::int64_t counter = 0;

    Type type = Type::tapeHiss;
    Source source = Source::songPosition;
    EventMode mode = EventMode::eventList;

    juce::SmoothedValue<double> levelDb { -90.0 };
    juce::SmoothedValue<double> follow { 1.0 };
    juce::SmoothedValue<double> toneDb { 0.0 };

    /** Not smoothed, unlike every other parameter here. Density is a rate, not a gain: stepping it moves
        how often the next crackle begins and leaves the ones already sounding alone, so there is nothing
        to zipper. Smoothing it would mean a probability that differs at every sample of a 20 ms ramp, and
        the event list would have to be derived again at each of them - the cost D-93 exists to remove. */
    double density = 1.0;
public:
    /** The curve on this module's own parameter (D-127, DSP_NOTES 17). Public because the engine
        configures it and a test drives it; the module only reads it. */
    ModuleShaper shaper;
};

} // namespace shufflefx
