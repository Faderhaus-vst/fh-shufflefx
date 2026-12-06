#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Tempo-synced delay with a Lagrange-interpolated line (docs/DSP_NOTES.md 3).

    The feedback path carries a DC blocker, a one-pole high pass, a one-pole low pass and a limit, in that
    order (D-67). The delay time follows the tempo on a slew-limited ramp so a tempo change sounds like
    tape rather than a click, but no slower than 15 percent per second (D-66). */
class DelayModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::delay; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** Interpolation order. Linear exists only so the mutation probe can measure the difference
        (docs/DSP_NOTES.md 3.5). */
    enum class Interpolation { lagrange3, linear };
    void setInterpolation (Interpolation mode) noexcept { interpolation = mode; }

    /** The DC blocker can be switched off for the same reason (D-67). */
    void setDcBlockerEnabled (bool enabled) noexcept { dcBlockerEnabled = enabled; }

    /** So can the lo cut. Its gain at DC is exactly zero, which means it masks whatever the DC blocker
        does; the probe has to be able to take it out of the loop to say anything (D-67). */
    void setLoCutEnabled (bool enabled) noexcept { loCutEnabled = enabled; }

    /** Delay time in quarter notes, from the note value the recipe rolled. */
    void setNoteLengthInQuarters (double quarters) noexcept;

    /** Current delay time in seconds, so a test can watch the ramp (D-66). */
    double getCurrentDelaySeconds() const noexcept { return currentDelaySamples / sampleRate; }

    /** Buffer length, and therefore the longest delay this module can produce (D-68). */
    static constexpr double bufferSeconds = 4.0;

    /** Largest relative change of the delay time per second (D-66). */
    static constexpr double maximumTimeChangePerSecond = 0.15;

    /** Beyond this the ramp would take too long, so the time is switched instead of pulled (D-66). */
    static constexpr double maximumRampSeconds = 2.0;

private:
    /** Coefficients and the time slew are updated on this grid, aligned to the song position. Sixteen
        samples is a third of a millisecond at 48 kHz, far below anything audible, and it keeps the two
        exp() calls off the per-sample path. */
    static constexpr int coefficientInterval = 16;

    // The current cell's coefficients, kept across blocks so a split cell keeps its values.
    double cellFeedback = 0.0, cellHighPass = 0.0, cellLowPass = 0.0;
    bool cellValid = false;

    double readSample (int channel, double delayInSamples) const noexcept;
    void updateDelayTime (double bpm, int numSamples) noexcept;

    struct FeedbackFilters
    {
        // DC blocker: y = x - x1 + R*y1, with R just below one.
        double dcX1 = 0.0, dcY1 = 0.0;
        double highPassState = 0.0;      // one pole high pass, the lo cut
        double lowPassState = 0.0;       // one pole low pass, the hi cut

        void reset() noexcept { dcX1 = dcY1 = highPassState = lowPassState = 0.0; }
    };

    std::array<std::vector<float>, 2> buffers {};
    std::array<FeedbackFilters, 2> filters {};

    int bufferLength = 0;
    int writePosition = 0;
    double sampleRate = 44100.0;
    int preparedChannels = 0;

    double noteLengthInQuarters = 0.5;
    double currentDelaySamples = 0.0;
    double targetDelaySamples = 0.0;
    bool delayTimeInitialised = false;

    juce::SmoothedValue<double> feedback { 0.0 };
    juce::SmoothedValue<double> loCutHz { 100.0 };
    juce::SmoothedValue<double> hiCutHz { 6000.0 };
    bool pingPong = false;

    Interpolation interpolation = Interpolation::lagrange3;
    bool dcBlockerEnabled = true;
    bool loCutEnabled = true;
};

} // namespace shufflefx
