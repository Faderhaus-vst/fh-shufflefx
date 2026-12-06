#pragma once

#include "dsp/IEffectModule.h"
#include "dsp/RecipeApplier.h"
#include "dsp/Shapes.h"

#include <array>

namespace shufflefx
{

/** State variable filter, topology preserving, 12 dB per octave (docs/DSP_NOTES.md 2).

    Two integrator states per channel. The three outputs are produced together and recombined with weights,
    which is what lets Amount reach exact neutrality even for a band-pass: for `k = 1/Q` the identity
    `hp + k·bp + lp = x` holds sample by sample, so weights `(1, k, 1)` reconstruct the input from the
    filter's own state (D-62).

    The modulated cutoff is read per sample; `g = tan(pi·fc/fs)` is recomputed every 16 samples and
    interpolated in between. At block rate a 1/16 sweep would get one coefficient change per cycle
    (D-65). */
class FilterModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::filter; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** Filter type and Amount. The output weights are computed inside, from the filter's own current Q,
        because the reconstruction `hp + k·bp + lp = x` is only exact when the weights and the state update
        share the same `k` (D-62). */
    void setTypeAndAmount (int filterType, double amount) noexcept;

    /** The band-pass blend as the applier resolved it, that is with Amount already folded in (D-73).
        Ignored by the other two types. */
    void setBandPassBlend (double blend) noexcept;

    /** Shape for the sweep, plus its variation. */
    void setShape (shapes::Shape shape, double curve, double duty, int steps);

    /** Cycle length in quarter notes and the phase offset, from the rate parameter. */
    void setSweepTiming (double cycleInQuarters, double phaseOffset) noexcept;

    /** How often the coefficients are recomputed. Exposed so the mutation probe can set it to a whole
        block and prove the tests notice (CLAUDE.md 1.3). */
    void setCoefficientInterval (int samples) noexcept;

    static constexpr int defaultCoefficientInterval = 16;

    /** Whether the coefficient is interpolated across a segment or held for it. Holding is what a naive
        implementation does; it exists here only so the mutation probe can measure the difference. */
    enum class CoefficientMode { interpolate, hold };

    void setCoefficientMode (CoefficientMode mode) noexcept { coefficientMode = mode; }

    /** Lowest and highest cutoff the filter will ever run at, clamped after modulation (D-65). */
    static constexpr double minimumCutoffHz = 20.0;
    static double maximumCutoffHz (double sampleRate) noexcept { return 0.45 * sampleRate; }

private:
    struct Coefficients { double g = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0; };

    static Coefficients coefficientsFor (double cutoffHz, double k, double sampleRate) noexcept;
    double modulatedCutoff (double basePhase) const noexcept;

    struct ChannelState { double ic1 = 0.0, ic2 = 0.0; };

    std::array<ChannelState, 2> state {};

    double sampleRate = 44100.0;
    int coefficientInterval = defaultCoefficientInterval;
    CoefficientMode coefficientMode = CoefficientMode::interpolate;

    // Target values, smoothed over the usual 20 ms.
    juce::SmoothedValue<double> baseCutoff { 1000.0 };
    juce::SmoothedValue<double> resonance { 0.707 };
    juce::SmoothedValue<double> sweepOctaves { 0.0 };

    shapes::ShapeTable shapeTable;

    double cycleInQuarters = 1.0;
    double phaseOffset = 0.0;

    int filterType = 0;
    double amount = 1.0;
    double bandPassBlend = 1.0;

    // The current coefficient cell, kept across blocks so that a cell split by a block boundary keeps its
    // values (dsp/Clock.h GridCell).
    double cellGStart = 0.0, cellGEnd = 0.0, cellK = 1.0;
    RecipeApplier::FilterOutputMix cellMix { 0.0, 0.0, 1.0 };
    bool cellValid = false;
};

} // namespace shufflefx
