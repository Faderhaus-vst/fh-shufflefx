#pragma once

#include "dsp/IEffectModule.h"

#include <vector>

namespace shufflefx
{

/** Static pitch shifting by a delay line crossfade (docs/DSP_NOTES.md 16, D-121).

    **The shifter, and below it the module.** This class is the audio, with no knowledge of the chain: it
    is what the measurements in DSP_NOTES 16 drive directly, which is why they can vary the grain and the
    overlap without a Recipe in sight. `PitchModule` at the bottom of this header is what the chain sees.

    Two read pointers run through a ring buffer at a rate `r = 2^((semitones + cents/100) / 12)`, offset by
    half a grain, crossfaded with an equal-power window over the grain phase. Whichever pointer is in the
    middle of its grain is the one the window lets through.

    **Not a phase vocoder, and that was a decision rather than an omission** (D-121). A vocoder is cleaner
    on sustained material and fails on three counts here at once: it smears transients by construction, it
    costs 42.7 ms of latency that this plugin would report constantly, and D-21 runs two complete chains so
    it would run twice. What this method costs instead is a periodic flutter at the grain rate - the sound
    of the classic harmonisers, a colour rather than a defect.

    **Reported latency is zero.** The wet path is delayed by nought to one grain in a sawtooth, which no
    fixed number can compensate because there is none. It is the effect rather than latency, the same
    reading as the modulation's delay (DSP_NOTES 9.3): a shifter whose read pointer does not travel shifts
    nothing. It does not comb against the dry path because the wet sits at a different pitch - except at
    zero semitones with a small detune, where the beating is the point. */
class PitchShifter
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();

    /** Semitones and cents, as the recipe holds them. */
    void setShift (double semitones, double cents) noexcept;

    /** The same, read from resolved module parameters in the order `pitchParams` declares them. The one
        line the applier will need once `ModuleId::pitch` exists; here so that the wiring is a call and not
        a decision about which index means what. */
    void setFromParams (const ModuleParams& params) noexcept;

    /** In place, wet only - the chain does the dry/wet blending as it does for every module. */
    void process (juce::AudioBuffer<float>& wet);

    int getLatencySamples() const noexcept { return 0; }

    /** 40 ms. The grain is also how far the wet path lags behind, and 60 ms of lag is felt on rhythmic
        material even though it is never reported as latency. The flutter barely notices the difference -
        10.82 dB against 10.84 - so the shorter grain costs nothing and buys 20 ms back (D-121). */
    static constexpr double grainSeconds = 0.040;

    /** How much of a sweep the two taps overlap.

        **Half means both are audible almost all the time**, which is what makes a fifth sound like a
        harmoniser - and what makes a small detune sound like a flanger, because two taps a fraction apart
        at almost the same pitch comb against each other. A narrow overlap hands over briefly at the wrap
        instead: no comb for most of the sweep, at the price of a hand-over that is heard once the sweeps
        come often enough.

        Which one is right was supposed to depend on the interval, with the crossing measured rather than
        picked. **It does not: the narrow overlap wins at every interval the module can produce**, from a
        tenth of a semitone to seven, by two to three tenths of a decibel of envelope spread on a harmonic
        tone. The wide overlap never wins, so there is no threshold and no switch - and with no switch
        there is nothing for the hand-over between one scheme and the other to click at (D-121).

        `wideOverlap` stays reachable: it is what the mutation probe uses to show what the choice bought,
        and it is what the listening test would compare against. */
    static constexpr double wideOverlap = 0.5;
    static constexpr double narrowOverlap = 0.1;

    /** Forces an overlap for a measurement; zero means "follow the interval". */
    void setOverlap (double value) noexcept { forcedOverlap = value; }

    /** Overrides the grain for a measurement. The length is a compromise and the numbers behind it belong
        in a test rather than in a comment, so the test has to be able to vary it. */
    void setGrainSeconds (double seconds) noexcept { grain = seconds; }

    /** The overlap actually in use, so a test can see which side of the threshold it landed on. */
    double getOverlap() const noexcept { return overlapFor (rate); }

    /** The rate a shift asks for. Public because it is the one piece of arithmetic here that a test can
        check without running audio, and a sign error in it is the likeliest mistake in the module. */
    static double rateFor (double semitones, double cents) noexcept;

    /** How far the wet path currently lags the input, in samples. Not a
        latency and never reported as one; exposed so the measurement in DSP_NOTES 16.4 is a measurement
        and not an assertion. */
    double getCurrentDelaySamples() const noexcept;

    /** Linear crossfade instead of equal power. The wrong answer, kept for the mutation probe: two
        uncorrelated grains summed linearly are 3 dB down in the middle of the fade. */
    enum class Fade { equalPower, linear };

    void setFade (Fade law) noexcept { fade = law; }

private:
    double readAt (int channel, double position) const noexcept;

    /** How far behind the writer a tap sits at this point in its sweep, in samples. */
    double lagAt (double phase) const noexcept;

    /** How much of a sweep one output sample covers. Proportional to the shift: a tap is reset once it has
        drifted a grain, and it drifts at |1 - rate| per sample. */
    double sweepRate() const noexcept;

    std::vector<std::vector<float>> buffers;

    /** Position in the sweep, 0 to 1, shared by both channels so the two do not drift apart into a stereo
        width the module has no business creating - that is what Space is for (DSP_NOTES 16.6). */
    double grainPhase = 0.0;

    double rate = 1.0;
    double targetRate = 1.0;
    double rateSmoothing = 0.0;

    double grain = grainSeconds;
    double forcedOverlap = 0.0;

    double overlapFor (double currentRate) const noexcept;
    int grainLength = 0;
    int bufferLength = 0;
    int writePosition = 0;
    int preparedChannels = 0;

    Fade fade = Fade::equalPower;

    JUCE_LEAK_DETECTOR (PitchShifter)
};

/** `PitchShifter` as the chain sees it (DESIGN.md 5.1).

    It carries nothing of its own. The separation is the same one the measurements need: the shifter can be
    handed a grain length and an overlap by a test, while the module can only be handed resolved parameters
    - so nothing a test does to the shifter can be mistaken for something the plugin does. */
class PitchModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::pitch; }

    void prepare (double sampleRate, int, int numChannels) override { shifter.prepare (sampleRate, numChannels); }
    void reset() override                                          { shifter.reset(); }
    void setParams (const ModuleParams& params) override           { shifter.setFromParams (params); }
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override { shifter.process (wet); }

    /** Zero, and the reason is in `PitchShifter`: the lag is a sawtooth between nought and one grain, and
        no fixed number compensates it. */
    int getLatencySamples() const override { return shifter.getLatencySamples(); }

    /** Test access, for the same reason `ShuffleEngine` exposes Glue and Distortion: a measurement that
        rebuilt the module would measure something else (CLAUDE.md 1.3). */
    PitchShifter& getShifter() noexcept { return shifter; }

private:
    PitchShifter shifter;

    JUCE_LEAK_DETECTOR (PitchModule)
};

} // namespace shufflefx
