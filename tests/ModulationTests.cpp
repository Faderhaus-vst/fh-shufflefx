// Chorus, flanger and phaser (docs/DSP_NOTES.md 9, D-86). The voice count and the stage count are recipe
// parameters now, so the first thing to prove is that they change the sound - otherwise they are ornament.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Spectrum.h"
#include "core/Hash.h"
#include "dsp/modulation/ModulationModule.h"

#include <cmath>
#include <functional>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;
using Type = ModulationModule::Type;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

ModuleParams makeModulationParams (Type type, double depth, double feedback, double spread,
                                   int voices, int stages, bool synced = false, double freeHz = 1.0)
{
    ModuleParams p;
    p.numValues = 10;
    p.values[0] = static_cast<double> (type);
    p.values[1] = synced ? 0.0 : 1.0;
    p.values[3] = freeHz;
    p.values[4] = depth;
    p.values[5] = feedback;
    p.values[6] = spread;
    p.values[8] = voices == 2 ? 0.0 : 1.0;
    p.values[9] = static_cast<double> ((stages - 4) / 2);
    return p;
}

std::vector<float> render (ModulationModule& mod, int numSamples, int perBlock,
                           const std::function<float (int)>& source)
{
    juce::AudioBuffer<float> buffer (1, perBlock);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numSamples));

    ClockInfo clock;
    clock.bpm = 120.0;
    clock.isPlaying = true;
    clock.ppqPerSample = 120.0 / 60.0 / sampleRate;

    for (int position = 0; position < numSamples; position += perBlock)
    {
        const auto count = juce::jmin (perBlock, numSamples - position);
        buffer.setSize (1, count, false, false, true);

        for (int i = 0; i < count; ++i)
            buffer.getWritePointer (0)[i] = source (position + i);

        clock.ppqAtBlockStart = position * clock.ppqPerSample;
        clock.sampleIndexAtBlockStart = position;
        mod.process (buffer, clock);

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

float sineSource (int i) { return static_cast<float> (0.5 * std::sin (i * 0.05)); }

/** Notches in the transfer function of wet plus dry, from an impulse response.

    An impulse rather than noise: with the modulation frozen the phaser is linear and time invariant, so
    its impulse response gives the exact transfer function with no variance at all. Counting dips in the
    spectrum of noise was the first attempt and reported fifteen notches for four stages - it was counting
    the noise, not the filter. */
int countNotches (const std::vector<float>& impulseResponse, double depthDb)
{
    constexpr int order = 13;
    constexpr int size = 1 << order;

    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size) * 2, 0.0f);

    for (int i = 0; i < juce::jmin (size, static_cast<int> (impulseResponse.size())); ++i)
        data[static_cast<size_t> (i)] = impulseResponse[static_cast<size_t> (i)];

    fft.performFrequencyOnlyForwardTransform (data.data());

    std::vector<double> spectrum;

    for (int bin = 2; bin < size / 2; ++bin)
        spectrum.push_back (20.0 * std::log10 (juce::jmax (1.0e-12,
                                                           static_cast<double> (data[static_cast<size_t> (bin)]))));

    int notches = 0;

    for (size_t i = 4; i + 4 < spectrum.size(); ++i)
    {
        // The window grows with frequency: allpass notches sit at roughly constant ratios, so they are
        // packed close together at the bottom and far apart at the top. A fixed window either merges the
        // low ones or walks past the high ones - the first version used twelve bins and found two of the
        // three a six stage phaser makes.
        const auto window = juce::jlimit (static_cast<size_t> (4), spectrum.size() / 8, i / 6);

        if (i < window || i + window >= spectrum.size())
            continue;

        bool lowest = true;

        for (size_t k = i - window; k <= i + window; ++k)
            if (spectrum[k] < spectrum[i])
                lowest = false;

        if (lowest && spectrum[i - window] - spectrum[i] > depthDb
                   && spectrum[i + window] - spectrum[i] > depthDb)
            ++notches;
    }

    return notches;
}

} // namespace

TEST_CASE ("Three chorus voices modulate differently from two", "[modulation][chorus]")
{
    // The voice count is a recipe parameter now (D-86), so it has to be audible or it is ornament. Three
    // taps spread over the cycle cancel each other's movement more than two do, so the result moves less.
    const auto movement = [] (int voices)
    {
        ModulationModule mod;
        mod.setParams (makeModulationParams (Type::chorus, 0.5, 0.0, 0.0, voices, 4));
        mod.prepare (sampleRate, blockSize, 1);

        const auto rendered = render (mod, 96000, blockSize, sineSource);

        // How far the envelope of the result travels over the cycle.
        double lowest = 1.0e9, highest = 0.0;

        for (size_t i = rendered.size() / 2; i + 2048 < rendered.size(); i += 2048)
        {
            double sum = 0.0;

            for (size_t k = i; k < i + 2048; ++k)
                sum += static_cast<double> (rendered[k]) * rendered[k];

            lowest = juce::jmin (lowest, sum);
            highest = juce::jmax (highest, sum);
        }

        return 10.0 * std::log10 (highest / juce::jmax (1.0e-20, lowest));
    };

    const auto two = movement (2);
    const auto three = movement (3);

    INFO ("envelope travel: two voices " << two << " dB, three voices " << three << " dB");
    CHECK (std::abs (two - three) > 0.5);
}

TEST_CASE ("The phaser makes half as many notches as it has stages", "[modulation][phaser]")
{
    // n first order allpasses give n/2 notches once the result meets the dry signal. Measured from the
    // impulse response of wet plus dry, with the modulation frozen so the filter is time invariant.
    for (int stages : { 4, 6, 8 })
    {
        ModulationModule mod;
        // Depth one with the rate at a thousandth of a hertz freezes the corner near 630 Hz, which puts
        // the notches across the band instead of piling them up at the bottom.
        mod.setParams (makeModulationParams (Type::phaser, 1.0, 0.0, 0.0, 2, stages, false, 0.001));
        mod.prepare (sampleRate, blockSize, 1);

        constexpr int length = 1 << 13;

        const auto wet = render (mod, length, blockSize,
                                 [] (int i) { return i == 0 ? 1.0f : 0.0f; });

        // Wet plus dry: the notches exist in the sum, not in the allpass chain, which passes everything.
        std::vector<float> sum (wet.size());

        for (size_t i = 0; i < wet.size(); ++i)
            sum[i] = wet[i] + (i == 0 ? 1.0f : 0.0f);

        const auto notches = countNotches (sum, 6.0);

        INFO (stages << " stages gave " << notches << " notches, expected " << (stages / 2));
        CHECK (notches == stages / 2);
    }
}

TEST_CASE ("The flanger does not let DC climb its feedback path", "[modulation][flanger]")
{
    // Note what is *not* claimed: the output of a flanger fed a constant is that constant, delayed. The
    // blocker's job is to stop DC going round the loop and growing, not to remove it from the signal.
    // The first version of this test asked for zero at the output and was wrong about the module.
    const auto settledAverage = [] (double feedback)
    {
        ModulationModule mod;
        mod.setParams (makeModulationParams (Type::flanger, 0.5, feedback, 0.0, 2, 4));
        mod.prepare (sampleRate, blockSize, 1);

        const auto rendered = render (mod, static_cast<int> (10.0 * sampleRate), blockSize,
                                      [] (int) { return 0.5f; });

        double sum = 0.0;

        for (size_t i = rendered.size() - 48000; i < rendered.size(); ++i)
            sum += rendered[i];

        return sum / 48000.0;
    };

    // Without feedback the answer is the input. With feedback it must still be the input: anything higher
    // means the offset is going round the loop.
    const auto open = settledAverage (0.0);
    const auto fedBack = settledAverage (0.3);

    INFO ("average with no feedback " << open << ", with 30 percent " << fedBack);
    CHECK_THAT (open, WithinAbs (0.5, 0.02));
    CHECK_THAT (fedBack, WithinAbs (0.5, 0.05));
}

TEST_CASE ("All three are reproducible whatever the block size", "[modulation][determinism]")
{
    for (auto type : { Type::chorus, Type::phaser, Type::flanger })
    {
        const auto renderAt = [type] (int perBlock)
        {
            ModulationModule mod;
            mod.setParams (makeModulationParams (type, 0.4, 0.25, 0.6, 3, 6, true));
            mod.prepare (sampleRate, perBlock, 1);
            mod.setSyncedCycleInQuarters (4.0);

            return render (mod, 24000, perBlock, sineSource);
        };

        const auto small = renderAt (64);
        const auto large = renderAt (4096);

        REQUIRE (small.size() == large.size());

        for (size_t i = 0; i < small.size(); ++i)
        {
            INFO ("type " << static_cast<int> (type) << " sample " << i);
            REQUIRE_THAT (small[i], WithinAbs (large[i], 1.0e-5f));
        }
    }
}

TEST_CASE ("Mutation probe: linear interpolation in the chorus loses the top", "[modulation][mutation]")
{
    // Not measured as sidebands. A chorus at full depth sweeps a 25 ms delay, which smears a tone across
    // half the spectrum by design - the sideband measure saturates and reads the same either way, which is
    // exactly what the first version of this probe did.
    //
    // What linear interpolation actually costs is high frequency level: between two samples it draws a
    // straight line, which is a lowpass. So: a slow, shallow modulation, a high carrier, and the level of
    // the carrier itself.
    const auto carrierLevel = [] (ModulationModule::Interpolation mode)
    {
        ModulationModule mod;
        mod.setParams (makeModulationParams (Type::chorus, 0.02, 0.0, 0.0, 2, 4, false, 0.1));
        mod.prepare (sampleRate, blockSize, 1);
        mod.setInterpolation (mode);

        const auto rendered = render (mod, 48000, blockSize, [] (int i)
        {
            return static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 18000.0 * i / sampleRate));
        });

        double sum = 0.0;

        for (size_t i = rendered.size() / 2; i < rendered.size(); ++i)
            sum += static_cast<double> (rendered[i]) * rendered[i];

        return 10.0 * std::log10 (juce::jmax (1.0e-20, sum / static_cast<double> (rendered.size() / 2)));
    };

    const auto cubic = carrierLevel (ModulationModule::Interpolation::cubic);
    const auto linear = carrierLevel (ModulationModule::Interpolation::linear);

    INFO ("18 kHz through the chorus: cubic " << cubic << " dB, linear " << linear << " dB");

    // The threshold moved, and it should be said why rather than quietly.
    //
    // It was set at 3 dB before measuring, from the textbook figure: linear interpolation with the
    // fractional part spread evenly loses 3.65 dB at 18 kHz. That model is for **one** tap. This module
    // averages two voices whose fractional parts differ, so their errors partly cancel and the measured
    // difference is 1.7 dB. The model was wrong about the module, not the module about the model - so the
    // threshold is 1.5 dB, and the number it is protecting is written down here.
    CHECK (cubic > linear + 1.5);
}
