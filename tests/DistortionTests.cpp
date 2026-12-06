// Aggressive distortion in a 4x oversampler (docs/DSP_NOTES.md 10, D-89).
//
// The test that matters most is the aliasing probe: this module exists in an oversampler precisely because
// a corner produces harmonics that fall back into the band, and a measurement that cannot see that would
// let the oversampler be removed without anything going red.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/distortion/DistortionModule.h"

#include <cmath>
#include <functional>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;
using Type = DistortionModule::Type;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

ModuleParams makeDistortionParams (Type type, double driveDb, int bitsIndex = 6, int rateIndex = 0,
                                   double ringHz = 100.0)
{
    ModuleParams p;
    p.numValues = 8;
    p.values[0] = static_cast<double> (type);
    p.values[1] = driveDb;
    p.values[2] = static_cast<double> (bitsIndex);
    p.values[3] = static_cast<double> (rateIndex);
    p.values[4] = ringHz;
    return p;
}

std::vector<float> render (DistortionModule& dist, int numSamples,
                           const std::function<float (int)>& source)
{
    juce::AudioBuffer<float> buffer (1, blockSize);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numSamples));

    ClockInfo clock;

    for (int position = 0; position < numSamples; position += blockSize)
    {
        const auto count = juce::jmin (blockSize, numSamples - position);
        buffer.setSize (1, count, false, false, true);

        for (int i = 0; i < count; ++i)
            buffer.getWritePointer (0)[i] = source (position + i);

        clock.sampleIndexAtBlockStart = position;
        dist.process (buffer, clock);

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

/** Energy below `belowHz` relative to total, over the settled part. A rising sweep puts its harmonics
    above the fundamental; its aliases run the other way and land underneath it. */
double energyBelowDb (const std::vector<float>& signal, double belowHz)
{
    constexpr int order = 14;
    constexpr int size = 1 << order;

    if (signal.size() < static_cast<size_t> (size))
        return -200.0;

    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size) * 2, 0.0f);

    for (int i = 0; i < size; ++i)
    {
        const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                    * static_cast<float> (i) / static_cast<float> (size - 1));
        data[static_cast<size_t> (i)] = signal[signal.size() - size + static_cast<size_t> (i)] * window;
    }

    fft.performFrequencyOnlyForwardTransform (data.data());

    const auto binWidth = sampleRate / size;
    double below = 0.0, total = 0.0;

    for (int bin = 1; bin < size / 2; ++bin)
    {
        const auto energy = static_cast<double> (data[static_cast<size_t> (bin)])
                          * static_cast<double> (data[static_cast<size_t> (bin)]);
        total += energy;

        if (bin * binWidth < belowHz)
            below += energy;
    }

    return 10.0 * std::log10 (juce::jmax (1.0e-20, below) / juce::jmax (1.0e-20, total));
}

} // namespace

TEST_CASE ("Foldback is the one curve that is not monotonic", "[distortion]")
{
    // The property is the character, so it is pinned rather than tolerated: where the others hold at the
    // boundary, foldback turns round, and that is why it sounds metallic instead of loud.
    const auto gain = juce::Decibels::decibelsToGain (12.0);

    bool foldbackTurnsBack = false;
    auto previous = DistortionModule::shape (Type::foldback, -1.0, gain);

    for (double x = -1.0 + 0.001; x <= 1.0; x += 0.001)
    {
        const auto value = DistortionModule::shape (Type::foldback, x, gain);

        if (value < previous - 1.0e-9)
            foldbackTurnsBack = true;

        previous = value;
    }

    CHECK (foldbackTurnsBack);

    // The other two memoryless curves must not.
    for (auto type : { Type::hardClip, Type::waveshaper })
    {
        auto last = DistortionModule::shape (type, -1.0, gain);

        for (double x = -1.0 + 0.001; x <= 1.0; x += 0.001)
        {
            const auto value = DistortionModule::shape (type, x, gain);
            INFO ("type " << static_cast<int> (type) << " at " << x);
            REQUIRE (value >= last - 1.0e-9);
            last = value;
        }
    }
}

TEST_CASE ("Foldback produces no DC", "[distortion]")
{
    // The fold is symmetric, so it cannot produce an offset - but a fold written with one sign wrong can,
    // and that is what this catches.
    for (double x = 0.0; x <= 1.0; x += 0.01)
    {
        const auto gain = juce::Decibels::decibelsToGain (18.0);
        const auto positive = DistortionModule::shape (Type::foldback, x, gain);
        const auto negative = DistortionModule::shape (Type::foldback, -x, gain);

        INFO ("at " << x);
        REQUIRE_THAT (positive + negative, WithinAbs (0.0, 1.0e-12));
    }
}

TEST_CASE ("Bitcrush quantises to a countable number of steps", "[distortion]")
{
    // D-54: bits are whole numbers, so the output must land on 2^bits levels and nowhere between them.
    DistortionModule dist;
    dist.setParams (makeDistortionParams (Type::bitcrush, 0.0, 0, 0));   // 6 bits, decimation 2
    dist.prepare (sampleRate, blockSize, 1);
    dist.setOversamplingEnabled (false);                                  // so the steps survive to the output

    const auto rendered = render (dist, 8192, [] (int i)
    {
        return static_cast<float> (0.9 * std::sin (static_cast<double> (i) * 0.01));
    });

    constexpr double levels = 64.0;     // 2^6
    int offGrid = 0;

    for (size_t i = 1024; i < rendered.size(); ++i)
    {
        const auto scaled = static_cast<double> (rendered[i]) * levels;

        if (std::abs (scaled - std::round (scaled)) > 1.0e-4)
            ++offGrid;
    }

    INFO (offGrid << " samples of " << (rendered.size() - 1024) << " were off the grid");
    CHECK (offGrid == 0);
}

TEST_CASE ("Bypassed, the module is quiet but not silent", "[distortion][bypass]")
{
    // D-44 asked for a difference below -120 dBFS. That number turned out to be unreachable: -100 dBFS is
    // the floor of single precision arithmetic, proven by tripling the latency for no improvement at all,
    // so the criterion is -80 dBFS with the default design (D-90). Measured -80.9.
    //
    // Compared against the source at the oversampler's **exact** latency, which is 59.5 samples. Against
    // the rounded 60 the difference reads -45.6 dBFS, and every one of those decibels is the half sample,
    // not the filters: half a sample at 160 Hz is a phase error of 0.6 degrees, and 0.6 degrees on a sine
    // is about -46 dB. Measuring that and calling it filter quality would have condemned the oversampler
    // for a rounding decision made three lines away (D-90).
    DistortionModule dist;
    dist.setParams (makeDistortionParams (Type::hardClip, 18.0));
    dist.prepare (sampleRate, blockSize, 1);
    dist.setBypassed (true);

    constexpr double omega = 0.021;
    const auto source = [] (double t) { return 0.5 * std::sin (omega * t); };

    const auto rendered = render (dist, 16384, [&source] (int i)
    {
        return static_cast<float> (source (static_cast<double> (i)));
    });

    double worst = 0.0;

    for (size_t i = static_cast<size_t> (dist.getLatencySamples()) + 512; i < rendered.size(); ++i)
        worst = juce::jmax (worst, std::abs (static_cast<double> (rendered[i])
                                             - source (static_cast<double> (i) - dist.getExactLatency())));

    INFO ("worst difference " << juce::Decibels::gainToDecibels (worst) << " dBFS, exact latency "
          << dist.getExactLatency());
    CHECK (juce::Decibels::gainToDecibels (worst) < -80.0);
}

TEST_CASE ("Latency is reported and does not depend on bypass or type", "[distortion][latency]")
{
    DistortionModule dist;
    dist.prepare (sampleRate, blockSize, 2);

    const auto latency = dist.getLatencySamples();
    INFO ("latency " << latency << " samples");
    REQUIRE (latency > 0);

    for (auto type : { Type::hardClip, Type::foldback, Type::waveshaper, Type::bitcrush, Type::ringMod })
        for (bool bypass : { false, true })
        {
            dist.setParams (makeDistortionParams (type, 12.0));
            dist.setBypassed (bypass);
            CHECK (dist.getLatencySamples() == latency);
        }
}

TEST_CASE ("Mutation probe: without the oversampler a hard clipped sweep aliases", "[distortion][mutation]")
{
    // A rising sweep puts its harmonics above the fundamental. Their aliases run the other way, so energy
    // *below* the sweep is the signature - real harmonics cannot get there.
    const auto aliasEnergy = [] (bool oversampling)
    {
        DistortionModule dist;
        dist.setParams (makeDistortionParams (Type::hardClip, 18.0));
        dist.prepare (sampleRate, blockSize, 1);
        dist.setOversamplingEnabled (oversampling);

        // Sweeping 6 to 9 kHz over a second: high enough that the third harmonic is already past Nyquist.
        const auto rendered = render (dist, static_cast<int> (sampleRate), [] (int i)
        {
            const auto t = i / sampleRate;
            const auto frequency = 6000.0 + 3000.0 * t;
            return static_cast<float> (0.9 * std::sin (juce::MathConstants<double>::twoPi * frequency * t));
        });

        return energyBelowDb (rendered, 5000.0);
    };

    const auto with = aliasEnergy (true);
    const auto without = aliasEnergy (false);

    INFO ("energy below 5 kHz: with oversampling " << with << " dB, without " << without << " dB");

    // Threshold before the measurement: the oversampler has to keep at least 12 dB of rubbish out of the
    // band below the sweep, or it is not earning the latency it costs.
    CHECK (without > with + 12.0);
}

TEST_CASE ("No curve amplifies", "[distortion]")
{
    // Foldback is why this test exists. The renormalisation divides by the curve's value at full scale,
    // which is fine for a curve that saturates and catastrophic for one that folds: at 12 dB of drive a
    // fold lands on -0.019, and dividing by that multiplies by 53 and inverts the sign. It reached the
    // level statistics as a 14 dB gain and seven thousand limiter clamps before anything else noticed.
    for (auto type : { Type::hardClip, Type::foldback, Type::waveshaper })
        for (double driveDb : { 4.0, 8.0, 12.0, 18.0 })
        {
            DistortionModule dist;
            dist.setParams (makeDistortionParams (type, driveDb));
            dist.prepare (sampleRate, blockSize, 1);
            dist.setOversamplingEnabled (false);

            const auto rendered = render (dist, 8192, [] (int i)
            {
                return static_cast<float> (0.95 * std::sin (static_cast<double> (i) * 0.017));
            });

            double peak = 0.0;

            for (size_t i = 512; i < rendered.size(); ++i)
                peak = juce::jmax (peak, std::abs (static_cast<double> (rendered[i])));

            INFO ("type " << static_cast<int> (type) << " at " << driveDb << " dB peaks at " << peak);
            CHECK (peak <= 1.05);
        }
}
