#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Light saturation, four flavours (docs/DSP_NOTES.md 8, D-84).

    Same skeleton for all of them: drive, curve, renormalise, tilt. What separates them is which harmonics
    they produce - symmetric curves give odd ones and read as tape, asymmetric ones give even ones and read
    as valve - and that difference is audible long before anything sounds distorted.

    Age is the high frequency loss only. Wow and flutter need a delay line, and a delay line inside a module
    with a mix breaks the assumption in DESIGN 9.4 that no module has internal latency (D-85). */
class CharacterModule final : public IEffectModule
{
public:
    enum class Type { tape = 0, tube = 1, softClip = 2, downsample = 3 };

    ModuleId getModuleId() const override { return ModuleId::character; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    /** Constant for a sample rate, and the same whatever the seed rolled: the tape delay line runs for
        every type and every Age, because a latency that changed with the recipe would change the plugin's
        reported latency with it (D-85). */
    int getLatencySamples() const override { return nominalDelaySamples; }

    /** Nominal delay of the tape line. The wow and flutter move the read point around this. */
    static constexpr double nominalDelaySeconds = 0.003;

    /** The curve for one type at a given drive gain, normalised so that full scale stays full scale.
        Static so the shape can be checked without running audio. */
    static double shape (Type type, double x, double driveGain) noexcept;

    /** Whether the curve is renormalised after the drive. Not renormalising is the obvious shortcut and
        makes drive a second volume control; the probe uses this to show the tests catch it. */
    void setRenormalise (bool enabled) noexcept { renormalise = enabled; }

private:
    /** Low and high shelf at 1 kHz with opposite signs. At zero it is the identity, exactly. */
    struct Tilt
    {
        enum class Kind { low, high };

        void set (Kind kind, double gainDb, double rate) noexcept;
        void reset() noexcept { x1 = x2 = y1 = y2 = 0.0; }
        double process (double x) noexcept;

        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        bool bypass = true;
    };

    /** Four poles at 5 kHz, as two cascaded Butterworth sections. Steep enough that a tone above the
        effective Nyquist of the hold does not survive to fold back down (D-46). */
    struct AntiAlias
    {
        void prepare (double rate) noexcept;

        /** State only. Assigning `{}` to the whole section would take the coefficients with it and turn
            the filter into a wire - which is exactly what it did until the alias test caught it. */
        void reset() noexcept
        {
            for (auto& s : sections)
                s.x1 = s.x2 = s.y1 = s.y2 = 0.0;
        }

        double process (double x) noexcept;

        struct Section
        {
            double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
            double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        };

        std::array<Section, 2> sections {};
    };

    struct ChannelState
    {
        Tilt lowShelf, highShelf;
        AntiAlias antiAlias;
        std::vector<float> tapeLine;
        int writePosition = 0;
        double ageState = 0.0;          ///< one pole for the high frequency loss
        double holdValue = 0.0;         ///< sample and hold for the downsample variant
        int holdCounter = 0;
    };

    std::array<ChannelState, 2> state {};

    double sampleRate = 44100.0;

    Type type = Type::tape;
    juce::SmoothedValue<double> driveDb { 0.0 };
    juce::SmoothedValue<double> toneDb { 0.0 };
    juce::SmoothedValue<double> age { 0.0 };

    int nominalDelaySamples = 0;
    int tapeLineLength = 0;

    double readTape (int channel, double delayInSamples) const noexcept;

    double appliedToneDb = 1.0e9;       ///< forces the first update
    double appliedAge = -1.0;
    bool renormalise = true;

    void updateCoefficients (double tone, double ageValue) noexcept;
};

} // namespace shufflefx
