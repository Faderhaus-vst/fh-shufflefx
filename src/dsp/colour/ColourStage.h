#pragma once

#include "core/Colour.h"
#include "core/Recipe.h"
#include "dsp/Clock.h"
#include "dsp/Shapes.h"
#include "dsp/colour/ColourDsp.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>

namespace shufflefx
{

/** The DSP of the 24 colouring effects (D-141, D-142, DSP_NOTES 18), played by `ColourModule`.

    Holds the state of **every** effect it could be asked to play, sized in `prepare`, so switching the
    effect - a shuffle, or the Type knob - is a configuration and never an allocation. Wet only: the chain
    does the blend. */
class ColourSlotProcessor
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /** Selects the effect and bakes the modulation curve. Allocation free; resets the state when the effect
        or the seed changes, so a new effect never starts on the old one's buffers. */
    void configure (ColourFx effect, std::uint32_t seed, int lfoShape, int lfoRate, int lfoPhase) noexcept;

    /** The live values, 0..1 each: the three macros, the curve's depth and whether it moves A (0) or B (1). */
    void setMacros (double a, double b, double c, double lfoDepth, int lfoTarget) noexcept;

    /** In place on the wet copy. `intensity` scales A (1 = as set). `root` is the pitch class in use. */
    void process (float* left, float* right, int numSamples, const ClockInfo& clock,
                  double intensity, int root, ColourScale scale) noexcept;

    ColourFx getFx() const noexcept { return fx; }

private:
    void processSpectral (float* l, float* r, int n, const ClockInfo& clock, bool freeze) noexcept;
    void processGrid (float* l, float* r, int n, const ClockInfo& clock, bool chop) noexcept;
    void processCloud (float* l, float* r, int n, const ClockInfo& clock) noexcept;
    void processVowel (float* l, float* r, int n) noexcept;
    void processVocoder (float* l, float* r, int n, const ClockInfo& clock, int root, ColourScale scale) noexcept;
    void processResonator (float* l, float* r, int n, int root, ColourScale scale) noexcept;
    void processRing (float* l, float* r, int n, const ClockInfo& clock, int root) noexcept;
    void processShift (float* l, float* r, int n) noexcept;
    void processCrush (float* l, float* r, int n) noexcept;
    void processRadio (float* l, float* r, int n, const ClockInfo& clock, bool phone) noexcept;
    void processWarble (float* l, float* r, int n, const ClockInfo& clock) noexcept;
    void processFold (float* l, float* r, int n) noexcept;
    void processMultiband (float* l, float* r, int n) noexcept;
    void processExciter (float* l, float* r, int n) noexcept;
    void processSub (float* l, float* r, int n) noexcept;
    void processOctaver (float* l, float* r, int n) noexcept;
    void processEnsemble (float* l, float* r, int n, const ClockInfo& clock) noexcept;
    void processJet (float* l, float* r, int n, const ClockInfo& clock) noexcept;
    void processReverb (float* l, float* r, int n, const ClockInfo& clock, bool shimmer) noexcept;
    void processPump (float* l, float* r, int n, const ClockInfo& clock) noexcept;

    double sr = 48000.0;
    int maxBlock = 0;

    /** Coefficient updates every 32 samples on the **song position**, never on the block: a grid tied to
        the block start makes the sound depend on the host's block size (CLAUDE.md, D-105). The first
        sample after a reset updates too, so nothing starts from unset coefficients. */
    std::int64_t blockStart = 0;
    bool gridPrimed = false;

    bool onGrid (int i) noexcept
    {
        if (((blockStart + i) & 31) == 0 || ! gridPrimed)
        {
            gridPrimed = true;
            return true;
        }

        return false;
    }

    std::array<double, 5> vowelGains {};

    ColourFx fx = ColourFx::freeze;
    std::uint32_t seed = 0;
    const char* hashId = "freeze";
    double a = 0.5, b = 0.5, c = 0.5;     ///< drawn macro values 0..1 (A before Colour)
    double lfoDepth = 0.0;
    int lfoTarget = 0;
    double lfoCycle = 1.0, lfoPhase = 0.0;
    shapes::ShapeTable lfoTable;

    std::vector<double> modA, modB;       ///< per sample, after modulation

    // --- shared memory --------------------------------------------------------------------------------
    colourdsp::Ring ring;                 ///< grains, chop, warble, ensemble, jet

    // --- spectral -------------------------------------------------------------------------------------
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int hop = fftSize / 4;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window;
    struct SpectralChannel
    {
        std::vector<float> input, output, work;
        std::vector<float> magnitude, held, phase;
        int position = 0;
    };
    SpectralChannel spectral[2];
    std::int64_t lastCaptureCycle = -1;
    std::int64_t frameCounter = 0;

    // --- grains ---------------------------------------------------------------------------------------
    struct Grain
    {
        bool active = false;
        double delay = 0.0;       ///< current read delay in samples
        double rate = 1.0;
        int age = 0, length = 1;
        float gainL = 1.0f, gainR = 1.0f;
    };
    std::array<Grain, 12> grains {};

    // --- filters and oscillators ----------------------------------------------------------------------
    std::array<std::array<colourdsp::Svf, 16>, 2> bank {};      ///< vowel, vocoder synthesis
    std::array<colourdsp::Svf, 16> analysis {};                 ///< vocoder analysis (mono)
    std::array<colourdsp::Follower, 16> bandEnv {};
    std::array<colourdsp::Svf, 6> filters {};                   ///< generic, per use
    std::array<colourdsp::OnePole, 6> poles {};
    std::array<colourdsp::Line, 8> lines {};                    ///< combs, reverb lines
    std::array<double, 8> lineState {};
    std::array<double, 4> oscPhase {};
    std::array<colourdsp::GrainShifter, 4> shifters {};
    colourdsp::Follower follower, slowFollower;
    double hold = 0.0, gateGain = 0.0, crushHold[2] = { 0.0, 0.0 }, crushPhase = 0.0;
    double subState = 1.0, subLast = 0.0, feedbackL = 0.0, feedbackR = 0.0;
    struct Hilbert
    {
        double rx1[4] {}, rx2[4] {}, ry1[4] {}, ry2[4] {};
        double ix1[4] {}, ix2[4] {}, iy1[4] {}, iy2[4] {};
        double reDelayed = 0.0, phase = 0.0;
    };
    Hilbert hilbert[2];
    std::array<double, 16> allpass {};
};

} // namespace shufflefx
