// State variable filter (docs/DSP_NOTES.md 2, D-62, D-64, D-65).

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_dsp/juce_dsp.h>

#include "Spectrum.h"
#include "dsp/filter/FilterModule.h"

#include <cmath>
#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

/** The probe carrier sits in the middle of the swept range, where the filter's gain changes steeply. A
    carrier below the range barely moves at all, and then the artefact under test is not excited. */
constexpr double sweepCarrierHz = 1200.0;

ClockInfo clockAt (double ppq = 0.0, double swing = 0.0)
{
    ClockInfo info;
    info.bpm = 120.0;
    info.isPlaying = true;
    info.ppqAtBlockStart = ppq;
    info.ppqPerSample = 120.0 / 60.0 / sampleRate;
    info.swing = swing;
    return info;
}

ModuleParams makeFilterParams (double cutoffHz, double q, double sweep, double bandPassBlend = 1.0)
{
    ModuleParams p;
    p.numValues = 10;
    p.values[1] = cutoffHz;
    p.values[2] = q;
    p.values[3] = sweep;
    p.values[filterBlendIndex] = bandPassBlend;    // ignored by the other two types (D-73)
    return p;
}

/** Magnitude at one frequency, measured by feeding a sine and reading the settled amplitude.

    Measured as RMS times sqrt(2), not as the largest sample. The peak of a sine almost never lands on a
    sample: at 8 kHz with a 48 kHz sample rate there are only six samples per cycle, so reading the peak
    under-reports by up to 1.25 dB, and the error grows with frequency. RMS has no such bias. */
double magnitudeAt (FilterModule& filter, double frequency, int type, double cutoffHz, double q,
                   double bandPassBlend = 1.0)
{
    filter.reset();
    filter.setTypeAndAmount (type, 1.0);
    filter.setParams (makeFilterParams (cutoffHz, q, 0.0, bandPassBlend));

    constexpr int settleBlocks = 8;
    constexpr int measureBlocks = 8;

    juce::AudioBuffer<float> buffer (1, blockSize);
    double phase = 0.0;
    const auto increment = juce::MathConstants<double>::twoPi * frequency / sampleRate;
    double sumOfSquares = 0.0;
    int counted = 0;

    for (int block = 0; block < settleBlocks + measureBlocks; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (phase));
            phase += increment;
        }

        filter.process (buffer, clockAt());

        if (block >= settleBlocks)
            for (int i = 0; i < blockSize; ++i)
            {
                const auto value = static_cast<double> (buffer.getReadPointer (0)[i]);
                sumOfSquares += value * value;
                ++counted;
            }
    }

    return std::sqrt (sumOfSquares / juce::jmax (1, counted)) * juce::MathConstants<double>::sqrt2;
}

/** Renders a sweep and returns the samples, so both the time and the frequency domain can be examined. */
std::vector<float> renderSweep (int coefficientInterval, int perBlock = blockSize,
                                FilterModule::CoefficientMode mode = FilterModule::CoefficientMode::interpolate)
{
    FilterModule filter;
    filter.prepare (sampleRate, perBlock, 1);
    filter.setCoefficientInterval (coefficientInterval);
    filter.setCoefficientMode (mode);
    filter.setTypeAndAmount (0, 1.0);                      // low pass
    filter.setShape (shapes::Shape::sine, 1.0, 0.5, 3);
    filter.setSweepTiming (0.25, 0.0);                     // a 1/16 cycle
    filter.setParams (makeFilterParams (1200.0, 2.0, 0.4));

    constexpr int totalSamples = 1 << 15;
    std::vector<float> output;
    output.reserve (totalSamples);

    juce::AudioBuffer<float> buffer (1, perBlock);
    double phase = 0.0;
    const auto increment = juce::MathConstants<double>::twoPi * sweepCarrierHz / sampleRate;
    auto clock = clockAt();

    for (int written = 0; written < totalSamples; written += perBlock)
    {
        for (int i = 0; i < perBlock; ++i)
        {
            buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (phase) * 0.5);
            phase += increment;
        }

        filter.process (buffer, clock);
        clock.ppqAtBlockStart += clock.ppqPerSample * perBlock;
        clock.sampleIndexAtBlockStart += perBlock;

        for (int i = 0; i < perBlock; ++i)
            output.push_back (buffer.getReadPointer (0)[i]);
    }

    return output;
}

/** Sideband energy at this file's sample rate (tests/Spectrum.h). */
double sidebandEnergyDb (const std::vector<float>& signal, double carrierHz)
{
    return spectrum::sidebandEnergyDb (signal, carrierHz, sampleRate);
}


} // namespace

TEST_CASE ("The low pass matches the analogue prototype", "[filter]")
{
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    constexpr double cutoff = 1000.0;
    constexpr double q = 0.7071067811865476;

    for (double frequency : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 })
    {
        const auto measured = magnitudeAt (filter, frequency, 0, cutoff, q);

        // Second order low pass, Q = 1/sqrt(2): |H| = 1 / sqrt(1 + (w/wc)^4). The comparison has to be
        // made against the *prewarped* prototype: the digital filter's response at f is the analogue
        // response at tan(pi*f/fs), and at 4 kHz with a 48 kHz sample rate that is already a 0.4 dB
        // difference. Comparing against the unwarped formula measures the bilinear transform, not the
        // filter.
        const auto warp = [] (double f) { return std::tan (juce::MathConstants<double>::pi * f / sampleRate); };
        const auto ratio = warp (frequency) / warp (cutoff);
        const auto expected = 1.0 / std::sqrt (1.0 + std::pow (ratio, 4.0));

        const auto measuredDb = juce::Decibels::gainToDecibels (measured);
        const auto expectedDb = juce::Decibels::gainToDecibels (expected);

        INFO (frequency << " Hz: measured " << measuredDb << " dB, expected " << expectedDb << " dB");
        REQUIRE_THAT (measuredDb, WithinAbs (expectedDb, 0.5));
    }
}

TEST_CASE ("The cutoff is where it says it is", "[filter]")
{
    // Without the tan prewarp this is several semitones out at a high cutoff, so measure at 8 kHz too.
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    for (double cutoff : { 200.0, 1000.0, 8000.0 })
    {
        const auto measured = magnitudeAt (filter, cutoff, 0, cutoff, 0.7071067811865476);
        INFO ("cutoff " << cutoff << " Hz gives " << juce::Decibels::gainToDecibels (measured) << " dB");
        REQUIRE_THAT (juce::Decibels::gainToDecibels (measured), WithinAbs (-3.0, 0.6));
    }
}

TEST_CASE ("The high pass and band pass behave as their names say", "[filter]")
{
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    constexpr double cutoff = 1000.0;
    constexpr double q = 0.7071067811865476;

    // High pass: passes above, cuts below.
    CHECK (magnitudeAt (filter, 8000.0, 1, cutoff, q) > 0.9);
    CHECK (magnitudeAt (filter, 100.0, 1, cutoff, q) < 0.05);

    // Band pass: peaks at the cutoff, falls away on both sides.
    const auto atCentre = magnitudeAt (filter, cutoff, 2, cutoff, q);
    CHECK (atCentre > 0.6);
    CHECK (magnitudeAt (filter, 100.0, 2, cutoff, q) < atCentre * 0.4);
    CHECK (magnitudeAt (filter, 10000.0, 2, cutoff, q) < atCentre * 0.4);
}

TEST_CASE ("A notch takes the band out and keeps the rest", "[filter][notch]")
{
    // Set by hand only (D-135): low-pass plus high-pass of the same cell, so the band between them is what
    // is missing. With a sweep on it this is the hollow, moving sound a phaser stage makes.
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);
    const auto cutoff = 1000.0, q = 1.4;

    CHECK (magnitudeAt (filter, cutoff, 3, cutoff, q) < 0.15);
    CHECK (magnitudeAt (filter, 100.0, 3, cutoff, q) > 0.85);
    CHECK (magnitudeAt (filter, 10000.0, 3, cutoff, q) > 0.85);
}

TEST_CASE ("Amount zero gives back the input exactly, for every type", "[filter][amount]")
{
    // D-62: the output weights reconstruct the input from the filter's own state, so this is exact and
    // not merely close - including for a band pass, which cannot be neutralised by moving its cutoff.
    for (int type = 0; type < numFilterTypes; ++type)
        for (double q : { 0.7, 1.4, 2.5 })
        {
            FilterModule filter;
            filter.prepare (sampleRate, blockSize, 1);
            filter.setTypeAndAmount (type, 0.0);
            // The blend arrives already resolved by Amount (D-73), so Amount 0 hands over a blend of 0.
            // Passing an unresolved 1.0 here would leave a band-pass at full strength - which is exactly
            // what this test caught when the parameter was added.
            filter.setParams (makeFilterParams (1258.0, q, 0.4, 0.0));
            filter.setShape (shapes::Shape::sine, 1.0, 0.5, 3);
            filter.setSweepTiming (0.25, 0.0);

            juce::AudioBuffer<float> input (1, blockSize);

            for (int i = 0; i < blockSize; ++i)
                input.getWritePointer (0)[i] = static_cast<float> (std::sin (0.01 * i) * 0.7);

            auto buffer = input;
            filter.process (buffer, clockAt());

            INFO ("type " << type << " Q " << q);

            for (int i = 0; i < blockSize; ++i)
            {
                // Double arithmetic inside, float out: the residual is one float rounding step.
                const auto difference = std::abs (buffer.getReadPointer (0)[i] - input.getReadPointer (0)[i]);
                REQUIRE (difference < 1.0e-6f);
            }
        }
}

TEST_CASE ("The sweep is symmetric around the rolled cutoff", "[filter][sweep]")
{
    // D-64. A full sweep at 1258 Hz must reach 548 Hz and 2890 Hz, so the rolled value stays the
    // geometric centre.
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);
    filter.setTypeAndAmount (0, 1.0);
    filter.setShape (shapes::Shape::rampUp, 1.0, 0.5, 3);
    filter.setSweepTiming (4.0, 0.0);
    filter.setParams (makeFilterParams (1258.0, 0.7071067811865476, 0.4));

    // Half the depth on each side: 1.2 octaves of depth means plus and minus 0.6 (D-29.1).
    const auto lowest = 1258.0 * std::pow (2.0, -0.6);
    const auto highest = 1258.0 * std::pow (2.0, 0.6);

    INFO ("expected extremes " << lowest << " and " << highest << " Hz");
    CHECK_THAT (lowest, WithinAbs (831.0, 2.0));
    CHECK_THAT (highest, WithinAbs (1906.0, 3.0));

    // And the filter really moves there: with a frozen phase and a rising ramp, phase 0 sits at the
    // bottom of the sweep and phase just under 1 at the top, so a probe between the extremes has to pass
    // noticeably more at the top.
    const auto gainAtPhase = [] (double phase)
    {
        FilterModule probe;
        probe.prepare (sampleRate, blockSize, 1);
        probe.setTypeAndAmount (0, 1.0);
        probe.setShape (shapes::Shape::rampUp, 1.0, 0.5, 3);
        probe.setSweepTiming (4000.0, 0.0);
        probe.setParams (makeFilterParams (1258.0, 0.7071067811865476, 0.4));

        juce::AudioBuffer<float> buffer (1, blockSize);
        auto clock = clockAt (phase * 4000.0);
        clock.ppqPerSample = 0.0;                  // hold the phase still for the measurement

        double sumOfSquares = 0.0;
        int counted = 0;
        double sinePhase = 0.0;
        const auto increment = juce::MathConstants<double>::twoPi * 1400.0 / sampleRate;

        for (int block = 0; block < 16; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (sinePhase));
                sinePhase += increment;
            }

            probe.process (buffer, clock);

            if (block >= 8)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = static_cast<double> (buffer.getReadPointer (0)[i]);
                    sumOfSquares += value * value;
                    ++counted;
                }
        }

        return std::sqrt (sumOfSquares / counted) * juce::MathConstants<double>::sqrt2;
    };

    // Not 0.999: the last 1/256 of the cycle is the ramp's reset edge, where the table interpolates from
    // its last point back to its first. A rising ramp is already falling again there.
    const auto atBottom = gainAtPhase (0.0);
    const auto atTop = gainAtPhase (0.99);

    INFO ("1400 Hz probe: bottom " << juce::Decibels::gainToDecibels (atBottom)
          << " dB, top " << juce::Decibels::gainToDecibels (atTop) << " dB");
    CHECK (atTop > atBottom * 1.5);

    // And the rolled value is the geometric mean of the two, which is what D-51 relies on.
    CHECK_THAT (std::sqrt (lowest * highest), WithinAbs (1258.0, 0.5));
}

TEST_CASE ("The cutoff clamp never engages with the documented ranges", "[filter][clamp]")
{
    // D-65. At 44.1 kHz the clamp is 20 Hz to 19845 Hz, and the widest modulated range stays inside it,
    // so the same seed sounds the same at 44.1, 48 and 96 kHz.
    struct Range { double lowest, highest; const char* name; };

    const Range ranges[] = { { 800.0, 8000.0, "LP" }, { 60.0, 600.0, "HP" }, { 300.0, 3000.0, "BP" } };
    const auto lowerClamp = FilterModule::minimumCutoffHz;
    const auto upperClamp = FilterModule::maximumCutoffHz (44100.0);

    for (const auto& range : ranges)
    {
        const auto modulatedLow = range.lowest * std::pow (2.0, -1.2);
        const auto modulatedHigh = range.highest * std::pow (2.0, 1.2);

        INFO (range.name << ": " << modulatedLow << " to " << modulatedHigh
                         << " Hz, clamp " << lowerClamp << " to " << upperClamp);
        REQUIRE (modulatedLow >= lowerClamp);
        REQUIRE (modulatedHigh <= upperClamp);
    }
}

TEST_CASE ("An override beyond the clamp is caught rather than producing NaN", "[filter][clamp]")
{
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);
    filter.setTypeAndAmount (0, 1.0);

    // Well above Nyquist, which is where tan runs away.
    filter.setParams (makeFilterParams (200000.0, 2.5, 0.4));
    filter.setShape (shapes::Shape::sine, 1.0, 0.5, 3);
    filter.setSweepTiming (0.25, 0.0);

    juce::AudioBuffer<float> buffer (1, blockSize);

    for (int block = 0; block < 20; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
            buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (0.03 * (block * blockSize + i)));

        filter.process (buffer, clockAt (block * 0.1));

        for (int i = 0; i < blockSize; ++i)
        {
            const auto value = buffer.getReadPointer (0)[i];
            REQUIRE (std::isfinite (value));
            REQUIRE (std::abs (value) < 4.0f);
        }
    }
}

TEST_CASE ("A full sweep at maximum resonance stays finite", "[filter]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        FilterModule filter;
        filter.prepare (rate, blockSize, 2);
        filter.setTypeAndAmount (2, 1.0);                 // band pass, the loudest at resonance
        filter.setShape (shapes::Shape::sine, 1.0, 0.5, 3);
        filter.setSweepTiming (0.25, 0.0);
        filter.setParams (makeFilterParams (1000.0, 2.5, 0.4));

        juce::AudioBuffer<float> buffer (2, blockSize);
        auto clock = clockAt();
        clock.ppqPerSample = 120.0 / 60.0 / rate;

        INFO ("sample rate " << rate);

        for (int block = 0; block < 400; ++block)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                    buffer.getWritePointer (channel)[i] = (i % 7 < 3) ? 1.0f : -1.0f;   // full scale, harsh

            filter.process (buffer, clock);
            clock.ppqAtBlockStart += clock.ppqPerSample * blockSize;

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = buffer.getReadPointer (channel)[i];
                    REQUIRE (std::isfinite (value));
                    REQUIRE (std::abs (value) < 8.0f);
                }
        }
    }
}

TEST_CASE ("Reset clears both integrator states", "[filter]")
{
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);
    filter.setTypeAndAmount (0, 1.0);
    filter.setParams (makeFilterParams (500.0, 2.0, 0.0));

    juce::AudioBuffer<float> buffer (1, blockSize);

    for (int i = 0; i < blockSize; ++i)
        buffer.getWritePointer (0)[i] = (i % 3 == 0) ? 0.9f : -0.9f;

    filter.process (buffer, clockAt());
    filter.reset();

    buffer.clear();
    filter.process (buffer, clockAt());

    for (int i = 0; i < blockSize; ++i)
        REQUIRE (juce::exactlyEqual (buffer.getReadPointer (0)[i], 0.0f));
}

TEST_CASE ("The sweep does not depend on the block size", "[filter][sweep]")
{
    const auto small = renderSweep (FilterModule::defaultCoefficientInterval, 64);
    const auto large = renderSweep (FilterModule::defaultCoefficientInterval, 4096);

    REQUIRE (small.size() == large.size());

    double worst = 0.0;

    for (size_t i = 0; i < small.size(); ++i)
        worst = juce::jmax (worst, std::abs (static_cast<double> (small[i]) - large[i]));

    INFO ("largest difference between block sizes: " << worst);
    CHECK (worst < 1.0e-5);
}

TEST_CASE ("Mutation probe: a held coefficient shows up as sidebands", "[filter][mutation]")
{
    // CLAUDE.md 1.3. The first version of this probe compared a 16 sample update rate against block rate
    // and found almost no difference - because both interpolate, and interpolating over 512 samples is
    // still smooth. What the notes should have claimed is that *holding* the coefficient is what steps.
    // Measuring all four combinations makes it clear which of the two decisions is load bearing.
    using Mode = FilterModule::CoefficientMode;

    const auto largestJump = [] (const std::vector<float>& signal)
    {
        double worst = 0.0;

        for (size_t i = 1; i < signal.size(); ++i)
            worst = juce::jmax (worst, std::abs (static_cast<double> (signal[i]) - signal[i - 1]));

        return worst;
    };

    struct Variant { const char* name; int interval; Mode mode; };

    const Variant variants[] =
    {
        { "16 samples, interpolated", 16,        Mode::interpolate },
        { "block rate, interpolated", blockSize, Mode::interpolate },
        { "16 samples, held",         16,        Mode::hold },
        { "block rate, held",         blockSize, Mode::hold }
    };

    double sidebands[4] = {}, jumps[4] = {};

    for (int i = 0; i < 4; ++i)
    {
        const auto rendered = renderSweep (variants[i].interval, blockSize, variants[i].mode);
        sidebands[i] = sidebandEnergyDb (rendered, sweepCarrierHz);
        jumps[i] = largestJump (rendered);
        UNSCOPED_INFO (variants[i].name << ": sidebands " << sidebands[i] << " dB, largest jump " << jumps[i]);
    }

    // Holding for a whole block is the naive implementation and clearly the worst. The spectrum is the
    // sharper measure by a wide margin: it separates the variants by several dB while the largest sample
    // jump grows by under 20 percent. That is why the probe measures both and leans on the spectrum.
    CHECK (sidebands[3] > sidebands[0] + 3.0);
    CHECK (jumps[3] > jumps[0] * 1.1);

    // What the numbers actually say, and it is not what the notes first claimed: the *interpolation* is
    // the load bearing decision, not the update rate. At 16 samples, held and interpolated are identical
    // to two decimals, and block rate with interpolation costs nothing measurable. The 16 sample grid is
    // kept because it makes that distinction moot and costs one tan call per 16 samples.
    CHECK_THAT (sidebands[2], WithinAbs (sidebands[0], 0.1));
    CHECK_THAT (sidebands[1], WithinAbs (sidebands[0], 1.0));
}

// -------------------------------------------------------------------------------------------------------
// The band-pass blend (D-73)
// -------------------------------------------------------------------------------------------------------

TEST_CASE ("The band-pass blend lets the input back through, it does not just turn the filter down",
           "[filter][blend]")
{
    // The whole point of D-73: a band-pass has no cutoff setting that is mild, so its mildness has to come
    // from the blend. The obvious wrong implementation is a gain on the band-pass output, which makes the
    // filter quieter without making it milder. The two are told apart far below the passband: with a real
    // blend, 100 Hz comes back at the reconstruction weight because the input is rebuilt from the filter's
    // own outputs; with a gain, 100 Hz stays where the band-pass left it, which is nowhere.
    //
    // The crossover is constant power (D-75), so the reconstruction weight is cos(b*pi/2), not (1 - blend).
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    constexpr double cutoff = 1000.0;
    constexpr double q = 1.4;
    constexpr double farBelow = 100.0;

    const auto full = magnitudeAt (filter, farBelow, 2, cutoff, q, 1.0);
    INFO ("100 Hz through a pure band-pass: " << full);
    REQUIRE (full < 0.15);      // one decade below a 2-pole band-pass is -20 dB, not nothing

    for (double blend : { 0.35, 0.5, 0.65, 0.8 })
    {
        const auto measured = magnitudeAt (filter, farBelow, 2, cutoff, q, blend);

        // The output is `cos(b*pi/2) * input + sin(b*pi/2) * bandPass`: the reconstruction term is the
        // input itself, in phase, and the band-pass output leads it by ninety degrees this far below the
        // cutoff, so the two add in quadrature.
        const auto reconstruction = std::cos (blend * juce::MathConstants<double>::halfPi);
        const auto pure = std::sin (blend * juce::MathConstants<double>::halfPi);
        const auto expected = std::sqrt (reconstruction * reconstruction + pure * full * pure * full);

        // A gain on the band-pass output instead of a blend would read `blend * full` here, a tenth of
        // this or less. That is the mutation this test exists for.
        INFO ("blend " << blend << " gives " << measured << ", a blend predicts " << expected
              << ", a gain would predict " << (blend * full));
        CHECK_THAT (measured, WithinAbs (expected, 0.02));
    }
}

TEST_CASE ("The band-pass blend passes the input through untouched at zero", "[filter][blend]")
{
    // Blend 0 is what Amount 0 resolves to for a band-pass, and it has to be exact, not nearly exact: the
    // reconstruction is a recombination of the same state variables, so there is nothing to be lost (D-62).
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);
    filter.setTypeAndAmount (2, 0.0);
    filter.setParams (makeFilterParams (1000.0, 2.5, 0.4, 0.0));

    juce::AudioBuffer<float> buffer (1, blockSize);
    std::vector<float> input (static_cast<size_t> (blockSize));

    for (int i = 0; i < blockSize; ++i)
    {
        // Something with content at every frequency, not a sine: a sine could hide a narrow error.
        const auto value = static_cast<float> (std::sin (i * 0.11) * 0.4 + std::sin (i * 1.7) * 0.3
                                               + std::sin (i * 0.013) * 0.3);
        input[static_cast<size_t> (i)] = value;
        buffer.getWritePointer (0)[i] = value;
    }

    filter.process (buffer, clockAt());

    for (int i = 0; i < blockSize; ++i)
        REQUIRE_THAT (static_cast<double> (buffer.getReadPointer (0)[i]),
                      WithinAbs (static_cast<double> (input[static_cast<size_t> (i)]), 1.0e-6));
}

TEST_CASE ("The blend leaves the low pass and the high pass alone", "[filter][blend]")
{
    // Only the band-pass reads the blend. If it leaked into the other two types, a low-pass would start
    // passing high frequencies and the golden recipes would sound different for no stated reason.
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    for (int type : { 0, 1 })
        for (double frequency : { 200.0, 1000.0, 6000.0 })
        {
            const auto atOne = magnitudeAt (filter, frequency, type, 1000.0, 1.0, 1.0);
            const auto atLow = magnitudeAt (filter, frequency, type, 1000.0, 1.0, 0.35);

            INFO ("type " << type << " at " << frequency << " Hz");
            CHECK_THAT (atLow, WithinAbs (atOne, 1.0e-9));
        }
}

TEST_CASE ("The constant-power blend lifts the passband, by a known amount", "[filter][blend]")
{
    // D-75: the two paths carry the same content in the passband, so weights that sum to more than one
    // there are an emphasis, not an error. It is pinned here so that it stays a chosen colour rather than
    // drifting with the next change. At the centre frequency the reconstruction contributes 1 and the
    // band-pass contributes Q, so the gain is cos(b*pi/2) + sin(b*pi/2) * Q. A linear crossfade would give
    // (1 - b) + b * Q, which is 3 dB less at b = 0.5.
    FilterModule filter;
    filter.prepare (sampleRate, blockSize, 1);

    constexpr double cutoff = 1000.0;

    for (double q : { 0.7, 1.4, 2.5 })
        for (double blend : { 0.35, 0.5, 0.8, 1.0 })
        {
            const auto measured = magnitudeAt (filter, cutoff, 2, cutoff, q, blend);
            const auto reconstruction = std::cos (blend * juce::MathConstants<double>::halfPi);
            const auto pure = std::sin (blend * juce::MathConstants<double>::halfPi);
            const auto expected = reconstruction + pure * q;

            INFO ("Q " << q << " blend " << blend << ": measured " << measured
                  << " (" << juce::Decibels::gainToDecibels (measured) << " dB), predicted " << expected
                  << ", a linear crossfade would give " << ((1.0 - blend) + blend * q));
            CHECK_THAT (measured, WithinRel (expected, 0.03));
        }
}

