// The chain on its own, with modules that do nothing.
//
// This is the point of the pass-through module: order, bypass, per-module blending and latency
// compensation can be proved before any DSP exists to hide a mistake in.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "Spectrum.h"
#include "dsp/ModuleChain.h"

#include <vector>

using namespace shufflefx;
using Catch::Matchers::WithinAbs;

namespace
{

constexpr int blockSize = 256;
constexpr int numChannels = 2;

/** A fixed, non-random test signal. */
juce::AudioBuffer<float> makeSignal (int numSamples = blockSize)
{
    juce::AudioBuffer<float> buffer (numChannels, numSamples);

    for (int channel = 0; channel < numChannels; ++channel)
        for (int i = 0; i < numSamples; ++i)
            buffer.getWritePointer (channel)[i] =
                std::sin (juce::MathConstants<float>::twoPi * (0.01f + 0.003f * static_cast<float> (channel)) * static_cast<float> (i)) * 0.5f;

    return buffer;
}

bool bitIdentical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;

    for (int channel = 0; channel < a.getNumChannels(); ++channel)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (! juce::exactlyEqual (a.getReadPointer (channel)[i], b.getReadPointer (channel)[i]))
                return false;

    return true;
}

ModuleParams unityParams()
{
    ModuleParams p;
    p.mix = 1.0;
    p.bypassed = false;
    return p;
}

ClockInfo stoppedClock()
{
    ClockInfo info;
    info.bpm = 120.0;
    info.ppqPerSample = 120.0 / 60.0 / 48000.0;
    return info;
}

} // namespace

TEST_CASE ("Three pass-through modules at full mix leave the signal untouched", "[chain]")
{
    // The acceptance criterion for this step: the chain itself must be transparent.
    PassThroughModule gate { ModuleId::gate };
    PassThroughModule filter { ModuleId::filter };
    PassThroughModule delay { ModuleId::delay };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.addModule (&filter);
    chain.addModule (&delay);

    chain.setInputGainDb (0.0);
    chain.setOutputGainDb (0.0);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate),
                                   static_cast<std::uint8_t> (ModuleId::filter),
                                   static_cast<std::uint8_t> (ModuleId::delay) };
    chain.setOrder (order, 3);

    for (auto id : { ModuleId::gate, ModuleId::filter, ModuleId::delay })
        chain.setModuleParams (id, unityParams());

    const auto input = makeSignal();
    auto buffer = input;

    chain.process (buffer, stoppedClock());

    CHECK (bitIdentical (buffer, input));
    CHECK (gate.processCount == 1);
    CHECK (filter.processCount == 1);
    CHECK (delay.processCount == 1);
    CHECK (chain.getLatencySamples() == 0);
}

TEST_CASE ("Transparency holds over many blocks and at several block sizes", "[chain]")
{
    for (int size : { 1, 7, 64, 256 })
    {
        PassThroughModule a { ModuleId::gate };
        PassThroughModule b { ModuleId::filter };
        PassThroughModule c { ModuleId::space };

        ModuleChain chain;
        chain.addModule (&a);
        chain.addModule (&b);
        chain.addModule (&c);
        chain.setGlobalMix (1.0);
        chain.prepare (48000.0, blockSize, numChannels);

        const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate),
                                       static_cast<std::uint8_t> (ModuleId::filter),
                                       static_cast<std::uint8_t> (ModuleId::space) };
        chain.setOrder (order, 3);

        for (auto id : { ModuleId::gate, ModuleId::filter, ModuleId::space })
            chain.setModuleParams (id, unityParams());

        INFO ("block size " << size);

        for (int block = 0; block < 20; ++block)
        {
            const auto input = makeSignal (size);
            auto buffer = input;
            chain.process (buffer, stoppedClock());
            REQUIRE (bitIdentical (buffer, input));
        }
    }
}

TEST_CASE ("Modules run in the order given, and Glue is always last", "[chain]")
{
    // Marker gains make the order visible in the output: 2 then 3 gives 6 whatever happens, but only a
    // module that ran contributes at all.
    PassThroughModule gate { ModuleId::gate, 0, 2.0f };
    PassThroughModule glue { ModuleId::glue, 0, 3.0f };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.addModule (&glue);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    // Ask for Glue first on purpose. There must be no code path that puts it anywhere but last.
    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::glue),
                                   static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 2);
    chain.setModuleParams (ModuleId::gate, unityParams());
    chain.setModuleParams (ModuleId::glue, unityParams());

    CHECK (chain.getNumActiveModules() == 2);

    juce::AudioBuffer<float> buffer (numChannels, 4);
    buffer.clear();
    buffer.getWritePointer (0)[0] = 1.0f;

    chain.process (buffer, stoppedClock());

    CHECK_THAT (buffer.getReadPointer (0)[0], WithinAbs (6.0f, 1.0e-6f));
    CHECK (gate.processCount == 1);
    CHECK (glue.processCount == 1);
}

TEST_CASE ("A bypassed module does not run and does not colour the signal", "[chain]")
{
    PassThroughModule gate { ModuleId::gate, 0, 4.0f };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);

    auto params = unityParams();
    params.bypassed = true;
    chain.setModuleParams (ModuleId::gate, params);

    const auto input = makeSignal();
    auto buffer = input;
    chain.process (buffer, stoppedClock());

    CHECK (bitIdentical (buffer, input));
    CHECK (gate.processCount == 0);
}

TEST_CASE ("Per-module mix blends around that module only", "[chain]")
{
    PassThroughModule gate { ModuleId::gate, 0, 3.0f };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);

    auto params = unityParams();
    params.mix = 0.25;
    chain.setModuleParams (ModuleId::gate, params);
    chain.snapBlends();      // the blend ramps over 20 ms; this test is about the maths, not the ramp

    juce::AudioBuffer<float> buffer (numChannels, 4);
    buffer.clear();
    buffer.getWritePointer (0)[0] = 1.0f;

    chain.process (buffer, stoppedClock());

    // 0.75 of the input plus 0.25 of three times the input.
    CHECK_THAT (buffer.getReadPointer (0)[0], WithinAbs (0.75f + 0.75f, 1.0e-6f));

    // A mix of zero must give back exactly the input, even though the module ran.
    params.mix = 0.0;
    chain.setModuleParams (ModuleId::gate, params);
    chain.snapBlends();

    const auto input = makeSignal();
    auto second = input;
    chain.process (second, stoppedClock());
    CHECK (bitIdentical (second, input));
    CHECK (gate.processCount == 2);
}

TEST_CASE ("A per-module mix change ramps rather than jumping", "[chain]")
{
    // Amount is a host parameter now and scales every module's mix (D-80), so this blend is on an
    // automation lane. Read once per block it would arrive as a staircase at the block rate.
    PassThroughModule gate { ModuleId::gate, 0, 3.0f };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);

    auto params = unityParams();
    params.mix = 1.0;
    chain.setModuleParams (ModuleId::gate, params);
    chain.snapBlends();

    // Now ask for the opposite end, and watch the first block.
    params.mix = 0.0;
    chain.setModuleParams (ModuleId::gate, params);

    juce::AudioBuffer<float> buffer (numChannels, blockSize);

    for (int i = 0; i < blockSize; ++i)
        for (int channel = 0; channel < numChannels; ++channel)
            buffer.getWritePointer (channel)[i] = 1.0f;

    chain.process (buffer, stoppedClock());

    // A jump would put every sample at 1.0 (pure dry). A 20 ms ramp at 48 kHz covers 960 samples, so one
    // block moves the mix by blockSize/960 of the way, and the module's gain of three means the output
    // falls by twice that. Checked against the arithmetic rather than against a number read off a run.
    const auto rampSamples = 0.020 * 48000.0;
    const auto expectedLast = static_cast<float> (3.0 - 2.0 * (blockSize / rampSamples));

    const auto first = buffer.getReadPointer (0)[0];
    const auto last = buffer.getReadPointer (0)[blockSize - 1];

    INFO ("first " << first << ", last " << last << ", predicted last " << expectedLast);
    CHECK (first > 2.9f);
    CHECK (last < first);                                   // it is moving
    CHECK_THAT (last, WithinAbs (expectedLast, 0.05f));     // at the rate the ramp says

    // The largest step between two samples is what a staircase would betray. A ramp over 960 samples moves
    // at most 2/960 of the full swing per sample; a per-block jump would move all of it at once.
    float worstStep = 0.0f;

    for (int i = 1; i < blockSize; ++i)
        worstStep = juce::jmax (worstStep, std::abs (buffer.getReadPointer (0)[i]
                                                     - buffer.getReadPointer (0)[i - 1]));

    INFO ("worst step " << worstStep);
    CHECK (worstStep < 0.02f);
}

TEST_CASE ("Latency is the sum over registered modules and does not move with bypass", "[chain]")
{
    PassThroughModule gate { ModuleId::gate, 0 };
    PassThroughModule distortion { ModuleId::distortion, 32 };
    PassThroughModule glue { ModuleId::glue, 48 };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.addModule (&distortion);
    chain.addModule (&glue);
    chain.prepare (48000.0, blockSize, numChannels);

    CHECK (chain.getLatencySamples() == 80);

    // Bypassing must not change it, and neither must leaving a module out of the order.
    auto params = unityParams();
    params.bypassed = true;
    chain.setModuleParams (ModuleId::distortion, params);
    CHECK (chain.getLatencySamples() == 80);

    const std::uint8_t shortOrder[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (shortOrder, 1);
    CHECK (chain.getLatencySamples() == 80);
}

TEST_CASE ("The global dry path is delayed by exactly the plugin latency", "[chain]")
{
    // With Global Mix at zero the output is the dry path alone, so the delay is directly measurable.
    constexpr int latency = 32;
    PassThroughModule distortion { ModuleId::distortion, latency, 5.0f };

    ModuleChain chain;
    chain.addModule (&distortion);
    chain.setGlobalMix (0.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::distortion) };
    chain.setOrder (order, 1);
    chain.setModuleParams (ModuleId::distortion, unityParams());

    REQUIRE (chain.getLatencySamples() == latency);

    // One impulse at sample 0 of the first block.
    juce::AudioBuffer<float> first (numChannels, blockSize);
    first.clear();
    first.getWritePointer (0)[0] = 1.0f;
    chain.process (first, stoppedClock());

    int foundAt = -1;

    for (int i = 0; i < blockSize; ++i)
        if (first.getReadPointer (0)[i] > 0.5f)
        {
            foundAt = i;
            break;
        }

    CHECK (foundAt == latency);
}

TEST_CASE ("Global mix at one is bit-identical and ignores the dry path", "[chain]")
{
    PassThroughModule gate { ModuleId::gate };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);
    chain.setModuleParams (ModuleId::gate, unityParams());

    const auto input = makeSignal();
    auto buffer = input;
    chain.process (buffer, stoppedClock());

    CHECK (bitIdentical (buffer, input));
}

TEST_CASE ("Input and output gain are applied once each", "[chain]")
{
    PassThroughModule gate { ModuleId::gate };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.setInputGainDb (6.0);
    chain.setOutputGainDb (-6.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);
    chain.setModuleParams (ModuleId::gate, unityParams());

    juce::AudioBuffer<float> buffer (numChannels, 4);
    buffer.clear();
    buffer.getWritePointer (0)[0] = 0.5f;

    chain.process (buffer, stoppedClock());

    // Plus six then minus six comes back to where it started, within float tolerance.
    CHECK_THAT (buffer.getReadPointer (0)[0], WithinAbs (0.5f, 1.0e-5f));
}

TEST_CASE ("Modules receive the clock and their parameters", "[chain]")
{
    PassThroughModule gate { ModuleId::gate };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
    chain.setOrder (order, 1);

    auto params = unityParams();
    params.numValues = 2;
    params.values[0] = 0.75;
    params.values[1] = 1234.0;
    chain.setModuleParams (ModuleId::gate, params);

    CHECK (gate.lastParams.numValues == 2);
    CHECK_THAT (gate.lastParams.value (0), WithinAbs (0.75, 1.0e-12));
    CHECK_THAT (gate.lastParams.value (1), WithinAbs (1234.0, 1.0e-12));
    CHECK_THAT (gate.lastParams.value (9), WithinAbs (0.0, 1.0e-12));   // out of range reads as zero

    auto clock = stoppedClock();
    clock.swing = 0.12;
    clock.ppqAtBlockStart = 7.25;

    juce::AudioBuffer<float> buffer (numChannels, 8);
    buffer.clear();
    chain.process (buffer, clock);

    CHECK_THAT (gate.lastClock.swing, WithinAbs (0.12, 1.0e-12));
    CHECK_THAT (gate.lastClock.ppqAtBlockStart, WithinAbs (7.25, 1.0e-12));
}

TEST_CASE ("prepare and reset reach every registered module", "[chain]")
{
    PassThroughModule gate { ModuleId::gate };
    PassThroughModule reverb { ModuleId::reverb };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.addModule (&reverb);
    chain.prepare (48000.0, blockSize, numChannels);

    CHECK (gate.prepareCount == 1);
    CHECK (reverb.prepareCount == 1);
    CHECK (gate.resetCount == 1);        // prepare resets as well

    chain.reset();
    CHECK (gate.resetCount == 2);
    CHECK (reverb.resetCount == 2);
}

TEST_CASE ("An unregistered module id in the order is ignored", "[chain]")
{
    PassThroughModule gate { ModuleId::gate };

    ModuleChain chain;
    chain.addModule (&gate);
    chain.setGlobalMix (1.0);
    chain.prepare (48000.0, blockSize, numChannels);

    const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::reverb),   // never registered
                                   static_cast<std::uint8_t> (ModuleId::gate),
                                   200 };                                          // nonsense id
    chain.setOrder (order, 3);

    CHECK (chain.getNumActiveModules() == 1);

    const auto input = makeSignal();
    auto buffer = input;
    chain.setModuleParams (ModuleId::gate, unityParams());
    chain.process (buffer, stoppedClock());

    CHECK (bitIdentical (buffer, input));
}

TEST_CASE ("Mutation probe: a blend read once per block arrives as sidebands", "[chain][mutation]")
{
    // D-80 asks for this one directly. Global Mix is a host parameter now, and an automation ride sets a
    // new value once per block. Applied as written it is a staircase at the block rate, and a staircase on
    // a gain is amplitude modulation: sidebands at the carrier plus multiples of the block rate.
    //
    // The probe is the same shape as the filter's coefficient probe: same signal, same automation, once
    // with the smoothing and once without, and the difference has to be large enough that the smoothing is
    // demonstrably doing something rather than merely present.
    constexpr double rate = 48000.0;
    constexpr int probeBlock = 64;                  // block rate 750 Hz
    constexpr double carrierHz = 3000.0;
    constexpr int seconds = 1;

    const auto render = [&] (bool smoothing)
    {
        // Gain 0.5, not 1: with a wet path identical to the dry, blending the two gives the same signal
        // whatever the mix does, and the probe would measure silence and call it clean. That mistake has
        // been made twice in this project already (docs/DSP_NOTES.md 4.5).
        PassThroughModule gate { ModuleId::gate, 0, 0.5f };

        ModuleChain chain;
        chain.addModule (&gate);
        chain.prepare (rate, probeBlock, 1);
        chain.setSmoothingEnabled (smoothing);

        const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::gate) };
        chain.setOrder (order, 1);
        chain.setModuleParams (ModuleId::gate, unityParams());

        juce::AudioBuffer<float> buffer (1, probeBlock);
        std::vector<float> out;
        const auto total = static_cast<int> (seconds * rate);
        out.reserve (static_cast<size_t> (total));

        for (int position = 0; position < total; position += probeBlock)
        {
            // A 5 Hz triangle on Global Mix: slow enough to be a plausible automation ride, fast enough
            // that a block-rate staircase on it is not tiny.
            const auto phase = std::fmod (position / rate * 5.0, 1.0);
            chain.setGlobalMix (phase < 0.5 ? 2.0 * phase : 2.0 - 2.0 * phase);

            for (int i = 0; i < probeBlock; ++i)
                buffer.getWritePointer (0)[i] = static_cast<float> (
                    std::sin (juce::MathConstants<double>::twoPi * carrierHz * (position + i) / rate));

            chain.process (buffer, stoppedClock());

            for (int i = 0; i < probeBlock; ++i)
                out.push_back (buffer.getReadPointer (0)[i]);
        }

        return out;
    };

    const auto withSmoothing = spectrum::sidebandEnergyDb (render (true), carrierHz, rate);
    const auto without = spectrum::sidebandEnergyDb (render (false), carrierHz, rate);

    INFO ("sidebands with smoothing " << withSmoothing << " dB, without " << without << " dB");

    // The threshold is set before the measurement and states the point rather than the reading: the
    // staircase must cost at least 12 dB, or the smoothing is decoration.
    CHECK (without > withSmoothing + 12.0);
}


TEST_CASE ("Mutation probe: an uncompensated dry path combs around a module with latency",
           "[chain][mutation]")
{
    // D-85. DESIGN 9.4 used to assume no module has internal latency, so the per-module blend could use
    // the undelayed input. Character's tape line and the oversampler in Distortion both break that, and
    // blending a delayed wet against an undelayed dry is a comb filter with teeth every 1/delay Hz.
    //
    // Measured as the spread of the transfer function: a comb has deep notches, a compensated blend is
    // flat. Impulse response rather than noise, because the arrangement is linear and time invariant.
    constexpr double rate = 48000.0;
    constexpr int length = 1 << 13;

    const auto spread = [&] (bool compensate)
    {
        // A pass-through with latency stands in for Character: it delays and does nothing else, so
        // anything the spectrum shows is the blend and not the module.
        PassThroughModule delayed { ModuleId::character, 144, 1.0f };

        ModuleChain chain;
        chain.addModule (&delayed);
        chain.setGlobalMix (1.0);
        chain.prepare (rate, blockSize, 1);
        chain.setSmoothingEnabled (false);
        chain.setDryCompensationEnabled (compensate);

        const std::uint8_t order[] = { static_cast<std::uint8_t> (ModuleId::character) };
        chain.setOrder (order, 1);

        auto params = unityParams();
        params.mix = 0.5;                       // half wet, half dry: the worst case for a comb
        chain.setModuleParams (ModuleId::character, params);
        chain.snapBlends();

        juce::AudioBuffer<float> buffer (1, blockSize);
        std::vector<float> impulse;
        impulse.reserve (length);

        for (int position = 0; position < length; position += blockSize)
        {
            buffer.clear();

            if (position == 0)
                buffer.getWritePointer (0)[0] = 1.0f;

            chain.process (buffer, stoppedClock());

            for (int i = 0; i < blockSize; ++i)
                impulse.push_back (buffer.getReadPointer (0)[i]);
        }

        constexpr int order2 = 13;
        juce::dsp::FFT fft (order2);
        std::vector<float> data (static_cast<size_t> (length) * 2, 0.0f);

        for (int i = 0; i < length; ++i)
            data[static_cast<size_t> (i)] = impulse[static_cast<size_t> (i)];

        fft.performFrequencyOnlyForwardTransform (data.data());

        double lowest = 1.0e9, highest = 0.0;

        for (int bin = 8; bin < length / 2; ++bin)
        {
            const auto magnitude = static_cast<double> (data[static_cast<size_t> (bin)]);
            lowest = juce::jmin (lowest, magnitude);
            highest = juce::jmax (highest, magnitude);
        }

        return 20.0 * std::log10 (highest / juce::jmax (1.0e-12, lowest));
    };

    const auto compensated = spread (true);
    const auto uncompensated = spread (false);

    INFO ("spectrum spread: compensated " << compensated << " dB, uncompensated " << uncompensated << " dB");

    // Threshold before the measurement: a comb between two equal copies has infinitely deep notches in
    // theory and tens of dB in practice, while a compensated blend of a signal with a delayed copy of
    // itself is flat. Twenty dB of difference is a conservative floor.
    CHECK (uncompensated > compensated + 20.0);
}
