#include "dsp/filter/FilterModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** Sweep depth in octaves at Sweep = 100 percent (DESIGN.md 5.2, D-29.1: 100 percent is three octaves). */
constexpr double octavesAtFullSweep = 3.0;
}

void FilterModule::prepare (double newSampleRate, int, int)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

    baseCutoff.reset (sampleRate, smoothingSeconds);
    resonance.reset (sampleRate, smoothingSeconds);
    sweepOctaves.reset (sampleRate, smoothingSeconds);

    baseCutoff.setCurrentAndTargetValue (baseCutoff.getTargetValue());
    resonance.setCurrentAndTargetValue (resonance.getTargetValue());
    sweepOctaves.setCurrentAndTargetValue (sweepOctaves.getTargetValue());

    reset();
}

void FilterModule::reset()
{
    // Both integrator states must go to zero, otherwise the first block after a shuffle clicks.
    for (auto& channel : state)
        channel = {};

    cellValid = false;
}

void FilterModule::setParams (const ModuleParams& params)
{
    // Indices follow the filter's parameter table in Recipe.h: 1 cutoff, 2 resonance, 3 sweep.
    baseCutoff.setTargetValue (juce::jmax (1.0, params.value (1)));
    resonance.setTargetValue (juce::jlimit (0.5, 20.0, params.value (2)));

    // Sweep is a fraction of the full depth; DESIGN.md 5.2 puts 100 percent at three octaves.
    sweepOctaves.setTargetValue (juce::jlimit (0.0, octavesAtFullSweep,
                                               params.value (3) * octavesAtFullSweep));

    setBandPassBlend (params.value (filterBlendIndex));
}

void FilterModule::setTypeAndAmount (int newFilterType, double newAmount) noexcept
{
    filterType = newFilterType;
    amount = juce::jlimit (0.0, 1.0, newAmount);
}

void FilterModule::setBandPassBlend (double blend) noexcept
{
    bandPassBlend = juce::jlimit (0.0, 1.0, blend);
}

void FilterModule::setShape (shapes::Shape shape, double curve, double duty, int steps)
{
    shapeTable.bake (shape, curve, duty, steps);
}

void FilterModule::setSweepTiming (double newCycleInQuarters, double newPhaseOffset) noexcept
{
    cycleInQuarters = newCycleInQuarters > 0.0 ? newCycleInQuarters : 1.0;
    phaseOffset = newPhaseOffset;
}

void FilterModule::setCoefficientInterval (int samples) noexcept
{
    coefficientInterval = juce::jmax (1, samples);
}

FilterModule::Coefficients FilterModule::coefficientsFor (double cutoffHz, double k, double rate) noexcept
{
    Coefficients c;

    // tan runs to infinity as the cutoff approaches Nyquist, so the clamp has to happen before this.
    c.g = std::tan (juce::MathConstants<double>::pi * cutoffHz / rate);
    c.a1 = 1.0 / (1.0 + c.g * (c.g + k));
    c.a2 = c.g * c.a1;
    c.a3 = c.g * c.a2;

    return c;
}

double FilterModule::modulatedCutoff (double shapeValue) const noexcept
{
    const auto depth = sweepOctaves.getCurrentValue();

    // Symmetric around the rolled cutoff with half the depth on each side, so the rolled value stays the
    // geometric centre and the intensity formula in D-51 still holds (D-29.1, D-64).
    const auto offset = depth > 0.0 ? (shapeValue * 2.0 - 1.0) * depth * 0.5 : 0.0;
    const auto cutoff = baseCutoff.getCurrentValue() * std::exp2 (offset);

    // Clamped after the modulation, never before: clamping the base would move the whole sweep range with
    // the sample rate (D-65).
    return juce::jlimit (minimumCutoffHz, maximumCutoffHz (sampleRate), cutoff);
}

void FilterModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), static_cast<int> (state.size()));

    if (numSamples <= 0 || numChannels <= 0)
        return;

    const auto sweeping = sweepOctaves.getTargetValue() > 0.0 || sweepOctaves.isSmoothing();

    // The coefficient grid hangs on the song position, and a cell that a block boundary cuts in half keeps
    // the coefficients the first half was using. Recomputing on the second half would reintroduce exactly
    // the block-size dependence the grid exists to remove (dsp/Clock.h, docs/DSP_NOTES.md 2.6).
    for (int i = 0; i < numSamples;)
    {
        const auto cell = gridCellAt (clock.sampleIndexAt (i), coefficientInterval, numSamples - i);

        if (cell.isCellStart || ! cellValid)
        {
            // One Q for the whole cell, shared by the state update and the output weights. Without that
            // the reconstruction at Amount 0 would not be exact.
            const auto q = juce::jmax (0.5, resonance.getCurrentValue());
            cellK = 1.0 / q;
            cellMix = RecipeApplier::filterOutputMix (filterType, q, amount, bandPassBlend);

            // Measured from the start of the cell, which may lie before this block when a cell was split.
            const auto shapeAt = [&] (int offset)
            {
                return sweeping
                         ? static_cast<double> (shapeTable.at (clock.cyclePhaseAt (i - cell.offset + offset,
                                                                                   cycleInQuarters, phaseOffset)))
                         : 0.5;
            };

            cellGStart = coefficientsFor (modulatedCutoff (shapeAt (0)), cellK, sampleRate).g;

            // Advance the smoothed values once per cell rather than per sample or per block.
            baseCutoff.skip (coefficientInterval);
            resonance.skip (coefficientInterval);
            sweepOctaves.skip (coefficientInterval);

            cellGEnd = coefficientsFor (modulatedCutoff (shapeAt (coefficientInterval)), cellK, sampleRate).g;
            cellValid = true;
        }

        const auto steps = cell.length;
        const auto k = cellK;
        const auto mix = cellMix;

        for (int n = 0; n < steps; ++n)
        {
            // Interpolating g across the cell removes the staircase. What remains is a small frequency
            // error, because g runs piecewise linear instead of exactly tan.
            const auto t = static_cast<double> (cell.offset + n) / coefficientInterval;
            const auto g = coefficientMode == CoefficientMode::interpolate
                             ? cellGStart + (cellGEnd - cellGStart) * t
                             : cellGStart;
            const auto a1 = 1.0 / (1.0 + g * (g + k));
            const auto a2 = g * a1;
            const auto a3 = g * a2;

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto& s = state[static_cast<size_t> (channel)];
                auto* data = wet.getWritePointer (channel);

                const auto v0 = static_cast<double> (data[i + n]);
                const auto v3 = v0 - s.ic2;
                const auto v1 = a1 * s.ic1 + a2 * v3;
                const auto v2 = s.ic2 + a2 * s.ic1 + a3 * v3;

                s.ic1 = 2.0 * v1 - s.ic1;
                s.ic2 = 2.0 * v2 - s.ic2;

                const auto lowPass = v2;
                const auto bandPass = v1;
                const auto highPass = v0 - k * v1 - v2;

                // hp + k*bp + lp == v0 exactly, which is why weights (1, k, 1) give back the input (D-62).
                data[i + n] = static_cast<float> (mix.highPass * highPass
                                                + mix.bandPass * bandPass
                                                + mix.lowPass * lowPass);
            }
        }

        i += steps;
    }
}

} // namespace shufflefx
