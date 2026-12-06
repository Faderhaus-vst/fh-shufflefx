#include "dsp/time/TimeModule.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace shufflefx
{

namespace
{
/** The shortest a stutter grain may shrink to. Below this it is a buzz rather than a stutter, and the
    repetition count would run away. */
constexpr double minimumGrainSamples = 64.0;
}

void TimeModule::prepare (double newSampleRate, int, int numChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    preparedChannels = juce::jlimit (1, 2, numChannels);

    ringLength = juce::jmax (granuleSamples * 2, static_cast<int> (std::lround (ringSeconds * sampleRate)));

    // Rounded up to whole granules, so a granule never straddles the wrap.
    ringLength = (ringLength / granuleSamples) * granuleSamples;

    for (auto& channel : ring)
        channel.assign (static_cast<size_t> (ringLength), 0.0f);

    stamps.assign (static_cast<size_t> (ringLength / granuleSamples), std::numeric_limits<std::int64_t>::min());

    reset();
}

void TimeModule::reset()
{
    for (auto& channel : ring)
        std::fill (channel.begin(), channel.end(), 0.0f);

    // Not a position any granule can have, so nothing reads as valid until it has been written.
    std::fill (stamps.begin(), stamps.end(), std::numeric_limits<std::int64_t>::min());

    writePosition = 0;
    everWritten = false;
}

void TimeModule::setSlots (const Slot* newSlots, int count) noexcept
{
    slotCount = juce::jlimit (0, 2, count);

    for (int i = 0; i < slotCount; ++i)
        slots[static_cast<size_t> (i)] = newSlots[i];
}

bool TimeModule::isValid (std::int64_t p) const noexcept
{
    if (probe == Probe::stampsAlwaysValid)
        return true;

    if (! everWritten || p < 0 || p >= writePosition)
        return false;

    const auto index = static_cast<std::int64_t> (juce::jlimit<std::int64_t> (0, ringLength - 1,
                                                                             p % ringLength));
    const auto granule = index / granuleSamples;
    const auto granuleStart = p - (p % granuleSamples);

    return stamps[static_cast<size_t> (granule)] == granuleStart;
}

bool TimeModule::readAt (double position, int channel, float& out) const noexcept
{
    const auto centre = static_cast<std::int64_t> (std::floor (position));
    const auto fraction = position - static_cast<double> (centre);

    // All four points of the interpolation have to be real audio, not three of them.
    for (std::int64_t offset = -1; offset <= 2; ++offset)
        if (! isValid (centre + offset))
            return false;

    const auto sampleAt = [this, channel] (std::int64_t p)
    {
        auto index = p % ringLength;

        if (index < 0)
            index += ringLength;

        return static_cast<double> (ring[static_cast<size_t> (channel)][static_cast<size_t> (index)]);
    };

    // Catmull-Rom (D-105): four points, no derivatives needed, and it passes through them.
    const auto p0 = sampleAt (centre - 1);
    const auto p1 = sampleAt (centre);
    const auto p2 = sampleAt (centre + 1);
    const auto p3 = sampleAt (centre + 2);

    const auto a = 0.5 * (-p0 + 3.0 * p1 - 3.0 * p2 + p3);
    const auto b = 0.5 * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3);
    const auto c = 0.5 * (-p0 + p2);

    out = static_cast<float> (((a * fraction + b) * fraction + c) * fraction + p1);
    return true;
}

bool TimeModule::readPositionFor (const Slot& slot, std::int64_t slotStartSample, double samplesIntoSlot,
                                  double grainSamples, double slotSamples, double& out) const noexcept
{
    // The grain a slot works on is the one immediately *before* it. Material from the slot position onwards
    // does not exist yet - it is the future (D-105, gap 2). The probe puts it there anyway, which is what
    // makes the timestamps audible when they are wrong.
    const auto grainStart = probe == Probe::atSlotPosition
                              ? static_cast<double> (slotStartSample)
                              : static_cast<double> (slotStartSample) - grainSamples;

    switch (slot.mode)
    {
        case TimeMode::repeat:
        {
            const auto offset = std::fmod (samplesIntoSlot, grainSamples);
            out = grainStart + offset;
            return true;
        }

        case TimeMode::reverse:
        {
            const auto offset = std::fmod (samplesIntoSlot, grainSamples);
            out = grainStart + grainSamples - 1.0 - offset;
            return true;
        }

        case TimeMode::stutter:
        {
            // Each repetition plays the *first* part of the same grain, and that part gets shorter by the
            // speed factor - the shortening is what accelerates, not the pitch (D-105, gap 3).
            auto offset = 0.0;
            auto length = grainSamples;

            for (int guard = 0; guard < 64; ++guard)
            {
                if (samplesIntoSlot < offset + length)
                    break;

                offset += length;
                length = juce::jmax (minimumGrainSamples, length / juce::jmax (1.0, slot.speed));
            }

            out = grainStart + (samplesIntoSlot - offset);
            return true;
        }

        case TimeMode::halfSpeed:
            // Reads forward from the slot position at half speed, so the pointer falls steadily behind.
            out = static_cast<double> (slotStartSample) + 0.5 * samplesIntoSlot;
            return true;

        case TimeMode::tapeStop:
        {
            // speed(t) = (1 - t/T)^2, so the distance covered is T/3 * (1 - (1 - t/T)^3). It reaches zero
            // exactly at T *and* with zero slope, which is why the pitch settles instead of being cut
            // (docs/DSP_NOTES.md 15.4).
            const auto brake = juce::jlimit (0.25, 1.0, slot.speed) * slotSamples;

            if (samplesIntoSlot >= brake)
                return false;                       // past the brake: silence, not a held sample

            const auto remaining = 1.0 - samplesIntoSlot / brake;
            out = static_cast<double> (slotStartSample)
                + brake / 3.0 * (1.0 - remaining * remaining * remaining);
            return true;
        }

        case TimeMode::scratch:
        {
            // Velocity 2*cos(2*pi*u) over the slot: forward, through zero, twice back, through zero,
            // forward again. Its integral stays inside +-1/pi of the centre, so the pointer sweeps the
            // grain without ever reaching the present, and the turning points have zero velocity - which
            // is what D-15 wanted the sine for and why they need no extra crossfade.
            const auto u = juce::jlimit (0.0, 1.0, samplesIntoSlot / juce::jmax (1.0, slotSamples));
            const auto centre = static_cast<double> (slotStartSample) - 0.5 * grainSamples;

            out = centre + grainSamples / juce::MathConstants<double>::pi
                         * std::sin (juce::MathConstants<double>::twoPi * u);
            return true;
        }
    }

    return false;
}

void TimeModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0 || ringLength <= 0)
        return;

    const auto barQuarters = juce::jmax (1.0, clock.barLengthInQuarters());
    const auto quarterSamples = clock.ppqPerSample > 0.0 ? 1.0 / clock.ppqPerSample : sampleRate;
    const auto barSamples = juce::jmax (1.0, barQuarters * quarterSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto position = clock.sampleIndexAt (i);
        const auto index = static_cast<int> (position % ringLength >= 0 ? position % ringLength
                                                                        : position % ringLength + ringLength);

        // Written first, and by position rather than by a counter: the same musical position always lands
        // in the same place, which is what lets a loop jump find the previous pass (DESIGN.md 11.3).
        if (position % granuleSamples == 0)
            stamps[static_cast<size_t> (index / granuleSamples)] = position;

        for (int channel = 0; channel < numChannels; ++channel)
            ring[static_cast<size_t> (channel)][static_cast<size_t> (index)] = wet.getReadPointer (channel)[i];

        if (position >= writePosition || ! everWritten)
        {
            writePosition = position + 1;
            everWritten = true;
        }

        // The module reads only the real song position; with the transport stopped the chain does not call
        // it at all, and a bar that starts part way through simply has no earlier slots to play
        // (DESIGN.md 11.3, docs/DSP_NOTES.md 15.5).
        if (! clock.isPlaying || clock.usingFallback || slotCount == 0)
            continue;

        // Derived from the integer sample position, not from a floating point phase.
        //
        // The first version compared `ppqAt(i)` against the slot's position in quarter notes, and that is
        // block-size dependent for a reason worth writing down: `ppqAtBlockStart + ppqPerSample * i` gives
        // the same musical time to within a last bit whatever the block size, and for a smooth function a
        // last bit is a last bit. A slot boundary is not smooth - it is a hard comparison, and one bit
        // moves it by a whole sample, which is a jump of a whole grain. The render determinism test caught
        // it immediately.
        //
        // `barSamples` is the same double in both runs, `position` is an integer, so everything below is a
        // pure function of the position (CLAUDE.md, Determinismus).
        const auto barIndex = static_cast<std::int64_t> (std::floor (static_cast<double> (position) / barSamples));

        // Two candidate bars, not one: a tape stop may run past the bar end, because the silence after the
        // brake belongs to the effect (D-15). For every other mode the second candidate never matches,
        // since their slots end at the bar line.
        auto engaged = false;

        for (int barOffset = 0; barOffset <= 1 && ! engaged; ++barOffset)
        for (int s = 0; s < slotCount && ! engaged; ++s)
        {
            const auto& slot = slots[static_cast<size_t> (s)];
            const auto candidateBar = barIndex - barOffset;

            if (! slot.active || slot.every <= 0 || candidateBar < 0)
                continue;

            // Counted from the song start, so two instances in one project agree (D-105, gap 11).
            if (candidateBar % slot.every != 0)
                continue;

            const auto candidateStart = static_cast<std::int64_t> (
                std::llround (static_cast<double> (candidateBar) * barSamples));
            const auto slotStartSample = candidateStart
                + static_cast<std::int64_t> (std::llround (slot.startInQuarters * quarterSamples));
            const auto slotEndSample = candidateStart
                + static_cast<std::int64_t> (std::llround (slot.endInQuarters * quarterSamples));

            if (position < slotStartSample || position >= slotEndSample)
                continue;

            engaged = true;

            const auto slotSamples = static_cast<double> (slotEndSample - slotStartSample);
            const auto grainSamples = juce::jmax (minimumGrainSamples, slot.grainInQuarters * quarterSamples);
            const auto intoSlot = static_cast<double> (position - slotStartSample);

            double readPosition = 0.0;
            const auto sounding = readPositionFor (slot, slotStartSample, intoSlot,
                                                   grainSamples, slotSamples, readPosition);

            // The crossfade at slot entry and exit. A grain boundary inside Repeat, Reverse and Stutter is
            // a jump too, and gets the same time (D-105, gap 10).
            const auto fadeSamples = juce::jmax (1.0, slot.smoothSeconds * sampleRate);
            const auto fadeIn = juce::jlimit (0.0, 1.0, intoSlot / fadeSamples);
            const auto fadeOut = juce::jlimit (0.0, 1.0, (slotSamples - intoSlot) / fadeSamples);
            auto weight = juce::jmin (fadeIn, fadeOut);

            if (! sounding)
            {
                // A tape stop past its brake: silence, faded rather than cut, because the pointer has come
                // to rest and the last value is a constant (docs/DSP_NOTES.md 15.4).
                for (int channel = 0; channel < numChannels; ++channel)
                {
                    auto* data = wet.getWritePointer (channel);
                    data[i] = static_cast<float> (data[i] * (1.0 - weight));
                }

                continue;
            }

            for (int channel = 0; channel < numChannels; ++channel)
            {
                float grain = 0.0f;

                // Not available means the slot does not engage: the input passes through, which is the
                // first pass through a loop (docs/DSP_NOTES.md 15.3).
                if (! readAt (readPosition, channel, grain))
                    continue;

                auto* data = wet.getWritePointer (channel);
                const auto dry = static_cast<double> (data[i]);
                data[i] = static_cast<float> (dry + weight * (static_cast<double> (grain) - dry));
            }
        }
    }
}

} // namespace shufflefx
