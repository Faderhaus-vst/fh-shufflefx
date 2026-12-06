#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <juce_dsp/juce_dsp.h>
#include <memory>

namespace shufflefx
{

/** Aggressive distortion, inside a 4x oversampler (docs/DSP_NOTES.md 10, D-89).

    The five types differ in the *kind* of harmonics they make, not in how much: a corner, a fold, a soft
    limit, a quantisation, and a multiplication by a foreign tone.

    The oversampler runs always - bypassed, and even when the recipe leaves the module out - because the
    reported plugin latency must not move with the seed (D-44, CLAUDE.md Latenz). Bypassed, the curve is the
    identity and only the two FIR filters remain, which is why DESIGN 14 asks for -120 dBFS here instead of
    bit equality. */
class DistortionModule final : public IEffectModule
{
public:
    enum class Type { hardClip = 0, foldback = 1, waveshaper = 2, bitcrush = 3, ringMod = 4 };

    ModuleId getModuleId() const override { return ModuleId::distortion; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return latencySamples; }

    /** The oversampler's true latency, which is 59.5 samples for the two stage FIR - half a sample more
        than anything can report. The rounding is bounded and harmless (docs/DSP_NOTES.md 10.2), but a test
        that compares against the *integer* is measuring the rounding and not the filters. */
    double getExactLatency() const noexcept { return exactLatency; }

    /** Bypassed the curve is the identity, but the oversampler still runs, so the latency does not move. */
    void setBypassed (bool shouldBypass) noexcept { bypassed = shouldBypass; }

    /** Only for the mutation probe: without it the aliasing this module exists to avoid is audible. */
    void setOversamplingEnabled (bool enabled) noexcept { oversamplingEnabled = enabled; }

    /** The memoryless curves, so their shape can be checked without running audio. Bitcrush and RingMod
        are not here: one has memory, the other is not a curve. */
    static double shape (Type type, double x, double driveGain) noexcept;

    static constexpr int oversamplingFactor = 4;

private:
    struct ChannelState
    {
        double holdValue = 0.0;
        int holdCounter = 0;

        /** The tilt's one pole, running in the oversampled clock (docs/DSP_NOTES.md 10.6). */
        double toneLow = 0.0;
    };

    /** The tilt around 800 Hz, applied before or after the curve as the recipe says. Returns the input
        unchanged at tone zero, to the bit - the middle of the range is the common value and a module that
        does something there has no neutral position. */
    double applyTone (double x, ChannelState& s, double toneValue) noexcept;

    std::array<ChannelState, 2> state {};
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;

    double sampleRate = 44100.0;
    int latencySamples = 0;
    double exactLatency = 0.0;
    int preparedChannels = 2;

    Type type = Type::hardClip;
    bool bypassed = false;

    /** Whether the tilt sits before or after the curve (DESIGN.md 5.2, 50/50 by the seed). Pre decides
        *what* gets distorted, post decides what survives it - two different effects, not one placement
        detail (docs/DSP_NOTES.md 10.6). */
    bool tonePost = false;

    /** One-pole coefficient for 800 Hz at the oversampled rate, from prepare. */
    double toneCoefficient = 0.0;
    bool oversamplingEnabled = true;

    static constexpr double toneHingeHz = 800.0;

    juce::SmoothedValue<double> toneDb { 0.0 };
    juce::SmoothedValue<double> driveDb { 0.0 };
    juce::SmoothedValue<double> ringFrequency { 100.0 };

    int bits = 12;
    int decimation = 2;
public:
    /** The curve on this module's own parameter (D-127, DSP_NOTES 17). Public because the engine
        configures it and a test drives it; the module only reads it. */
    ModuleShaper shaper;
};

} // namespace shufflefx
