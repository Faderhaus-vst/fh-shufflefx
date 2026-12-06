// Width, autogain and limiter (docs/DSP_NOTES.md 4, D-18, D-69).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/glue/GlueModule.h"

#include <cmath>
#include <numeric>
#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

ClockInfo stoppedClock()
{
    ClockInfo info;
    info.bpm = 120.0;
    info.ppqPerSample = 120.0 / 60.0 / sampleRate;
    return info;
}

/** The frozen measurement signal, so two runs months apart stay comparable (tests/TestSignal.h). */
float drumLoopSample (int index, double rate = sampleRate)
{
    return testsignal::drumLoop (index, rate);
}

double gateEnvelope (int index, double rate = sampleRate)
{
    return testsignal::quarterGate (index, rate);
}

double rmsOf (const std::vector<float>& signal, size_t from = 0)
{
    double sum = 0.0;

    for (size_t i = from; i < signal.size(); ++i)
        sum += static_cast<double> (signal[i]) * signal[i];

    return std::sqrt (sum / static_cast<double> (juce::jmax (size_t (1), signal.size() - from)));
}

/** Runs Glue with a dry reference and returns one channel. */
std::vector<float> runGlue (GlueModule& glue, int numBlocks,
                            const std::function<float (int)>& wetInput,
                            const std::function<float (int)>& dryInput,
                            int channels = 2)
{
    juce::AudioBuffer<float> wet (channels, blockSize);
    juce::AudioBuffer<float> dry (channels, blockSize);
    std::vector<float> out;
    int index = 0;

    for (int block = 0; block < numBlocks; ++block)
    {
        for (int channel = 0; channel < channels; ++channel)
            for (int i = 0; i < blockSize; ++i)
            {
                wet.getWritePointer (channel)[i] = wetInput (index + i);
                dry.getWritePointer (channel)[i] = dryInput (index + i);
            }

        glue.setDryReference (dry, blockSize);
        glue.process (wet, stoppedClock());

        for (int i = 0; i < blockSize; ++i)
            out.push_back (wet.getReadPointer (0)[i]);

        index += blockSize;
    }

    return out;
}

} // namespace

TEST_CASE ("Width leaves a signal alone at one hundred percent", "[glue][width]")
{
    GlueModule glue;
    glue.setWidthPercent (100.0);
    glue.prepare (sampleRate, blockSize, 2);

    juce::AudioBuffer<float> buffer (2, blockSize);

    for (int i = 0; i < blockSize; ++i)
    {
        buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (0.01 * i) * 0.3);
        buffer.getWritePointer (1)[i] = static_cast<float> (std::cos (0.013 * i) * 0.3);
    }

    const auto input = buffer;
    glue.process (buffer, stoppedClock());

    // The limiter delays by the lookahead, so compare against the input shifted by it.
    const auto latency = glue.getLatencySamples();

    for (int i = latency; i < blockSize; ++i)
    {
        INFO ("sample " << i);
        REQUIRE_THAT (buffer.getReadPointer (0)[i], WithinAbs (input.getReadPointer (0)[i - latency], 1.0e-4f));
        REQUIRE_THAT (buffer.getReadPointer (1)[i], WithinAbs (input.getReadPointer (1)[i - latency], 1.0e-4f));
    }
}

TEST_CASE ("Width at zero is mono and at two hundred doubles the side", "[glue][width]")
{
    const auto run = [] (double percent)
    {
        GlueModule glue;
        glue.setWidthPercent (percent);
        glue.prepare (sampleRate, blockSize, 2);

        juce::AudioBuffer<float> buffer (2, blockSize);

        for (int i = 0; i < blockSize; ++i)
        {
            buffer.getWritePointer (0)[i] = 0.3f;      // mid 0.15, side 0.15
            buffer.getWritePointer (1)[i] = 0.0f;
        }

        glue.process (buffer, stoppedClock());
        return buffer;
    };

    const auto mono = run (0.0);
    const auto wide = run (200.0);
    const auto latency = 48;

    // Mono: both channels equal, at the mid value.
    CHECK_THAT (mono.getReadPointer (0)[latency + 100], WithinAbs (0.15f, 1.0e-3f));
    CHECK_THAT (mono.getReadPointer (1)[latency + 100], WithinAbs (0.15f, 1.0e-3f));

    // Double width: side doubled, so left is mid plus twice the side and right is mid minus it.
    CHECK_THAT (wide.getReadPointer (0)[latency + 100], WithinAbs (0.45f, 1.0e-3f));
    CHECK_THAT (wide.getReadPointer (1)[latency + 100], WithinAbs (-0.15f, 1.0e-3f));
}

TEST_CASE ("The latency is the lookahead and does not move", "[glue]")
{
    GlueModule glue;
    glue.prepare (sampleRate, blockSize, 2);

    const auto expected = static_cast<int> (std::round (GlueModule::lookaheadMs * 0.001 * sampleRate));
    CHECK (glue.getLatencySamples() == expected);

    glue.setWidthPercent (200.0);
    glue.setParams (ModuleParams {});
    CHECK (glue.getLatencySamples() == expected);
}

TEST_CASE ("The limiter holds the ceiling", "[glue][limiter]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        GlueModule glue;
        glue.setWidthPercent (100.0);
        glue.prepare (rate, blockSize, 2);

        juce::AudioBuffer<float> buffer (2, blockSize);
        const auto ceiling = static_cast<float> (juce::Decibels::decibelsToGain (GlueModule::ceilingDb));

        INFO ("sample rate " << rate);

        for (int block = 0; block < 200; ++block)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    // Full scale material with hard edges, which is what a limiter has to survive.
                    const auto index = block * blockSize + i;
                    buffer.getWritePointer (channel)[i] = (index % 97 < 40) ? 1.4f : -1.35f;
                }

            glue.process (buffer, stoppedClock());

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = buffer.getReadPointer (channel)[i];
                    REQUIRE (std::isfinite (value));
                    REQUIRE (std::abs (value) <= ceiling + 1.0e-6f);
                }
        }

        INFO ("safety clamp engaged " << glue.getSafetyClampCount() << " times");
    }
}

TEST_CASE ("The autogain brings a quiet chain back up", "[glue][autogain]")
{
    GlueModule glue;
    glue.setWidthPercent (100.0);
    glue.prepare (sampleRate, blockSize, 2);

    // The wet path is 6 dB quieter than the dry, which is what a mix control does.
    const auto quieter = juce::Decibels::decibelsToGain (-6.0);

    const auto out = runGlue (glue, 500,
                              [quieter] (int i) { return static_cast<float> (drumLoopSample (i) * quieter); },
                              [] (int i) { return drumLoopSample (i); });

    std::vector<float> dry;
    for (size_t i = 0; i < out.size(); ++i)
        dry.push_back (drumLoopSample (static_cast<int> (i)));

    // Compare over the last quarter, once the 400 ms window and the 2 s smoothing have settled.
    const auto from = out.size() * 3 / 4;
    const auto difference = juce::Decibels::gainToDecibels (rmsOf (out, from) / rmsOf (dry, from));

    INFO ("levels differ by " << difference << " dB, autogain at " << glue.getAutogainDb() << " dB");
    CHECK (std::abs (difference) < 1.5);
}

TEST_CASE ("Mutation probe: autogain without smoothing pumps", "[glue][mutation]")
{
    // docs/DSP_NOTES.md 4.5. The first version of this probe measured the spread of the output level
    // across 400 ms windows and found the *opposite* of what it expected: correcting immediately tracks
    // the target exactly and therefore makes the windowed level more uniform, not less.
    //
    // Pumping is not an uneven level. It is the gain itself moving with the beat: after a kick the mean
    // square rises and the gain drops, between kicks it rises again and pulls the tail up. So the thing to
    // measure is how far the applied gain travels, not how far the output level does.
    const auto gainTravel = [] (bool smoothing)
    {
        GlueModule glue;
        glue.setWidthPercent (100.0);
        glue.setAutogainSmoothingEnabled (smoothing);
        glue.prepare (sampleRate, blockSize, 2);

        juce::AudioBuffer<float> wet (2, blockSize);
        juce::AudioBuffer<float> dry (2, blockSize);
        std::vector<double> gains;
        int index = 0;

        for (int block = 0; block < 400; ++block)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    // The wet path is gated, so the ratio between dry and wet moves with the beat. A wet
                    // path that is merely a scaled copy has a constant ratio and nothing to chase, which
                    // is what the first version of this probe measured: an unsmoothed gain that never
                    // moved at all.
                    dry.getWritePointer (channel)[i] = drumLoopSample (index + i);
                    wet.getWritePointer (channel)[i] =
                        static_cast<float> (drumLoopSample (index + i) * gateEnvelope (index + i));
                }

            glue.setDryReference (dry, blockSize);
            glue.process (wet, stoppedClock());

            if (block > 200)                        // once the window and the smoothing have settled
                gains.push_back (glue.getAutogainDb());

            index += blockSize;
        }

        const auto mean = std::accumulate (gains.begin(), gains.end(), 0.0) / static_cast<double> (gains.size());
        double variance = 0.0;

        for (auto gain : gains)
            variance += (gain - mean) * (gain - mean);

        return std::sqrt (variance / static_cast<double> (gains.size()));
    };

    const auto smoothed = gainTravel (true);
    const auto immediate = gainTravel (false);

    INFO ("autogain movement: smoothed " << smoothed << " dB, immediate " << immediate << " dB");
    CHECK (immediate > smoothed * 2.0);
}

TEST_CASE ("Reset clears the autogain and the lookahead", "[glue]")
{
    GlueModule glue;
    glue.setWidthPercent (100.0);
    glue.prepare (sampleRate, blockSize, 2);

    runGlue (glue, 100,
             [] (int i) { return static_cast<float> (drumLoopSample (i) * 0.3); },
             [] (int i) { return drumLoopSample (i); });

    glue.reset();

    const auto afterReset = runGlue (glue, 4, [] (int) { return 0.0f; }, [] (int) { return 0.0f; });

    for (auto value : afterReset)
        REQUIRE (juce::exactlyEqual (value, 0.0f));

    CHECK_THAT (glue.getAutogainDb(), WithinAbs (0.0, 0.01));
}

TEST_CASE ("The measurement signal is frozen", "[glue][statistics]")
{
    // tests/TestSignal.h. The autogain statistics will be measured again once Gate and Time exist, and the
    // two runs are only comparable if the signal is identical. Changing the generator fails here on
    // purpose; if that is intended, put the new value in and say so in the commit.
    CHECK (testsignal::checksum() == 0xAFA91DC5201402A5ull);
}
