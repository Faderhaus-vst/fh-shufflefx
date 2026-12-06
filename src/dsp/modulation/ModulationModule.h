#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Chorus, flanger and phaser (docs/DSP_NOTES.md 9).

    Chorus and flanger are the same method at two scales - a modulated delay mixed with the original - and
    the phaser is a different one: allpass stages whose corner moves, with the notches appearing only when
    the result meets the dry signal.

    The delay here is the effect, not latency. A flanger *is* a comb filter between a delayed and an
    undelayed copy, so this module reports no latency and must not (D-85 explains why the same delay would
    be a defect in Character). */
class ModulationModule final : public IEffectModule
{
public:
    enum class Type { chorus = 0, phaser = 1, flanger = 2 };

    ModuleId getModuleId() const override { return ModuleId::modulation; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** Cycle length in quarter notes for the synced rate; ignored when the recipe rolled a free rate. */
    void setSyncedCycleInQuarters (double quarters) noexcept;

    /** Cubic is the only correct setting; linear is here so the probe can measure what it costs. */
    enum class Interpolation { cubic, linear };

    void setInterpolation (Interpolation mode) noexcept { interpolation = mode; }

    static constexpr int maxVoices = 3;
    static constexpr int maxStages = 8;

private:
    double readDelayed (int channel, double delayInSamples) const noexcept;
    double lfoAt (int channel, std::int64_t sampleIndex, double ppq) const noexcept;

    struct Allpass
    {
        double state = 0.0;

        double process (double x, double coefficient) noexcept
        {
            const auto y = -coefficient * x + state;
            state = x + coefficient * y;
            return y;
        }
    };

    struct ChannelState
    {
        std::vector<float> line;
        int writePosition = 0;
        std::array<Allpass, maxStages> allpasses {};
        double feedbackState = 0.0;
        double dcX1 = 0.0, dcY1 = 0.0;
    };

    std::array<ChannelState, 2> state {};

    double sampleRate = 44100.0;
    int lineLength = 0;

    Type type = Type::chorus;
    int voices = 2;
    int stages = 4;
    bool synced = true;
    double syncedCycleInQuarters = 4.0;

    juce::SmoothedValue<double> freeRateHz { 0.5 };
    juce::SmoothedValue<double> depth { 0.0 };
    juce::SmoothedValue<double> feedback { 0.0 };
    juce::SmoothedValue<double> spread { 0.0 };

    Interpolation interpolation = Interpolation::cubic;
public:
    /** The curve on this module's own parameter (D-127, DSP_NOTES 17). Public because the engine
        configures it and a test drives it; the module only reads it. */
    ModuleShaper shaper;
};

} // namespace shufflefx
