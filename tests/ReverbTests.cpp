// Dattorro plate (docs/DSP_NOTES.md 5). The three criteria in 5.5 were written down before the first
// attempt, so "does not sound clean" is decidable rather than a matter of opinion.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <juce_dsp/juce_dsp.h>

#include "TestSignal.h"
#include "core/Hash.h"
#include "dsp/ModuleChain.h"
#include "dsp/delay/DelayModule.h"
#include "dsp/filter/FilterModule.h"
#include "dsp/glue/GlueModule.h"
#include "dsp/reverb/ReverbModule.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;

namespace
{

constexpr int blockSize = 512;

ModuleParams makeReverbParams (double sizeValue, double decay, double dampingValue, double predelayMs,
                               double typeValue = 1.0)
{
    ModuleParams p;
    p.numValues = 6;
    p.values[0] = typeValue;
    p.values[1] = sizeValue;
    p.values[2] = decay;
    p.values[3] = dampingValue;
    p.values[4] = predelayMs;
    return p;
}

/** Impulse response of one channel. */
std::vector<float> impulseResponse (double sampleRate, double seconds, const ModuleParams& params,
                                    bool coprime = true)
{
    ReverbModule reverb;
    reverb.setCoprimeDelaysEnabled (coprime);
    reverb.prepare (sampleRate, blockSize, 2);
    reverb.setParams (params);

    const auto total = static_cast<int> (seconds * sampleRate);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (total));

    juce::AudioBuffer<float> buffer (2, blockSize);
    ClockInfo clock;

    for (int written = 0; written < total; written += blockSize)
    {
        buffer.clear();

        if (written == 0)
        {
            buffer.getWritePointer (0)[0] = 1.0f;
            buffer.getWritePointer (1)[0] = 1.0f;
        }

        reverb.process (buffer, clock);

        for (int i = 0; i < blockSize; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

/** Largest crest factor over 20 ms windows starting at `fromSeconds`. Diffuse noise sits near 4; discrete
    echoes push it far higher (docs/DSP_NOTES.md 5.5). */
double worstCrestFactor (const std::vector<float>& ir, double sampleRate, double fromSeconds)
{
    const auto windowSamples = static_cast<size_t> (0.02 * sampleRate);
    const auto from = static_cast<size_t> (fromSeconds * sampleRate);

    double worst = 0.0;

    for (size_t start = from; start + windowSamples < ir.size(); start += windowSamples)
    {
        double peak = 0.0, sumOfSquares = 0.0;

        for (size_t i = start; i < start + windowSamples; ++i)
        {
            const auto value = std::abs (static_cast<double> (ir[i]));
            peak = juce::jmax (peak, value);
            sumOfSquares += value * value;
        }

        const auto rms = std::sqrt (sumOfSquares / static_cast<double> (windowSamples));

        // Ignore windows that have already decayed into nothing.
        if (rms > 1.0e-6)
            worst = juce::jmax (worst, peak / rms);
    }

    return worst;
}

/** Spectral flatness of the tail: geometric mean over arithmetic mean of the power spectrum. Noise
    approaches one, a comb structure falls well below. */
double spectralFlatness (const std::vector<float>& ir, double sampleRate, double fromSeconds)
{
    constexpr int order = 14;
    constexpr int size = 1 << order;

    const auto from = static_cast<size_t> (fromSeconds * sampleRate);

    if (from + size >= ir.size())
        return 0.0;

    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size) * 2, 0.0f);

    for (int i = 0; i < size; ++i)
    {
        const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                    * static_cast<float> (i) / static_cast<float> (size - 1));
        data[static_cast<size_t> (i)] = ir[from + static_cast<size_t> (i)] * window;
    }

    fft.performFrequencyOnlyForwardTransform (data.data());

    // Restrict to the musically relevant band; the very top and bottom bins are dominated by the window.
    const auto binWidth = sampleRate / size;
    const auto firstBin = static_cast<int> (100.0 / binWidth);
    const auto lastBin = static_cast<int> (10000.0 / binWidth);

    double logSum = 0.0, sum = 0.0;
    int counted = 0;

    for (int bin = firstBin; bin < lastBin; ++bin)
    {
        const auto power = juce::jmax (1.0e-20, static_cast<double> (data[static_cast<size_t> (bin)])
                                              * data[static_cast<size_t> (bin)]);
        logSum += std::log (power);
        sum += power;
        ++counted;
    }

    if (counted == 0 || sum <= 0.0)
        return 0.0;

    return std::exp (logSum / counted) / (sum / counted);
}

/** Schroeder backwards integration, in dB relative to the total energy. */
std::vector<double> energyDecayCurve (const std::vector<float>& ir)
{
    std::vector<double> curve (ir.size(), 0.0);
    double running = 0.0;

    for (size_t i = ir.size(); i-- > 0;)
    {
        running += static_cast<double> (ir[i]) * ir[i];
        curve[i] = running;
    }

    const auto total = juce::jmax (1.0e-20, curve.front());

    for (auto& value : curve)
        value = 10.0 * std::log10 (juce::jmax (1.0e-20, value / total));

    return curve;
}

/** Strongest autocorrelation peak of the tail away from lag zero, normalised. Delay lengths that share a
    common multiple make the tail repeat itself, and a repeat is exactly what autocorrelation finds.
    Spectral flatness did not: it reacts to how dense a tail is, not to whether it repeats (D-71). */
double strongestRepeat (const std::vector<float>& ir, double sampleRate, double fromSeconds)
{
    const auto from = static_cast<size_t> (fromSeconds * sampleRate);
    const auto length = static_cast<size_t> (0.5 * sampleRate);

    if (from + length >= ir.size())
        return 0.0;

    // Ignore lags below 5 ms, where every signal correlates with itself.
    const auto minimumLag = static_cast<size_t> (0.005 * sampleRate);
    const auto maximumLag = length / 2;

    double energy = 0.0;

    for (size_t i = 0; i < length; ++i)
        energy += static_cast<double> (ir[from + i]) * ir[from + i];

    if (energy <= 1.0e-20)
        return 0.0;

    double strongest = 0.0;

    for (size_t lag = minimumLag; lag < maximumLag; ++lag)
    {
        double sum = 0.0;

        for (size_t i = 0; i + lag < length; ++i)
            sum += static_cast<double> (ir[from + i]) * ir[from + i + lag];

        strongest = juce::jmax (strongest, std::abs (sum) / energy);
    }

    return strongest;
}

/** Decaying Gaussian noise, which is what a diffuse tail actually resembles. Uniform noise has a crest
    factor of sqrt(3) and is the wrong yardstick (D-71). */
std::vector<float> decayingGaussianNoise (double sampleRate, double seconds, double decaySeconds)
{
    const auto length = static_cast<int> (seconds * sampleRate);
    std::vector<float> out (static_cast<size_t> (length));

    std::uint64_t state = 0x9E3779B97F4A7C15ull;

    const auto uniform = [&state]
    {
        state = splitmix64 (state);
        return (static_cast<double> (state >> 11) + 0.5) / static_cast<double> (1ull << 53);
    };

    for (int i = 0; i < length; i += 2)
    {
        // Box-Muller, so the distribution is genuinely Gaussian rather than merely random.
        const auto u1 = uniform();
        const auto u2 = uniform();
        const auto radius = std::sqrt (-2.0 * std::log (u1));
        const auto angle = juce::MathConstants<double>::twoPi * u2;

        const auto envelope = [&] (int n) { return std::exp (-3.0 * std::log (10.0) * n / (decaySeconds * sampleRate)); };

        out[static_cast<size_t> (i)] = static_cast<float> (radius * std::cos (angle) * envelope (i));

        if (i + 1 < length)
            out[static_cast<size_t> (i + 1)] = static_cast<float> (radius * std::sin (angle) * envelope (i + 1));
    }

    return out;
}

} // namespace

TEST_CASE ("The impulse response meets the three criteria", "[reverb][criteria]")
{
    // Every type, not one. Since D-99 the three are genuinely different networks - Room's lines are
    // shorter, Hall's longer - and a quality floor that only one of them has to clear is not a floor.
    // Room is the demanding case: short combs put its modes further apart, so it is the least flat, and
    // the diffusion in its allpasses is what has to make up for that.
    for (double sampleRate : { 44100.0, 48000.0 })
    for (double type : { 0.0, 1.0, 2.0 })
    {
        INFO ("type " << type);
        const auto ir = impulseResponse (sampleRate, 4.0, makeReverbParams (0.6, 2.0, 0.5, 20.0, type));

        const auto crest = worstCrestFactor (ir, sampleRate, 0.08);
        const auto flatness = spectralFlatness (ir, sampleRate, 0.2);
        const auto curve = energyDecayCurve (ir);

        // Where the decay passes -60 dB.
        size_t reached60 = 0;

        for (size_t i = 0; i < curve.size(); ++i)
            if (curve[i] < -60.0)
            {
                reached60 = i;
                break;
            }

        // Largest deviation from a straight line between the start and the -60 dB point.
        double worstDeviation = 0.0;

        if (reached60 > 0)
            for (size_t i = 0; i < reached60; ++i)
            {
                const auto expected = curve.front() + (-60.0 - curve.front())
                                                    * static_cast<double> (i) / static_cast<double> (reached60);
                worstDeviation = juce::jmax (worstDeviation, std::abs (curve[i] - expected));
            }

        UNSCOPED_INFO ("at " << sampleRate << " Hz, type " << type << ": worst crest after 80 ms " << crest
                       << ", spectral flatness " << flatness
                       << ", reaches -60 dB after " << static_cast<double> (reached60) / sampleRate << " s"
                       << ", worst deviation from the line " << worstDeviation << " dB");

        // The limit comes from the Gaussian calibration below, not from a number picked by hand (D-71).
        CHECK (crest < 6.47);
        CHECK (flatness > 0.15);
        CHECK (reached60 > 0);
        CHECK (worstDeviation < 6.0);
    }
}

TEST_CASE ("Mutation probe: delays on a common multiple make the tail repeat", "[reverb][mutation]")
{
    // docs/DSP_NOTES.md 5.6. The lengths are mutually prime on purpose. Spectral flatness turned out not
    // to notice when they are not: it reacts to how dense a tail is, not to whether it repeats, and it
    // even read *higher* for the degenerate set. Autocorrelation asks the right question (D-71).
    constexpr double sampleRate = 48000.0;

    const auto coprime = impulseResponse (sampleRate, 4.0, makeReverbParams (0.6, 2.0, 0.5, 20.0), true);
    const auto equal = impulseResponse (sampleRate, 4.0, makeReverbParams (0.6, 2.0, 0.5, 20.0), false);

    const auto coprimeRepeat = strongestRepeat (coprime, sampleRate, 0.2);
    const auto equalRepeat = strongestRepeat (equal, sampleRate, 0.2);

    UNSCOPED_INFO ("strongest repeat: coprime " << coprimeRepeat << ", common multiple " << equalRepeat);
    CHECK (equalRepeat > coprimeRepeat * 1.5);
}

TEST_CASE ("The predelay is where it says it is", "[reverb]")
{
    constexpr double sampleRate = 48000.0;
    const auto predelayMs = 30.0;

    const auto ir = impulseResponse (sampleRate, 1.0, makeReverbParams (0.5, 1.0, 0.5, predelayMs));

    size_t firstSound = 0;

    for (size_t i = 0; i < ir.size(); ++i)
        if (std::abs (ir[i]) > 1.0e-5f)
        {
            firstSound = i;
            break;
        }

    const auto expected = predelayMs * 0.001 * sampleRate;
    UNSCOPED_INFO ("first output at " << firstSound << " samples, predelay is " << expected);

    // The plate adds its own shortest path on top of the predelay, so allow for that but not for less.
    CHECK (static_cast<double> (firstSound) >= expected * 0.9);
    CHECK (static_cast<double> (firstSound) < expected + 0.05 * sampleRate);
}

TEST_CASE ("The reverb reports no latency", "[reverb]")
{
    ReverbModule reverb;
    reverb.prepare (48000.0, blockSize, 2);
    CHECK (reverb.getLatencySamples() == 0);

    reverb.setParams (makeReverbParams (0.8, 5.0, 0.7, 60.0));
    CHECK (reverb.getLatencySamples() == 0);
}

TEST_CASE ("The decay time follows the setting", "[reverb]")
{
    constexpr double sampleRate = 48000.0;

    for (double wanted : { 1.0, 3.0 })
    {
        const auto ir = impulseResponse (sampleRate, wanted * 3.0, makeReverbParams (0.6, wanted, 0.3, 5.0));
        const auto curve = energyDecayCurve (ir);

        size_t reached60 = 0;

        for (size_t i = 0; i < curve.size(); ++i)
            if (curve[i] < -60.0)
            {
                reached60 = i;
                break;
            }

        const auto measured = static_cast<double> (reached60) / sampleRate;
        UNSCOPED_INFO ("asked for " << wanted << " s, measured " << measured << " s");

        REQUIRE (reached60 > 0);
        CHECK (measured > wanted * 0.6);
        CHECK (measured < wanted * 1.6);
    }
}

TEST_CASE ("Reset clears the tail", "[reverb]")
{
    ReverbModule reverb;
    reverb.prepare (48000.0, blockSize, 2);
    reverb.setParams (makeReverbParams (0.7, 3.0, 0.4, 10.0));

    juce::AudioBuffer<float> buffer (2, blockSize);
    ClockInfo clock;

    for (int block = 0; block < 20; ++block)
    {
        buffer.clear();

        if (block == 0)
            for (int channel = 0; channel < 2; ++channel)
                buffer.getWritePointer (channel)[0] = 1.0f;

        reverb.process (buffer, clock);
    }

    reverb.reset();
    buffer.clear();
    reverb.process (buffer, clock);

    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < blockSize; ++i)
            REQUIRE (juce::exactlyEqual (buffer.getReadPointer (channel)[i], 0.0f));
}

TEST_CASE ("Maximum decay stays finite for a minute", "[reverb]")
{
    for (double sampleRate : { 44100.0, 96000.0 })
    {
        ReverbModule reverb;
        reverb.prepare (sampleRate, blockSize, 2);
        reverb.setParams (makeReverbParams (1.0, 8.0, 0.0, 60.0));

        juce::AudioBuffer<float> buffer (2, blockSize);
        ClockInfo clock;

        const auto blocks = static_cast<int> (60.0 * sampleRate / blockSize);
        INFO ("sample rate " << sampleRate);

        for (int block = 0; block < blocks; ++block)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                    buffer.getWritePointer (channel)[i] = (i % 11 < 5) ? 0.9f : -0.9f;

            reverb.process (buffer, clock);

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = buffer.getReadPointer (channel)[i];
                    REQUIRE (std::isfinite (value));
                    REQUIRE (std::abs (value) < 12.0f);
                }
        }
    }
}

TEST_CASE ("Calibration: decaying Gaussian noise sets the crest limit", "[reverb][criteria]")
{
    // The rule is fixed before the measurement, so the limit cannot be fitted to what was built (D-71):
    //
    //   limit = worst-window crest of decaying Gaussian noise, times 1.4
    //
    // The factor allows for a tail being slightly less diffuse than noise in its first moments while still
    // excluding both plate attempts, which read 9.13 and 11.05.
    //
    // Predicted analytically before running it: the measure takes the worst of about 195 windows of 960
    // samples, and the largest of N Gaussian samples grows as sqrt(2 ln N), so about 4.9. That puts the
    // limit near 6.9.
    constexpr double sampleRate = 48000.0;
    constexpr double calibrationFactor = 1.4;

    const auto noise = decayingGaussianNoise (sampleRate, 4.0, 2.0);

    const auto gaussianCrest = worstCrestFactor (noise, sampleRate, 0.08);
    const auto gaussianFlatness = spectralFlatness (noise, sampleRate, 0.2);
    const auto gaussianRepeat = strongestRepeat (noise, sampleRate, 0.2);

    const auto limit = gaussianCrest * calibrationFactor;

    UNSCOPED_INFO ("decaying Gaussian noise reads: worst crest " << gaussianCrest
                   << ", flatness " << gaussianFlatness << ", strongest repeat " << gaussianRepeat);
    UNSCOPED_INFO ("so the crest limit is " << gaussianCrest << " x " << calibrationFactor
                   << " = " << limit);

    // The reverb, measured the same way.
    const auto ir = impulseResponse (sampleRate, 4.0, makeReverbParams (0.6, 2.0, 0.5, 20.0));
    const auto reverbCrest = worstCrestFactor (ir, sampleRate, 0.08);

    UNSCOPED_INFO ("the reverb reads " << reverbCrest << ", which is "
                   << (reverbCrest <= limit ? "inside" : "outside") << " the limit");

    // Uniform noise, for the record: it reads about 1.85 because its crest factor is sqrt(3), which is why
    // the first calibration was wrong.
    CHECK (gaussianCrest > 3.5);
    CHECK (gaussianCrest < 7.0);
    CHECK (reverbCrest <= limit);
}

TEST_CASE ("CPU cost of the four built modules", "[reverb][performance]")
{
    // TASKS Phase 3 asks for the load with all modules active. Only four exist, so this is a floor and not
    // the final number. Measured as processing time against real time at 48 kHz with 64 sample blocks,
    // which is the worst case FL is likely to ask for.
    constexpr double rate = 48000.0;
    constexpr int smallBlock = 64;
    constexpr double seconds = 20.0;

    FilterModule filter;
    DelayModule delay;
    ReverbModule reverb;
    GlueModule glue;

    ModuleChain chain;
    chain.addModule (&filter);
    chain.addModule (&delay);
    chain.addModule (&reverb);
    chain.addModule (&glue);
    chain.setGlobalMix (0.85);
    chain.prepare (rate, smallBlock, 2);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::filter),
                                   static_cast<std::uint8_t> (ModuleId::delay),
                                   static_cast<std::uint8_t> (ModuleId::reverb),
                                   static_cast<std::uint8_t> (ModuleId::glue) };
    chain.setOrder (order, 4);

    ModuleParams filterParameters;
    filterParameters.numValues = 9;
    filterParameters.values[1] = 1200.0;
    filterParameters.values[2] = 1.6;
    filterParameters.values[3] = 0.3;
    chain.setModuleParams (ModuleId::filter, filterParameters);
    filter.setTypeAndAmount (0, 1.0);
    filter.setSweepTiming (0.5, 0.0);

    ModuleParams delayParameters;
    delayParameters.numValues = 6;
    delayParameters.values[1] = 0.4;
    delayParameters.values[2] = 120.0;
    delayParameters.values[3] = 6000.0;
    delayParameters.mix = 0.3;
    chain.setModuleParams (ModuleId::delay, delayParameters);
    delay.setNoteLengthInQuarters (0.5);

    ModuleParams reverbParameters;
    reverbParameters.numValues = 6;
    reverbParameters.values[1] = 0.7;
    reverbParameters.values[2] = 3.0;
    reverbParameters.values[3] = 0.5;
    reverbParameters.values[4] = 20.0;
    reverbParameters.mix = 0.2;
    chain.setModuleParams (ModuleId::reverb, reverbParameters);

    chain.setModuleParams (ModuleId::glue, ModuleParams {});
    glue.setWidthPercent (110.0);

    juce::AudioBuffer<float> buffer (2, smallBlock);
    ClockInfo clock;
    clock.bpm = 120.0;
    clock.isPlaying = true;
    clock.ppqPerSample = 120.0 / 60.0 / rate;

    const auto blocks = static_cast<int> (seconds * rate / smallBlock);
    const auto start = juce::Time::getHighResolutionTicks();
    int index = 0;

    for (int block = 0; block < blocks; ++block)
    {
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < smallBlock; ++i)
                buffer.getWritePointer (channel)[i] = testsignal::drumLoop (index + i, rate);

        chain.process (buffer, clock);
        clock.ppqAtBlockStart += clock.ppqPerSample * smallBlock;
        clock.sampleIndexAtBlockStart += smallBlock;
        index += smallBlock;
    }

    const auto elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
    const auto load = 100.0 * elapsed / seconds;

    UNSCOPED_INFO ("four modules at 48 kHz with 64 sample blocks: " << load
                   << " percent of one core (" << elapsed << " s for " << seconds << " s of audio)");

    // A generous ceiling: the target in TASKS Phase 7 is under 3 percent with everything active, and this
    // is a debug-capable build on one machine, so this only catches something going badly wrong.
    CHECK (load < 25.0);
}
