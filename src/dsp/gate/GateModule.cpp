#include "dsp/gate/GateModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;
}

void GateModule::prepare (double sampleRate, int, int)
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 44100.0;

    depth.reset (rate, smoothingSeconds);
    depth.setCurrentAndTargetValue (depth.getTargetValue());
}

void GateModule::reset()
{
    // Nothing accumulates: the curve is a function of the song position, so there is no state to clear
    // beyond the smoothed depth, which must not jump on a reset either.
}

void GateModule::setParams (const ModuleParams& params)
{
    // Indices follow the gate's parameter table in Recipe.h: 2 is Depth.
    depth.setTargetValue (juce::jlimit (0.0, 1.0, params.value (2)));
}

void GateModule::setShape (shapes::Shape shape, double curve, double duty, int steps, double smooth)
{
    shapeTable.bake (shape, curve, duty, steps, smooth);
}

void GateModule::setTiming (double newCycleInQuarters, double newPhaseOffset) noexcept
{
    cycleInQuarters = newCycleInQuarters > 0.0 ? newCycleInQuarters : 1.0;
    phaseOffset = newPhaseOffset;
}

double GateModule::gainFor (double shapeValue, double depthValue, Axis axis) noexcept
{
    const auto s = juce::jlimit (0.0, 1.0, shapeValue);
    const auto d = juce::jlimit (0.0, 1.0, depthValue);

    if (axis == Axis::linear)
        return 1.0 - d * (1.0 - s);        // the wrong reading, kept for the mutation probe

    // Position on a dB scale: table value 1 is 0 dB, table value 0 is exactly -depth * 36 dB (D-20).
    return juce::Decibels::decibelsToGain ((s - 1.0) * d * depthRangeDb, -120.0);
}

void GateModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = wet.getNumChannels();

    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (gainMode == GainMode::perBlock)
    {
        // MUTATION path. One gain for the whole block is a staircase at the block rate, which on a gain is
        // amplitude modulation: sidebands at the carrier plus multiples of the block rate.
        const auto gain = static_cast<float> (
            gainFor (shapeTable.at (clock.cyclePhaseAt (0, cycleInQuarters, phaseOffset)),
                     depth.getCurrentValue(), axis));

        depth.skip (numSamples);

        for (int channel = 0; channel < numChannels; ++channel)
            juce::FloatVectorOperations::multiply (wet.getWritePointer (channel), gain, numSamples);

        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        // Phase per sample and from the song position, never from a counter: that is what makes a loop
        // jump land in the right place and a render match whatever block size the host chose.
        const auto phase = clock.cyclePhaseAt (i, cycleInQuarters, phaseOffset);
        const auto gain = static_cast<float> (gainFor (shapeTable.at (phase), depth.getNextValue(), axis));

        for (int channel = 0; channel < numChannels; ++channel)
            wet.getWritePointer (channel)[i] *= gain;
    }
}

} // namespace shufflefx
