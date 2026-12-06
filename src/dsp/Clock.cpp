#include "dsp/Clock.h"

#include <cmath>

namespace shufflefx
{

namespace
{

/** Positive remainder. std::fmod keeps the sign of the dividend, which would give a negative phase for a
    negative song position - and hosts do report negative ppq during count-in. */
double positiveFmod (double value, double modulus) noexcept
{
    if (! (modulus > 0.0) || ! std::isfinite (value))
        return 0.0;

    auto result = std::fmod (value, modulus);

    if (result < 0.0)
        result += modulus;

    return result;
}

constexpr double minimumBpm = 1.0;
constexpr double maximumBpm = 999.0;

} // namespace

double swungBeatPhase (double phase, double swing) noexcept
{
    const auto clampedSwing = juce::jlimit (0.0, 1.0, swing);

    if (clampedSwing <= 0.0)
        return phase;

    // A third of an eighth note is a sixth of a beat, so swing 1.0 puts the offbeat on the triplet.
    const auto pivot = 0.5 + clampedSwing / 6.0;

    return phase < pivot ? 0.5 * phase / pivot
                         : 0.5 + 0.5 * (phase - pivot) / (1.0 - pivot);
}

double ClockInfo::swungPpqAt (int sample) const noexcept
{
    const auto quarters = ppqAt (sample);

    if (swing <= 0.0)
        return quarters;

    // The warp sits on the beat phase, so the whole-beat part passes through untouched.
    const auto wholeBeats = std::floor (quarters);
    return wholeBeats + swungBeatPhase (quarters - wholeBeats, swing);
}

double ClockInfo::barPhaseAt (int sample) const noexcept
{
    const auto barLength = barLengthInQuarters();
    return positiveFmod (swungPpqAt (sample), barLength) / barLength;
}

double ClockInfo::cyclePhaseAt (int sample, double cycleInQuarters, double phaseOffset) const noexcept
{
    if (! (cycleInQuarters > 0.0))
        return 0.0;

    const auto position = swungPpqAt (sample) + phaseOffset * cycleInQuarters;
    return positiveFmod (position, cycleInQuarters) / cycleInQuarters;
}

void Clock::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    reset();
}

void Clock::reset() noexcept
{
    fallbackPpq = 0.0;
    fallbackSampleIndex = 0;
}

ClockInfo Clock::processBlock (juce::AudioPlayHead* playHead, int numSamples, double swing) noexcept
{
    ClockInfo info;
    info.swing = juce::jlimit (0.0, 1.0, swing);

    juce::Optional<juce::AudioPlayHead::PositionInfo> position;

    if (playHead != nullptr)
        position = playHead->getPosition();

    // Every field a host provides is optional in JUCE 8. Keep the last good value rather than trusting
    // whatever a scanning host happens to leave empty.
    if (position.hasValue())
    {
        if (const auto bpm = position->getBpm())
            if (*bpm > 0.0 && std::isfinite (*bpm))
                lastKnownBpm = juce::jlimit (minimumBpm, maximumBpm, *bpm);

        if (const auto timeSig = position->getTimeSignature())
        {
            if (timeSig->numerator > 0)
                lastNumerator = timeSig->numerator;

            if (timeSig->denominator > 0)
                lastDenominator = timeSig->denominator;
        }

        info.isPlaying = position->getIsPlaying();
    }

    info.bpm = lastKnownBpm;
    info.timeSigNumerator = lastNumerator;
    info.timeSigDenominator = lastDenominator;
    info.ppqPerSample = info.bpm / 60.0 / sampleRate;

    bool havePosition = false;

    if (position.hasValue() && info.isPlaying)
    {
        if (const auto ppq = position->getPpqPosition())
        {
            if (std::isfinite (*ppq))
            {
                info.ppqAtBlockStart = *ppq;
                havePosition = true;
            }
        }
        else if (const auto seconds = position->getTimeInSeconds())
        {
            // Some hosts report time but not ppq. Deriving it is better than falling back entirely.
            if (std::isfinite (*seconds))
            {
                info.ppqAtBlockStart = *seconds * info.bpm / 60.0;
                havePosition = true;
            }
        }

        if (havePosition)
        {
            if (const auto samples = position->getTimeInSamples())
                info.sampleIndexAtBlockStart = *samples;
            else if (const auto seconds = position->getTimeInSeconds())
                info.sampleIndexAtBlockStart = static_cast<std::int64_t> (std::llround (*seconds * sampleRate));
            else
                info.sampleIndexAtBlockStart = static_cast<std::int64_t> (std::llround (info.ppqAtBlockStart * 60.0 / info.bpm * sampleRate));
        }
    }

    if (! havePosition)
    {
        // Transport stopped or no usable position: keep the shapers moving at the last known tempo from
        // phase 0, and let the Time module bypass itself (DESIGN.md 11.3, D-29.2).
        info.usingFallback = true;
        info.ppqAtBlockStart = fallbackPpq;
        info.sampleIndexAtBlockStart = fallbackSampleIndex;

        fallbackPpq += info.ppqPerSample * numSamples;
        fallbackSampleIndex += numSamples;
    }
    else
    {
        // Keep the fallback aligned so that stopping does not jump.
        fallbackPpq = info.ppqAtBlockStart + info.ppqPerSample * numSamples;
        fallbackSampleIndex = info.sampleIndexAtBlockStart + numSamples;
    }

    return info;
}

} // namespace shufflefx
