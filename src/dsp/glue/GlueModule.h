#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Width, autogain and limiter, always on and always last (docs/DSP_NOTES.md 4).

    The order inside is fixed: width, then autogain, then limiter (D-69). Width after the limiter could
    push the peak back over the ceiling, and autogain after it would measure an already limited signal. */
class GlueModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::glue; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void setDryReference (const juce::AudioBuffer<float>& dry, int numSamples) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    /** The lookahead, and the only latency this module has (DESIGN.md 11.2). */
    int getLatencySamples() const override { return lookaheadSamples; }

    /** Stereo width, 0 to 200 percent. A performance control, not part of the seed (D-08). */
    void setWidthPercent (double percent) noexcept;

    /** Autogain smoothing can be switched off so the mutation probe can measure the pumping it prevents
        (docs/DSP_NOTES.md 4.5). */
    void setAutogainSmoothingEnabled (bool enabled) noexcept { autogainSmoothing = enabled; }

    /** K weighting can be switched off, so the effect of adding it is measurable rather than asserted
        (D-70). */
    void setKWeightingEnabled (bool enabled) noexcept { kWeighting = enabled; }

    /** How the sliding minimum over the lookahead window is found. `deque` is what ships; `linearScan` is
        the plain definition it was measured against - and was what ran until the per-sample interleave in
        D-88 made its cost matter. Both must produce the same samples bit for bit. */
    enum class WindowMinimum { deque, linearScan };

    void setWindowMinimumMethod (WindowMinimum method) noexcept { windowMethod = method; }

    /** Bypasses the limiter stage, for bisecting where a level loss comes from. */
    void setLimiterEnabled (bool enabled) noexcept { limiterEnabled = enabled; }

    /** Whether the autogain folds the limiter's reported reduction into its target (D-88, option 4).

        Without it the autogain aims at a level the limiter then takes part of back, so the output sits
        below the target wherever the ceiling is reached. With it the target is raised by however much the
        limiter is taking on average.

        **The reported quantity is deliberately slow** - the same 400 ms window as the loudness measure -
        because the point of option 4 over option 3 was one more piece of information rather than a loop
        with two interlocking time constants (D-88). A per-sample report would be that loop. */
    void setLimiterCompensationEnabled (bool enabled) noexcept { limiterCompensation = enabled; }

    /** How much the limiter is taking on average, in dB, at or below zero. */
    double getLimiterReductionDb() const noexcept
    {
        return juce::Decibels::gainToDecibels (limiterReductionAverage, -60.0);
    }

    /** Current autogain correction in dB, so a test can watch it and count how often it saturates. */
    double getAutogainDb() const noexcept { return juce::Decibels::gainToDecibels (autogainGain, -60.0); }

    /** What the autogain would need, before the +6/-9 dB clamp (D-18, D-108).

        The difference between this and `getAutogainDb` is the part of the job the autogain is not allowed
        to do. It exists because the 1.5 dB acceptance was never meant to cover a recipe whose demand
        exceeds the range - that was the intent behind the old "sits against a limit" exemption, which
        approximated it by watching how close the *applied* gain came to the ceiling and was too coarse: a
        recipe asking for 8 dB and getting 6 sits at 5.8, not at 5.999.

        Smoothed the same way as the applied gain so the two are comparable, and bounded at +-24 dB so a
        near-silent block cannot make it meaningless. */
    double getRequiredGainDb() const noexcept { return juce::Decibels::gainToDecibels (requiredGain, -60.0); }

    /** The demand at the last sample, before any smoothing at all (D-108, D-109).

        `getRequiredGainDb` is the demand after the same slow rise and quick fall the applied gain has, so
        it says where the autogain is trying to go. This one says where the *signal* is asking it to go from
        one sample to the next, and that is what a criterion about the signal's own movement has to read. */
    double getInstantDemandDb() const noexcept { return juce::Decibels::gainToDecibels (instantDemand, -60.0); }

    /** How often the hard safety clamp after the limiter has engaged since the last reset. It should stay
        at zero; anything else means the smoothed control signal overshot. */
    int getSafetyClampCount() const noexcept { return safetyClampCount; }

    /** Largest amount by which the smoothed control signal overshot the ceiling, as a fraction of it. A
        value around 1e-7 is float rounding; anything larger is a real overshoot. */
    double getMaxOvershoot() const noexcept { return maxOvershoot; }

    static constexpr double ceilingDb = -0.3;
    static constexpr double lookaheadMs = 1.0;
    static constexpr double maximumBoostDb = 6.0;     ///< D-18, asymmetric on purpose
    static constexpr double maximumCutDb = -9.0;
    static constexpr double rmsWindowSeconds = 0.4;
    static constexpr double boostSmoothingSeconds = 2.0;
    static constexpr double cutSmoothingSeconds = 0.25;

private:
    /** The three stages, one sample at a time.

        Interleaved rather than run as three passes over the block, and that is a correctness requirement
        rather than a style: the autogain reads what the limiter reported, and with three passes the report
        it read was the one left behind at the *end of the previous block*. Where the block boundary sat
        then decided the output, which is exactly what may not happen (CLAUDE.md, Determinismus; same class
        as D-77). One sample at a time makes the coupling one sample, whatever the host asks for.

        They take the channel pointers rather than the buffer: fetching those from the buffer at every
        sample cost more than twice the module's whole running time, and a correctness fix does not get to
        be paid for twice. */
    void widthSample (float* const* data, int i, int numChannels) noexcept;
    void autogainSample (float* const* data, int i, int numChannels) noexcept;
    void limiterSample (float* const* data, int i, int numChannels) noexcept;

    double sampleRate = 44100.0;

    /** Derived from the sample rate in prepare, because the per-sample loop would otherwise ask for four
        exponentials at every sample. */
    double boostCoefficient = 0.0, cutCoefficient = 0.0;
    double maximumBoostGain = 1.0, maximumCutGain = 1.0, ceilingLinear = 1.0;

    int preparedChannels = 0;
    int lookaheadSamples = 0;
    int preparedBlockSize = 1;

    juce::SmoothedValue<double> width { 1.0 };

    /** One biquad section, used for the two K weighting stages. */
    struct Biquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;

        void reset() noexcept { x1 = x2 = y1 = y2 = 0.0; }

        double process (double x) noexcept
        {
            const auto y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }

        void setHighShelf (double frequency, double q, double gainDb, double rate) noexcept;
        void setHighPass (double frequency, double q, double rate) noexcept;
    };

    /** The two K weighting stages of ITU-R BS.1770, one pair per channel and path. */
    struct KWeighting
    {
        Biquad shelf, highPass;

        void prepare (double rate) noexcept;
        void reset() noexcept { shelf.reset(); highPass.reset(); }
        double process (double x) noexcept { return highPass.process (shelf.process (x)); }
    };

    std::array<KWeighting, 2> dryWeighting {}, wetWeighting {};
    bool kWeighting = true;
    bool limiterEnabled = true;

    // Running mean square of dry and wet over the 400 ms window.
    double dryMeanSquare = 0.0, wetMeanSquare = 0.0;
    double rmsCoefficient = 0.0;

    /** The dry mean square at each sample of the current block.

        The chain hands the dry signal over once per block, before the wet is processed, while the wet mean
        square advances per sample. Keeping only the running dry value meant the autogain compared sample i
        of the wet against the dry at the *end* of the block - a misalignment of up to one block, which made
        the result depend on the host's block size (D-77). Sized in prepare, never resized in process. */
    std::vector<double> dryMeanSquareAt;
    double autogainGain = 1.0;
    double requiredGain = 1.0;
    double instantDemand = 1.0;
    bool autogainSmoothing = true;

    // Lookahead line and the sliding minimum of the required gain.
    std::array<std::vector<float>, 2> lookahead {};
    std::vector<double> gainHistory;

    /** A monotonic deque over the lookahead window: the indices whose required gain could still be the
        minimum, oldest first, with their values kept alongside so the ring behind them never has to be
        read back. Amortised one step per sample instead of a scan over the whole window.

        It was declared here from the start and never built - the limiter scanned all 49 entries at every
        sample. That cost nothing worth chasing while the stages ran as three passes over the block; it
        doubled the module when D-88 forced them to interleave. */
    std::vector<long long> dequeIndices;
    std::vector<double> dequeValues;
    int dequeHead = 0, dequeCount = 0;

    int lookaheadWrite = 0;
    long long sampleCounter = 0;
    double limiterGain = 1.0;
    double limiterRelease = 0.0;

    int safetyClampCount = 0;
    double maxOvershoot = 0.0;

    /** The limiter's gain, averaged over the same 400 ms as the loudness measure, and the switch that
        decides whether the autogain reads it (D-88). One sample behind by construction: the autogain runs
        before the limiter, so what it reads is what the limiter did, never what it is about to do. */
    double limiterReductionAverage = 1.0;
    bool limiterCompensation = true;
    WindowMinimum windowMethod = WindowMinimum::deque;
};

} // namespace shufflefx
