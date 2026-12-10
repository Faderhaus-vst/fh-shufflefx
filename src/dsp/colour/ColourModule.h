#pragma once

#include "dsp/IEffectModule.h"
#include "dsp/colour/ColourStage.h"

namespace shufflefx
{

/** One colour module in the chain (D-142): Grain, Tone, Lo-Fi or Motion.

    A plain `IEffectModule` like every other: the chain orders it, blends it with its Mix, bypasses it and
    hands it resolved values. Inside, it plays the effect its Type names through a `ColourSlotProcessor`,
    brings the result back to the loudness it came in with (-12 / +6 dB over 1.5 s) and holds it under a
    soft ceiling, so a colour changes the sound and not the level (D-141). Glue's autogain and limiter still
    have the last word over the whole chain.

    The seed reaches it only for the runtime hash of the grain effects, like Noise (D-92). */
class ColourModule final : public IEffectModule
{
public:
    explicit ColourModule (ModuleId id) : moduleId (id) {}

    ModuleId getModuleId() const override { return moduleId; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;
    int getLatencySamples() const override { return 0; }

    /** The seed for the runtime hash. Message thread or with the configuration swapped in. */
    void setSeed (std::uint32_t seed) noexcept;

    ColourFx getEffect() const noexcept { return effect; }

private:
    void reconfigure() noexcept;

    ModuleId moduleId;
    ColourSlotProcessor processor;
    juce::AudioBuffer<float> scratch;

    ColourFx effect = colourFxFor (moduleId, 0);
    std::uint32_t seed = 0;
    int lfoShape = -1, lfoRate = -1, lfoPhase = -1;
    int root = 0;
    ColourScale scale = ColourScale::major;
    bool configured = false;

    double sr = 48000.0;
    double powerCoefficient = 0.0, gainCoefficient = 0.0;
    double inPower = 0.0, outPower = 0.0, matchGain = 1.0;
};

} // namespace shufflefx
