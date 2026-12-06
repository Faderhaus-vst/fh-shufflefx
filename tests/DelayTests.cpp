// Tempo-synced delay (docs/DSP_NOTES.md 3, D-66, D-67, D-68).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_dsp/juce_dsp.h>

#include "dsp/delay/DelayModule.h"

#include <cmath>
#include <numeric>
#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

ClockInfo clockAt (double bpm)
{
    ClockInfo info;
    info.bpm = bpm;
    info.isPlaying = true;
    info.ppqPerSample = bpm / 60.0 / sampleRate;
    return info;
}

ModuleParams makeDelayParams (double feedback, double loCut = 100.0, double hiCut = 6000.0, bool pingPong = false)
{
    ModuleParams p;
    p.numValues = 6;
    p.values[1] = feedback;
    p.values[2] = loCut;
    p.values[3] = hiCut;
    p.values[4] = pingPong ? 1.0 : 0.0;
    return p;
}

/** Runs the module and returns the output of one channel, concatenated. */
std::vector<float> render (DelayModule& delay, int numBlocks, double bpm,
                           const std::function<float (int)>& input, int channels = 1)
{
    juce::AudioBuffer<float> buffer (channels, blockSize);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numBlocks) * blockSize);
    int index = 0;

    for (int block = 0; block < numBlocks; ++block)
    {
        for (int channel = 0; channel < channels; ++channel)
            for (int i = 0; i < blockSize; ++i)
                buffer.getWritePointer (channel)[i] = input (index + i);

        delay.process (buffer, clockAt (bpm));

        for (int i = 0; i < blockSize; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);

        index += blockSize;
    }

    return out;
}

} // namespace

TEST_CASE ("The first repeat lands on the note value", "[delay]")
{
    for (double bpm : { 90.0, 120.0, 174.0 })
        for (auto [note, name] : { std::pair { 0.5, "1/8" }, std::pair { 1.0, "1/4" }, std::pair { 2.0, "1/2" } })
        {
            DelayModule delay;
            delay.prepare (sampleRate, blockSize, 1);
            delay.setNoteLengthInQuarters (note);
            delay.setParams (makeDelayParams (0.0));

            const auto expected = static_cast<int> (std::round (note * 60.0 / bpm * sampleRate));
            const auto blocks = expected / blockSize + 3;

            const auto rendered = render (delay, blocks, bpm, [] (int i) { return i == 0 ? 1.0f : 0.0f; });

            int found = -1;

            for (size_t i = 1; i < rendered.size(); ++i)
                if (std::abs (rendered[i]) > 0.3f)
                {
                    found = static_cast<int> (i);
                    break;
                }

            INFO (name << " at " << bpm << " BPM: expected " << expected << ", found " << found);
            REQUIRE (found > 0);
            REQUIRE (std::abs (found - expected) <= 2);
        }
}

TEST_CASE ("Repeats decay with the feedback", "[delay]")
{
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 1);
    delay.setNoteLengthInQuarters (0.25);
    delay.setParams (makeDelayParams (0.5, 80.0, 12000.0));

    const auto step = static_cast<size_t> (std::round (0.25 * 60.0 / 120.0 * sampleRate));

    // Four repeats need four times the step, plus room to see the last one.
    const auto blocks = static_cast<int> (step * 5 / blockSize) + 2;
    const auto rendered = render (delay, blocks, 120.0, [] (int i) { return i == 0 ? 1.0f : 0.0f; });

    std::vector<double> peaks;

    for (size_t repeat = 1; repeat <= 4; ++repeat)
    {
        double peak = 0.0;
        const auto centre = repeat * step;

        for (size_t i = centre > 8 ? centre - 8 : 0; i < juce::jmin (rendered.size(), centre + 8); ++i)
            peak = juce::jmax (peak, std::abs (static_cast<double> (rendered[i])));

        peaks.push_back (peak);
    }

    INFO ("peaks " << peaks[0] << " " << peaks[1] << " " << peaks[2] << " " << peaks[3]);

    for (size_t i = 1; i < peaks.size(); ++i)
    {
        REQUIRE (peaks[i] < peaks[i - 1]);                  // always quieter
        REQUIRE (peaks[i] > peaks[i - 1] * 0.2);            // but not collapsing
    }
}

TEST_CASE ("Mutation probe A: linear interpolation loses high frequencies", "[delay][mutation]")
{
    // docs/DSP_NOTES.md 3.5. The first version of this probe swept the tempo and compared off-carrier
    // energy, and found no difference: with feedback the repeats are pitch shifted anyway, and that
    // swamps the interpolator by far. What actually separates the two is the loss at a *fixed* fractional
    // delay. Linear interpolation has magnitude |cos(w/2)| at fraction 0.5, so at a quarter of the sample
    // rate it costs 3 dB; Lagrange is much flatter.
    const auto amplitudeOfFirstRepeat = [] (DelayModule::Interpolation interpolation, double probeHz)
    {
        DelayModule delay;
        delay.prepare (sampleRate, blockSize, 1);
        delay.setInterpolation (interpolation);
        delay.setParams (makeDelayParams (0.0, 20.0, 22000.0));      // no feedback, filters out of the way

        // A tempo chosen so the delay lands on a half sample, where the two interpolators differ most.
        const auto wantedSamples = 1000.5;
        const auto quarters = 0.25;
        const auto bpm = quarters * 60.0 * sampleRate / wantedSamples;
        delay.setNoteLengthInQuarters (quarters);

        juce::AudioBuffer<float> buffer (1, blockSize);
        std::vector<float> out;
        double phase = 0.0;
        const auto increment = juce::MathConstants<double>::twoPi * probeHz / sampleRate;

        for (int block = 0; block < 24; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (phase));
                phase += increment;
            }

            delay.process (buffer, clockAt (bpm));

            for (int i = 0; i < blockSize; ++i)
                out.push_back (buffer.getReadPointer (0)[i]);
        }

        // RMS of the settled tail, so the sample grid does not bias the reading.
        double sumOfSquares = 0.0;
        const auto from = out.size() / 2;

        for (size_t i = from; i < out.size(); ++i)
            sumOfSquares += static_cast<double> (out[i]) * out[i];

        return std::sqrt (sumOfSquares / static_cast<double> (out.size() - from)) * juce::MathConstants<double>::sqrt2;
    };

    const auto probeHz = sampleRate * 0.25;
    const auto lagrange = amplitudeOfFirstRepeat (DelayModule::Interpolation::lagrange3, probeHz);
    const auto linear = amplitudeOfFirstRepeat (DelayModule::Interpolation::linear, probeHz);

    INFO ("at " << probeHz << " Hz: Lagrange " << juce::Decibels::gainToDecibels (lagrange)
          << " dB, linear " << juce::Decibels::gainToDecibels (linear) << " dB");

    // Linear must lose clearly more, and Lagrange must stay close to transparent.
    CHECK (linear < lagrange * 0.85);
    CHECK (lagrange > 0.7);
}

TEST_CASE ("Mutation probe B: the DC blocker works, and the lo cut makes it redundant", "[delay][mutation]")
{
    // D-67. Two things had to be fixed before this probe said anything.
    //
    // It measured the mean of the output, but the output carries the input's own offset through the line
    // once, whether or not anything in the feedback path removes DC. Feeding a short burst and then
    // silence measures the loop instead of the input.
    //
    // And it tried to disable the lo cut by moving it to 1 Hz, which only makes it slower: a one pole
    // high pass has zero gain at DC at any cutoff. The lo cut has to be switched out of the loop.
    const auto tailOffset = [] (bool dcBlocker, bool loCut)
    {
        DelayModule delay;
        delay.prepare (sampleRate, blockSize, 1);
        delay.setDcBlockerEnabled (dcBlocker);
        delay.setLoCutEnabled (loCut);
        delay.setNoteLengthInQuarters (0.25);
        delay.setParams (makeDelayParams (0.9, 80.0, 12000.0));

        // A short burst of pure offset, then nothing. Whatever is left later came round the loop.
        const auto rendered = render (delay, 60, 120.0, [] (int i) { return i < 2000 ? 0.5f : 0.0f; });

        const auto from = rendered.size() / 2;
        const auto sum = std::accumulate (rendered.begin() + static_cast<long> (from), rendered.end(), 0.0);
        return sum / static_cast<double> (rendered.size() - from);
    };

    const auto neither = tailOffset (false, false);
    const auto blockerOnly = tailOffset (true, false);
    const auto loCutOnly = tailOffset (false, true);
    const auto both = tailOffset (true, true);

    INFO ("tail offset: neither " << neither << ", blocker only " << blockerOnly
          << ", lo cut only " << loCutOnly << ", both " << both);

    // With nothing removing DC, the offset survives many trips round the loop.
    CHECK (std::abs (neither) > 0.02);

    // The blocker on its own removes it, which is what the decision asked for.
    CHECK (std::abs (blockerOnly) < std::abs (neither) * 0.2);

    // And so does the lo cut on its own, which is the finding: in the shipping configuration the blocker
    // is insurance rather than necessity (D-67).
    CHECK (std::abs (loCutOnly) < std::abs (neither) * 0.2);
    CHECK (std::abs (both) < std::abs (neither) * 0.2);
}

TEST_CASE ("The delay time is pulled, not switched, on a small tempo change", "[delay][timing]")
{
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 1);
    delay.setNoteLengthInQuarters (1.0);
    delay.setParams (makeDelayParams (0.3));

    juce::AudioBuffer<float> buffer (1, blockSize);
    buffer.clear();

    delay.process (buffer, clockAt (120.0));
    const auto before = delay.getCurrentDelaySeconds();
    CHECK_THAT (before, WithinRel (0.5, 1.0e-6));

    // 120 to 130 BPM is a 7.7 percent change, well inside the ramp limit, so it must move gradually.
    delay.process (buffer, clockAt (130.0));
    const auto afterOneBlock = delay.getCurrentDelaySeconds();

    const auto target = 60.0 / 130.0;
    INFO ("before " << before << ", after one block " << afterOneBlock << ", target " << target);

    CHECK (afterOneBlock < before);                 // moving towards the target
    CHECK (afterOneBlock > target);                 // but not there yet

    // The rate must not exceed 15 percent per second.
    const auto blockSeconds = blockSize / sampleRate;
    const auto relativeChange = std::abs (afterOneBlock - before) / before;
    CHECK (relativeChange <= DelayModule::maximumTimeChangePerSecond * blockSeconds * 1.001);
}

TEST_CASE ("A large tempo jump is switched rather than pulled", "[delay][timing]")
{
    // D-66: 90 to 174 BPM is a 48 percent change. Pulling it at 15 percent per second would take over
    // three seconds, so it is switched instead.
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 1);
    delay.setNoteLengthInQuarters (1.0);
    delay.setParams (makeDelayParams (0.3));

    juce::AudioBuffer<float> buffer (1, blockSize);
    buffer.clear();

    delay.process (buffer, clockAt (90.0));
    CHECK_THAT (delay.getCurrentDelaySeconds(), WithinRel (60.0 / 90.0, 1.0e-6));

    delay.process (buffer, clockAt (174.0));
    CHECK_THAT (delay.getCurrentDelaySeconds(), WithinRel (60.0 / 174.0, 1.0e-6));
}

TEST_CASE ("The delay time is clamped to the buffer", "[delay]")
{
    // D-68: at a very low tempo the longest note value does not fit in four seconds.
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 1);
    delay.setNoteLengthInQuarters (2.0);            // a 1/2 note
    delay.setParams (makeDelayParams (0.2));

    juce::AudioBuffer<float> buffer (1, blockSize);
    buffer.clear();
    delay.process (buffer, clockAt (10.0));         // two quarters at 10 BPM would be 12 seconds

    INFO ("clamped to " << delay.getCurrentDelaySeconds() << " s");
    CHECK (delay.getCurrentDelaySeconds() <= DelayModule::bufferSeconds);
    CHECK (delay.getCurrentDelaySeconds() > DelayModule::bufferSeconds * 0.9);
}

TEST_CASE ("Ping pong sends the repeats to the other side", "[delay]")
{
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 2);
    delay.setNoteLengthInQuarters (0.25);
    delay.setParams (makeDelayParams (0.6, 80.0, 12000.0, true));

    juce::AudioBuffer<float> buffer (2, blockSize);
    const auto step = static_cast<int> (std::round (0.25 * 60.0 / 120.0 * sampleRate));

    std::vector<float> left, right;

    // Two repeats need twice the step; twelve blocks only reached the first.
    const auto blocks = step * 3 / blockSize + 2;

    for (int block = 0; block < blocks; ++block)
    {
        buffer.clear();

        if (block == 0)
            buffer.getWritePointer (0)[0] = 1.0f;   // impulse on the left only

        delay.process (buffer, clockAt (120.0));

        for (int i = 0; i < blockSize; ++i)
        {
            left.push_back (buffer.getReadPointer (0)[i]);
            right.push_back (buffer.getReadPointer (1)[i]);
        }
    }

    const auto peakNear = [] (const std::vector<float>& signal, size_t centre)
    {
        double peak = 0.0;

        for (size_t i = centre > 8 ? centre - 8 : 0; i < juce::jmin (signal.size(), centre + 8); ++i)
            peak = juce::jmax (peak, std::abs (static_cast<double> (signal[i])));

        return peak;
    };

    // First repeat on the left, second on the right: the feedback crossed over.
    CHECK (peakNear (left, static_cast<size_t> (step)) > 0.3);
    CHECK (peakNear (right, static_cast<size_t> (step)) < 0.05);
    CHECK (peakNear (right, static_cast<size_t> (step) * 2) > 0.1);
}

TEST_CASE ("Reset clears the tail", "[delay]")
{
    DelayModule delay;
    delay.prepare (sampleRate, blockSize, 2);
    delay.setNoteLengthInQuarters (0.25);
    delay.setParams (makeDelayParams (0.7));

    render (delay, 6, 120.0, [] (int i) { return i < 64 ? 0.8f : 0.0f; });
    delay.reset();

    const auto afterReset = render (delay, 4, 120.0, [] (int) { return 0.0f; });

    for (auto value : afterReset)
        REQUIRE (juce::exactlyEqual (value, 0.0f));
}

TEST_CASE ("Maximum feedback with ping pong stays finite", "[delay]")
{
    for (double rate : { 44100.0, 96000.0 })
    {
        DelayModule delay;
        delay.prepare (rate, blockSize, 2);
        delay.setNoteLengthInQuarters (0.25);
        delay.setParams (makeDelayParams (0.95, 80.0, 18000.0, true));

        juce::AudioBuffer<float> buffer (2, blockSize);
        auto clock = clockAt (120.0);
        clock.ppqPerSample = 120.0 / 60.0 / rate;

        INFO ("sample rate " << rate);

        // Sixty seconds of full scale material.
        const auto blocks = static_cast<int> (60.0 * rate / blockSize);

        for (int block = 0; block < blocks; ++block)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                    buffer.getWritePointer (channel)[i] = (i % 5 < 2) ? 1.0f : -1.0f;

            delay.process (buffer, clock);

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = buffer.getReadPointer (channel)[i];
                    REQUIRE (std::isfinite (value));
                    REQUIRE (std::abs (value) < 16.0f);
                }
        }
    }
}
