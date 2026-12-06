#include "dsp/noise/NoiseModule.h"

#include "core/Hash.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** Envelope follower: fast up, slow down, so the noise appears with the signal and leaves after it. */
constexpr double envelopeAttackSeconds = 0.005;
constexpr double envelopeReleaseSeconds = 0.150;

namespace purpose
{
    constexpr std::uint32_t sample     = 0x1000;
    constexpr std::uint32_t eventStart = 0x2000;
    constexpr std::uint32_t eventShape = 0x3000;
}

/** A value in [-1, 1) from the runtime hash. Integer in, integer out, then one division. */
double bipolar (std::uint64_t h) noexcept
{
    return static_cast<double> (static_cast<std::int64_t> (h >> 11)) / 4503599627370496.0 - 1.0;
}

double unipolar (std::uint64_t h) noexcept
{
    return static_cast<double> (h >> 11) / 9007199254740992.0;
}
}

void NoiseModule::prepare (double newSampleRate, int, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

    levelDb.reset (sampleRate, smoothingSeconds);
    follow.reset (sampleRate, smoothingSeconds);
    toneDb.reset (sampleRate, smoothingSeconds);

    levelDb.setCurrentAndTargetValue (levelDb.getTargetValue());
    follow.setCurrentAndTargetValue (follow.getTargetValue());
    toneDb.setCurrentAndTargetValue (toneDb.getTargetValue());

    reset();
}

void NoiseModule::reset()
{
    for (auto& channel : state)
        channel = {};

    for (auto& list : events)
        list.count = 0;

    previousSource.fill (0.0);
    eventsValid = false;
    nextEventIndex = 0;
    counter = 0;
}

void NoiseModule::setParams (const ModuleParams& params)
{
    // Indices follow the noise table in Recipe.h: 0 Type, 1 Level, 2 Follow, 3 Tone, 4 Density,
    // then the shaper block at 5 (D-127).
    type = static_cast<Type> (juce::jlimit (0, 4, static_cast<int> (params.value (0))));
    levelDb.setTargetValue (juce::jlimit (-120.0, 0.0, params.value (1)));
    follow.setTargetValue (juce::jlimit (0.0, 1.0, params.value (2)));
    toneDb.setTargetValue (juce::jlimit (-12.0, 12.0, params.value (3)));
    density = juce::jlimit (0.0, 20.0, params.value (4));

    shaper.depth = juce::jlimit (0.0, 1.0,
                                 params.value (shaperParamIndex (ModuleId::noise, ShaperParam::depth)));
}

int NoiseModule::maxEventLengthSamples() const noexcept
{
    // A vinyl tick is a click; a static burst is long enough to hear as a burst.
    const auto seconds = type == Type::vinyl ? 0.003 : 0.060;
    return static_cast<int> (seconds * sampleRate) + 1;
}

bool NoiseModule::eventAt (std::int64_t start, int channel, Event& out) const noexcept
{
    // Poisson: at every sample an event may begin with probability density/fs. Both the rebuild and the
    // per-sample step ask this one function, so the list can never disagree with what a lookback would find.
    const auto startHash = hash (seed, "noise", static_cast<std::uint64_t> (start) ^ purpose::eventStart,
                                 static_cast<std::uint32_t> (channel));

    if (unipolar (startHash) >= eventProbability)
        return false;

    // Length, amplitude and sign all come from one more hash, so the whole event is decided by where it
    // started - which is what lets the list be thrown away and derived again from the position.
    const auto shapeHash = hash (seed, "noise", static_cast<std::uint64_t> (start) ^ purpose::eventShape,
                                 static_cast<std::uint32_t> (channel));

    const auto lengthFraction = 0.2 + 0.8 * unipolar (shapeHash);
    const auto amplitude = 0.3 + 0.7 * unipolar (shapeHash >> 20);
    const auto sign = (shapeHash & 0x40000) != 0 ? 1.0 : -1.0;

    out.start = start;
    out.length = juce::jmax (2, static_cast<int> (lengthFraction * maxEventLengthSamples()));
    out.amplitude = sign * amplitude;
    return true;
}

void NoiseModule::rebuildEvents (std::int64_t index) noexcept
{
    for (auto& list : events)
        list.count = 0;

    if (! usesEvents())
        return;

    const auto maxLength = maxEventLengthSamples();

    for (int channel = 0; channel < static_cast<int> (events.size()); ++channel)
    {
        auto& list = events[static_cast<size_t> (channel)];

        // Oldest first, so the list ends up in start order and reading it backwards gives the order the
        // lookback summed in. The sample at `index` itself is left out; advanceEvents adds it.
        for (int back = maxLength - 1; back >= 1; --back)
        {
            Event event;

            if (! eventAt (index - back, channel, event) || back >= event.length)
                continue;

            if (list.count < maxConcurrentEvents)
                list.items[list.count++] = event;
        }
    }
}

double NoiseModule::advanceEvents (std::int64_t index, int channel) noexcept
{
    auto& list = events[static_cast<size_t> (channel)];

    Event starting;

    if (eventAt (index, channel, starting) && list.count < maxConcurrentEvents)
        list.items[list.count++] = starting;

    double sum = 0.0;
    bool anyExpired = false;

    // Newest first, which is the order the lookback summed in. Probed and found not to be observable: the
    // output is float, and the last-bit differences a reordered double sum can produce do not survive the
    // narrowing. It stands anyway, because matching the reference exactly costs nothing and a difference
    // that is invisible here is the kind that surfaces later at a sample rate nobody tested.
    for (int i = list.count - 1; i >= 0; --i)
    {
        const auto& event = list.items[i];
        const auto back = static_cast<int> (index - event.start);

        if (back >= event.length)
        {
            anyExpired = true;
            continue;
        }

        sum += event.amplitude * std::exp (-5.0 * static_cast<double> (back) / event.length);
    }

    if (anyExpired)
    {
        int write = 0;

        for (int i = 0; i < list.count; ++i)
            if (index - list.items[i].start < list.items[i].length)
                list.items[write++] = list.items[i];

        list.count = write;
    }

    return sum;
}

double NoiseModule::lookBackAt (std::int64_t index, int channel) const noexcept
{
    // The formulation from D-93: no list, no carried state, one pass over the longest possible event at
    // every sample. Correct, six times the cost of the rest of the plugin, and kept as the reference.
    const auto maxLength = maxEventLengthSamples();

    double sum = 0.0;

    for (int back = 0; back < maxLength; ++back)
    {
        Event event;

        if (! eventAt (index - back, channel, event) || back >= event.length)
            continue;

        sum += event.amplitude * std::exp (-5.0 * static_cast<double> (back) / event.length);
    }

    return sum;
}

double NoiseModule::tiltCoefficient() const noexcept
{
    // a = -(g - 1)/(g + 1) with g the tilt as a ratio: at t = 0 this is exactly zero and the filter is the
    // identity, which is what keeps the middle of the range - the most common value - neutral to the bit.
    const auto g = juce::Decibels::decibelsToGain (toneDb.getCurrentValue());
    return -(g - 1.0) / (g + 1.0);
}

double NoiseModule::eventSignal (std::int64_t index, int channel) noexcept
{
    return mode == EventMode::eventList ? advanceEvents (index, channel) : lookBackAt (index, channel);
}

double NoiseModule::sampleAt (std::int64_t index, int channel) noexcept
{
    auto& s = state[static_cast<size_t> (channel)];

    const auto white = bipolar (hash (seed, "noise", static_cast<std::uint64_t> (index) ^ purpose::sample,
                                      static_cast<std::uint32_t> (channel)));

    switch (type)
    {
        case Type::pink:
        {
            // Three one poles in parallel: -3 dB per octave across the band, and cheap. A Voss register
            // would be state that the sample position no longer determines on its own.
            s.pink0 = 0.99765 * s.pink0 + white * 0.0990460;
            s.pink1 = 0.96300 * s.pink1 + white * 0.2965164;
            s.pink2 = 0.57000 * s.pink2 + white * 1.0526913;
            return (s.pink0 + s.pink1 + s.pink2 + white * 0.1848) * 0.2;
        }

        case Type::radio:
        {
            // A narrow band around 1.6 kHz: the sound of a receiver between two stations.
            const auto f = 2.0 * std::sin (juce::MathConstants<double>::pi * 1600.0 / sampleRate);
            constexpr double q = 0.5;

            s.bandState1 += f * s.bandState2;
            const auto high = white - s.bandState1 - q * s.bandState2;
            s.bandState2 += f * high;

            return s.bandState2 * 2.0;
        }

        case Type::vinyl:
            // A quiet bed plus the crackles.
            return white * 0.15 + eventSignal (index, channel);

        case Type::staticBurst:
            return eventSignal (index, channel);

        case Type::tapeHiss:
        default:
            return white;
    }
}

void NoiseModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), static_cast<int> (state.size()));

    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto attack = std::exp (-1.0 / (envelopeAttackSeconds * sampleRate));
    const auto release = std::exp (-1.0 / (envelopeReleaseSeconds * sampleRate));

    // The event list is derived once per block rather than once per sample (D-93). It can be carried on
    // only when this block continues where the last one stopped and nothing about the events has moved;
    // otherwise it is derived again from the absolute position, which is the same thing the per-sample
    // lookback did and gives the same contents.
    const auto blockStart = source == Source::songPosition ? clock.sampleIndexAt (0) : counter;
    const auto probability = juce::jlimit (0.0, 1.0, density / sampleRate);

    if (! eventsValid || blockStart != nextEventIndex || type != eventType
        || ! juce::exactlyEqual (probability, eventProbability))
    {
        eventProbability = probability;
        eventType = type;

        // One sample earlier than the block, then advanced by one: that fills `previousSource` for the
        // tilt from the position rather than from whatever was left over, and leaves the event list
        // standing exactly where this block needs it (docs/DSP_NOTES.md 11.7).
        rebuildEvents (blockStart - 1);
        eventsValid = true;

        for (int channel = 0; channel < numChannels; ++channel)
            previousSource[static_cast<size_t> (channel)] = sampleAt (blockStart - 1, channel);
    }

    nextEventIndex = blockStart + numSamples;

    for (int i = 0; i < numSamples; ++i)
    {
        // **The curve scales the linear gain, not the dBFS number.** Level is negative here - -40 to -24 -
        // and scaling a negative decibel value by less than one moves it *towards* zero, which is louder.
        // The one place in the seven where the obvious multiplication is the wrong way round; Drive is
        // positive decibels and does not have the problem (DSP_NOTES 17.3).
        const auto level = juce::Decibels::decibelsToGain (levelDb.getNextValue(), -120.0)
                         * shaper.multiplierAt (clock, i);
        const auto followAmount = follow.getNextValue();
        toneDb.getNextValue();

        // The song position, not a counter. The counter path exists only for the mutation probe, and it is
        // exactly the shortcut that survives every test that neither changes the block size nor loops.
        const auto index = source == Source::songPosition ? clock.sampleIndexAt (i) : counter;
        ++counter;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& s = state[static_cast<size_t> (channel)];
            auto* data = wet.getWritePointer (channel);
            const auto input = static_cast<double> (data[i]);

            const auto rectified = std::abs (input);
            const auto coefficient = rectified > s.envelope ? attack : release;
            s.envelope = rectified + coefficient * (s.envelope - rectified);

            // level * envelope^follow. At silence this is exactly zero for any follow above zero, which is
            // the whole point of the coupling; the other reading leaves a residue in the pauses (D-92).
            const auto coupled = level * std::pow (juce::jlimit (0.0, 1.0, s.envelope * 4.0), followAmount);

            // The tilt sits before the coupling: after it, it would colour the envelope that steers the
            // noise rather than the noise itself (docs/DSP_NOTES.md 11.7).
            const auto raw = sampleAt (index, channel);
            const auto a = tiltCoefficient();
            const auto tilted = (raw + a * previousSource[static_cast<size_t> (channel)]) / (1.0 + std::abs (a));

            previousSource[static_cast<size_t> (channel)] = raw;

            data[i] = static_cast<float> (input + tilted * coupled);
        }
    }
}

} // namespace shufflefx
