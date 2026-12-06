#pragma once

#include "dsp/IEffectModule.h"

#include <array>
#include <vector>

namespace shufflefx
{

/** Reverb for v1 (docs/DSP_NOTES.md 5, D-71).

    A Schroeder-Moorer network: eight parallel comb filters with damping, then four allpasses in series,
    per channel, with a stereo offset on the delay lengths. This is the fallback the plan allowed for after
    two attempts at a hand-tuned Dattorro plate failed the density criterion (D-71). It reaches the echo
    density this topology is known for without needing a tap set tuned by ear.

    Three types, three parameter profiles (D-19). No lookahead and no latency: the predelay is a real delay
    in the wet path and belongs to the effect. */
class ReverbModule final : public IEffectModule
{
public:
    ModuleId getModuleId() const override { return ModuleId::reverb; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels) override;
    void reset() override;
    void setParams (const ModuleParams&) override;
    void process (juce::AudioBuffer<float>& wet, const ClockInfo&) override;

    int getLatencySamples() const override { return 0; }

    /** All delay lengths on a common multiple, so the mutation probe can measure the comb structure that
        mutually prime lengths avoid (docs/DSP_NOTES.md 5.6). */
    void setCoprimeDelaysEnabled (bool enabled) noexcept;

    /** Coefficients are updated on this grid, aligned to the song position (docs/DSP_NOTES.md 5.5). */
    static constexpr int coefficientInterval = 32;


    static constexpr int numCombs = 8;
    static constexpr int numAllpasses = 6;

    /** Room, Plate, Hall (DESIGN.md 5.2, D-19, D-99).

        Until D-99 these were three ranges for decay and predelay and nothing else: at the same decay and
        the same predelay all three rendered identically to within the quantisation of one parameter step.
        The type now reaches the module and moves three things - how long the combs are, how hard the
        allpasses diffuse, and how much the loop damps. */
    enum class Type { room = 0, plate = 1, hall = 2 };

    /** One profile. Kept public so the test that compares the three can name what it expects. */
    struct Profile
    {
        double combScale;     ///< multiplies every comb length: short means dense and early
        double allpassGain;   ///< how hard the input is smeared before it reaches the combs
        double dampingScale;  ///< on top of the Damping parameter
    };

    static constexpr Profile profileFor (Type type) noexcept
    {
        switch (type)
        {
            // Short lines, so reflections arrive close together and the tail is dense from the first
            // milliseconds. Moderate smearing: a room has audible early reflections, not a wash.
            case Type::room:  return { 0.70, 0.64, 0.85 };

            // Medium lines but the hardest diffusion of the three - a plate has no discrete reflections at
            // all, it is dense from the start - and the least damping, which is what makes it the bright one.
            case Type::plate: return { 0.90, 0.66, 0.30 };

            // Long lines, so the echo density starts low and builds; the gentlest diffusion, which is what
            // lets it build rather than arrive; and the most damping, so the top goes first.
            case Type::hall:  return { 1.35, 0.42, 1.20 };
        }

        return { 0.80, 0.55, 1.0 };
    }

    /** The largest comb scale, so `prepare` can allocate for the longest type and the others simply use
        less of the buffer. Changing a type must not allocate: it happens on a shuffle, on the audio thread. */
    static constexpr double maximumCombScale = 1.35;

private:
    /** Whether the current coefficient cell has been computed. It survives block boundaries so that a cell
        a block cut in half keeps the values its first half used (dsp/Clock.h GridCell, D-77). */
    bool cellValid = false;

    struct Comb
    {
        std::vector<double> buffer;
        int position = 0;
        int length = 4;          ///< active length, at most buffer.size()
        double filterState = 0.0;

        void prepare (int capacity);
        void setLength (int newLength) noexcept;
        void reset() noexcept;
        double process (double input, double feedback, double damping) noexcept;
    };

    struct Allpass
    {
        std::vector<double> buffer;
        int position = 0;

        void prepare (int length);
        void reset() noexcept;
        double process (double input, double gain) noexcept;
    };

    void rebuildDelays();
    void buildLengthTable();

    /** Applies the current type's comb lengths. A copy out of a table computed in `prepare`, so it is
        allowed where a recipe is applied - that is the audio thread. */
    void applyProfile() noexcept;

    /** Comb lengths per type and channel, computed once in `prepare`.

        They cannot simply be the base lengths times a factor: the base set is mutually prime, and rounding
        a scaled version of it is not. 1116 and 1188 scaled by 0.8 become 893 and 950, and whether the
        result still shares no factor with its neighbours is luck. It stopped being luck three times at
        once - the tail repeated, the decay missed its setting, and the energy at maximum decay went over
        the bound the module guarantees. So each length is nudged up until it is coprime with the ones
        already chosen, which is arithmetic and belongs where allocation is allowed. */
    std::array<std::array<std::array<int, numCombs>, 2>, 3> combLengthTable {};

    double sampleRate = 44100.0;
    int preparedChannels = 0;

    std::array<std::array<Comb, numCombs>, 2> combs {};
    std::array<std::array<Allpass, numAllpasses>, 2> allpasses {};

    std::vector<double> predelayBuffer;
    int predelayPosition = 0;
    int predelaySamples = 1;

    double combFeedback = 0.8;
    double dampingAmount = 0.4;
    double sizeScale = 1.0;
    bool coprimeDelays = true;

    Type type = Type::plate;
    Profile profile = profileFor (Type::plate);

    juce::SmoothedValue<double> size { 0.5 };
    juce::SmoothedValue<double> decaySeconds { 1.5 };
    juce::SmoothedValue<double> damping { 0.5 };
};

} // namespace shufflefx
