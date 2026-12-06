#pragma once

#include "dsp/IEffectModule.h"
#include "dsp/Shapes.h"

namespace shufflefx
{

/** Volume shaper on the dB axis (docs/DSP_NOTES.md 6).

    Not a dynamic gate: there is no envelope follower and no threshold. The curve hangs on the song
    position, which is what makes it reproducible, and the shape library decides whether it reads as a
    sidechain pump, a stutter block or an offbeat pattern.

    The table value `s` is a position on a dB scale, not a linear gain: `dB = (s - 1) * depth * 36`
    (DESIGN.md 5.2, D-20). Reading it linearly is the obvious mistake and the one the tests aim at - half
    way between open and closed sits near -6 dB for the ear, not at a linear 0.5. */
class GateModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::gate; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** Shape plus its variation, and the smoothing that rounds its corners (D-81). Baking is arithmetic
        into a fixed array, so this is allowed where a configuration is applied. */
    void setShape (shapes::Shape shape, double curve, double duty, int steps, double smooth);

    /** Cycle length in quarter notes and the phase offset, both from the recipe. */
    void setTiming (double cycleInQuarters, double phaseOffset) noexcept;

    /** Whether the gain is computed per sample or once per block. Per sample is the only correct setting;
        the switch exists so the mutation probe can measure what the staircase costs (CLAUDE.md 1.3). */
    enum class GainMode { perSample, perBlock };

    void setGainMode (GainMode mode) noexcept { gainMode = mode; }

    /** Whether the table value is read on the dB axis or as a linear gain. The linear reading is wrong and
        is here only so the probe can show that the tests catch it. */
    enum class Axis { decibels, linear };

    void setAxis (Axis newAxis) noexcept { axis = newAxis; }

    /** Full depth in dB at table value zero (DESIGN.md 5.2). */
    static constexpr double depthRangeDb = 36.0;

    /** Gain for one table value, exposed so a test can check the curve without running audio. */
    static double gainFor (double shapeValue, double depth, Axis axis = Axis::decibels) noexcept;

private:
    shapes::ShapeTable shapeTable;

    juce::SmoothedValue<double> depth { 0.0 };

    double cycleInQuarters = 1.0;
    double phaseOffset = 0.0;

    GainMode gainMode = GainMode::perSample;
    Axis axis = Axis::decibels;
};

} // namespace shufflefx
