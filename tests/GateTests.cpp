// The gate (docs/DSP_NOTES.md 6). A volume shaper, not a dynamic gate: the curve hangs on the song
// position, so everything here is checked against an arithmetic prediction rather than against a number
// read off a run.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Spectrum.h"
#include "dsp/gate/GateModule.h"

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using namespace shufflefx;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

ClockInfo clockAt (double ppq = 0.0)
{
    ClockInfo info;
    info.bpm = 120.0;
    info.isPlaying = true;
    info.ppqAtBlockStart = ppq;
    info.ppqPerSample = 120.0 / 60.0 / sampleRate;
    return info;
}

ModuleParams makeGateParams (double depth)
{
    ModuleParams p;
    p.numValues = 9;
    p.values[2] = depth;
    return p;
}

/** Renders `numSamples` of a steady sine through a gate, advancing the clock by the song position. */
std::vector<float> render (GateModule& gate, int numSamples, int perBlock, double carrierHz)
{
    juce::AudioBuffer<float> buffer (1, perBlock);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numSamples));

    auto clock = clockAt();

    for (int position = 0; position < numSamples; position += perBlock)
    {
        const auto count = juce::jmin (perBlock, numSamples - position);
        buffer.setSize (1, count, false, false, true);

        for (int i = 0; i < count; ++i)
            buffer.getWritePointer (0)[i] = static_cast<float> (
                std::sin (juce::MathConstants<double>::twoPi * carrierHz * (position + i) / sampleRate));

        clock.ppqAtBlockStart = position * clock.ppqPerSample;
        clock.sampleIndexAtBlockStart = position;
        gate.process (buffer, clock);

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

} // namespace

TEST_CASE ("The depth curve is a dB scale, not a linear one", "[gate]")
{
    // D-20. Table value 1 is 0 dB, table value 0 is exactly -depth * 36 dB, and half way is half the dB.
    for (double depth : { 0.35, 0.6, 0.85 })
    {
        INFO ("depth " << depth);

        CHECK_THAT (GateModule::gainFor (1.0, depth), WithinAbs (1.0, 1.0e-12));

        const auto closedDb = juce::Decibels::gainToDecibels (GateModule::gainFor (0.0, depth));
        CHECK_THAT (closedDb, WithinAbs (-depth * GateModule::depthRangeDb, 1.0e-9));

        const auto halfDb = juce::Decibels::gainToDecibels (GateModule::gainFor (0.5, depth));
        CHECK_THAT (halfDb, WithinAbs (-0.5 * depth * GateModule::depthRangeDb, 1.0e-9));

        // And that is emphatically not the linear reading, which would sit far higher.
        const auto linearHalf = juce::Decibels::gainToDecibels (
            GateModule::gainFor (0.5, depth, GateModule::Axis::linear));
        INFO ("dB axis " << halfDb << " dB, linear reading " << linearHalf << " dB");
        CHECK (linearHalf > halfDb + 2.0);
    }

    // The documented endpoints from DESIGN 5.2.
    CHECK_THAT (juce::Decibels::gainToDecibels (GateModule::gainFor (0.0, 0.85)), WithinAbs (-30.6, 0.05));
    CHECK_THAT (juce::Decibels::gainToDecibels (GateModule::gainFor (0.0, 0.35)), WithinAbs (-12.6, 0.05));
}

TEST_CASE ("Smoothing attenuates a sine shape by sinc of the window", "[gate][smooth]")
{
    // D-81: a centred moving average of width w over a curve of period one attenuates it by
    // sinc(w) = sin(pi w)/(pi w). Checked against that, not against a measured number.
    for (double width : { 0.1, 0.2, 0.4 })
    {
        shapes::ShapeTable plain, smoothed;
        plain.bake (shapes::Shape::sine, 1.0, 0.5, 3, 0.0);
        smoothed.bake (shapes::Shape::sine, 1.0, 0.5, 3, width);

        // Peak to trough, which is twice the amplitude of the cosine.
        const auto swing = [] (const shapes::ShapeTable& table)
        {
            double low = 1.0, high = 0.0;

            for (int i = 0; i < 256; ++i)
            {
                const auto value = table.at (i / 256.0);
                low = juce::jmin (low, static_cast<double> (value));
                high = juce::jmax (high, static_cast<double> (value));
            }

            return high - low;
        };

        const auto expected = std::sin (juce::MathConstants<double>::pi * width)
                            / (juce::MathConstants<double>::pi * width);

        const auto measured = swing (smoothed) / swing (plain);
        INFO ("width " << width << ": measured " << measured << ", sinc predicts " << expected);
        CHECK_THAT (measured, WithinRel (expected, 0.02));
    }
}

TEST_CASE ("Smoothing wraps around the cycle instead of stopping at the edge", "[gate][smooth]")
{
    // A window that clips at the table edge turns a periodic curve into one with a step at phase zero,
    // which is a click exactly once per cycle. Sine is continuous across the wrap, so the smoothed table
    // must be too.
    shapes::ShapeTable table;
    table.bake (shapes::Shape::sine, 1.0, 0.5, 3, 0.3);

    const auto justBefore = table.at (255.0 / 256.0);
    const auto atZero = table.at (0.0);
    const auto justAfter = table.at (1.0 / 256.0);

    INFO ("before " << justBefore << ", at zero " << atZero << ", after " << justAfter);

    // The step across the wrap must be no larger than a step in the middle of the curve.
    const auto wrapStep = std::abs (atZero - justBefore);
    const auto innerStep = std::abs (table.at (0.5) - table.at (0.5 - 1.0 / 256.0));
    CHECK (wrapStep < innerStep + 1.0e-6f);
}

TEST_CASE ("A short pulse smoothed wider than its duty never fully opens", "[gate][smooth]")
{
    // D-81 names this consequence explicitly: the maximum is duty/smooth. It matters because it lowers the
    // level the autogain then has to make up.
    shapes::ShapeTable table;
    table.bake (shapes::Shape::pulse, 1.0, 0.25, 3, 0.4);

    double high = 0.0;

    for (int i = 0; i < 256; ++i)
        high = juce::jmax (high, static_cast<double> (table.at (i / 256.0)));

    INFO ("peak " << high << ", duty/smooth predicts " << (0.25 / 0.4));
    CHECK_THAT (high, WithinAbs (0.25 / 0.4, 0.03));
}

TEST_CASE ("The cycle hangs on the song position, not on a counter", "[gate]")
{
    // Same song position, different block size: the same samples. And a jump to a different position must
    // land on the right part of the curve immediately, with no run-up.
    const auto renderAt = [] (int perBlock)
    {
        GateModule gate;
        gate.setParams (makeGateParams (0.85));      // before prepare, so the depth starts on its value
        gate.prepare (sampleRate, perBlock, 1);
        gate.setShape (shapes::Shape::rampDown, 1.0, 0.5, 3, 0.05);
        gate.setTiming (1.0, 0.0);

        return render (gate, 48000, perBlock, 1000.0);
    };

    const auto small = renderAt (64);
    const auto large = renderAt (4096);

    REQUIRE (small.size() == large.size());

    for (size_t i = 0; i < small.size(); ++i)
    {
        INFO ("sample " << i);
        REQUIRE_THAT (small[i], WithinAbs (large[i], 1.0e-6f));
    }
}

TEST_CASE ("A loop jump lands on the right part of the curve", "[gate]")
{
    GateModule gate;
    gate.setParams (makeGateParams (0.85));
    gate.prepare (sampleRate, blockSize, 1);
    gate.setShape (shapes::Shape::rampDown, 1.0, 0.5, 3, 0.0);
    gate.setTiming (1.0, 0.0);

    // A quarter note cycle at 120 BPM. Jump straight to the middle of a cycle: the gain there is the
    // table's value at 0.5, whatever happened before.
    juce::AudioBuffer<float> buffer (1, 1);
    buffer.getWritePointer (0)[0] = 1.0f;

    auto clock = clockAt (16.5);          // half way through a quarter note cycle
    gate.process (buffer, clock);

    shapes::ShapeTable reference;
    reference.bake (shapes::Shape::rampDown, 1.0, 0.5, 3, 0.0);
    const auto expected = GateModule::gainFor (reference.at (0.5), 0.85);

    INFO ("expected " << expected << ", got " << buffer.getReadPointer (0)[0]);
    CHECK_THAT (static_cast<double> (buffer.getReadPointer (0)[0]), WithinAbs (expected, 1.0e-4));
}

TEST_CASE ("Mutation probe: a gain computed per block arrives as sidebands", "[gate][mutation]")
{
    // The same probe as the filter's coefficient grid and the chain's blend: a staircase on a gain is
    // amplitude modulation, and it shows up at the block rate.
    const auto sidebands = [] (GateModule::GainMode mode)
    {
        GateModule gate;
        gate.setParams (makeGateParams (0.85));
        gate.prepare (sampleRate, 64, 1);
        gate.setShape (shapes::Shape::sine, 1.0, 0.5, 3, 0.05);
        gate.setTiming (0.25, 0.0);       // a sixteenth: the fastest the recipe can ask for
        gate.setGainMode (mode);

        return spectrum::sidebandEnergyDb (render (gate, 48000, 64, 3000.0), 3000.0, sampleRate);
    };

    const auto perSample = sidebands (GateModule::GainMode::perSample);
    const auto perBlock = sidebands (GateModule::GainMode::perBlock);

    INFO ("per sample " << perSample << " dB, per block " << perBlock << " dB");

    // Threshold set before the measurement: the staircase has to cost at least 12 dB, or computing the
    // gain per sample is decoration.
    CHECK (perBlock > perSample + 12.0);
}
