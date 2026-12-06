#pragma once

#include "dsp/IEffectModule.h"
#include "dsp/Shapes.h"

namespace shufflefx
{

/** Pan and width shaper (docs/DSP_NOTES.md 7).

    Two things that have nothing to do with each other share the module: width is a fixed stretch of the
    side signal, pan is a movement over the bar. Only the pan follows the shape.

    Width runs first and panning second, which is what a mono input hinges on: with `L == R` there is no
    side signal for width to stretch, and the pan is what turns the signal into stereo in the first place
    (D-83). The other order would stretch the freshly panned movement and quietly exceed the documented
    pan range. */
class SpaceModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::space; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    void setShape (shapes::Shape shape, double curve, double duty, int steps);
    void setTiming (double cycleInQuarters, double phaseOffset) noexcept;

    /** Equal power is the only correct setting; linear is here so the probe can show what it costs. */
    enum class PanLaw { equalPower, linear };

    void setPanLaw (PanLaw law) noexcept { panLaw = law; }

    /** Gains for one pan position in [-1, 1]. Exposed so the law can be checked without running audio. */
    struct PanGains { double left, right; };

    static PanGains gainsFor (double position, PanLaw law = PanLaw::equalPower) noexcept;

private:
    shapes::ShapeTable shapeTable;

    juce::SmoothedValue<double> width { 1.0 };
    juce::SmoothedValue<double> panAmount { 0.0 };

    double cycleInQuarters = 1.0;
    double phaseOffset = 0.0;

    PanLaw panLaw = PanLaw::equalPower;
};

} // namespace shufflefx
