#pragma once

#include "dsp/IEffectModule.h"
#include "dsp/Shapes.h"

#include <array>

namespace shufflefx
{

/** Runs the modules in order and does all the blending (DESIGN.md 5.1, 9, 9.4).

    Three levels of blending live here, never inside a module:
    - per-module dry/wet, around each module
    - the global dry path, delayed by the plugin's constant latency so it lines up with the wet
    - Global Mix, around the whole chain, plus input and output gain

    Modules are registered once and referenced, never owned: they are created in the processor and live as
    long as it does. Nothing in `process` allocates. */
class ModuleChain
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Registers a module. Call before prepare; the chain does not take ownership. */
    void addModule (IEffectModule* module);

    /** Chain order as module ids. Ids that were never registered are ignored, and Glue is forced last
        whatever the caller passes (CLAUDE.md, Modul-Grenzen). */
    void setOrder (const std::uint8_t* ids, int count);

    void setModuleParams (ModuleId id, const ModuleParams& params);

    /** The curve on a module's **Mix** (D-127, DSP_NOTES 17).

        It lives here and not in the module because modules never blend dry and wet (CLAUDE.md,
        Modul-Grenzen). Four of the seven shapers added in version 5 move Mix - Delay, Reverb, Pitch and
        Character - and this is the one place their mix exists.

        Structure only: shape, curve and the cycle are baked here, while the **depth** arrives per block
        with `setModuleParams`, because Amount scales it and Amount is a live host parameter. Call it once
        per configuration, from the message thread or with the configuration already swapped in - it bakes
        a table and must not run per block. */
    void setModuleShaper (ModuleId id, shapes::Shape shape, double curve,
                          double cycleInQuarters, double phase) noexcept;

    /** Turns the curve off for a module, which is what a recipe without that module asks for. */
    void clearModuleShaper (ModuleId id) noexcept;

    /** Jumps every blend to its target instead of ramping there. For the first block after prepare, where
        a ramp from a default nobody chose would be an artefact rather than a smoothing. */
    void snapBlends() noexcept;

    /** Whether the per-module dry path is delayed by that module's latency. Compensating is the only
        correct setting; the switch exists so the probe can show what a comb filter looks like (D-85). */
    void setDryCompensationEnabled (bool enabled) noexcept { dryCompensation = enabled; }

    /** Whether the three blend levels ramp or jump. Smoothing is the only correct setting; the switch
        exists so the mutation probe can measure what a per-block jump costs (CLAUDE.md 1.3). */
    void setSmoothingEnabled (bool enabled) noexcept { smoothingEnabled = enabled; }

    void setInputGainDb (double db);
    void setOutputGainDb (double db);
    void setGlobalMix (double mix);

    /** Sum over every *registered* module, so it does not change when one is bypassed
        (CLAUDE.md, Latenz). */
    int getLatencySamples() const noexcept { return totalLatency; }

    void process (juce::AudioBuffer<float>& buffer, const ClockInfo& clock);

    int getNumActiveModules() const noexcept { return orderLength; }

private:
    void pushDry (const juce::AudioBuffer<float>& source, int numSamples);
    void readDry (juce::AudioBuffer<float>& destination, int numSamples);

    /** A module's own dry signal, delayed by that module's latency (D-85).

        DESIGN 9.4 used to say no module has internal latency, so the per-module blend could use the
        undelayed input. Two modules break that - Character's tape delay and the oversampler in Distortion -
        and blending a delayed wet against an undelayed dry is a comb filter, not a mix. One ring per module
        with latency, sized in prepare, nothing allocated in process. */
    struct DryLine
    {
        juce::AudioBuffer<float> ring;
        int writePosition = 0;
        int latency = 0;

        void prepare (int numChannels, int blockSize, int latencySamples);
        void push (const juce::AudioBuffer<float>& source, int numSamples);
        void read (juce::AudioBuffer<float>& destination, int numSamples) const;
    };

    std::array<DryLine, numModules> moduleDryLines {};

    std::array<IEffectModule*, numModules> modules {};
    std::array<ModuleParams, numModules> params {};

    /** Per-module dry/wet, smoothed per sample over the same 20 ms as everything else.

        It used to be read once per block, which was harmless while the mix could only change when the user
        pressed shuffle. Amount is a host parameter now (D-80) and scales every module's mix, so a block-rate
        staircase would arrive on every automation ride. */
    std::array<juce::SmoothedValue<float>, numModules> moduleMix {};

    /** One curve per module, only used by those whose shaper moves Mix. Baked on configuration, read per
        sample in the blend. The depth is not stored here - it comes from the resolved parameters, so a
        ride on Amount reaches it without rebaking anything. */
    struct MixShaper
    {
        shapes::ShapeTable table;
        double cycleInQuarters = 1.0;
        double phase = 0.0;
        bool active = false;
    };

    std::array<MixShaper, numModules> mixShapers {};

    /** The depth in use for a module this block, 0 when it has no curve. Read from the resolved parameters
        rather than stored, so nothing here has to be told twice. */
    double shaperDepthOf (ModuleId id) const noexcept;

    std::array<std::uint8_t, numModules> order {};
    int orderLength = 0;
    bool smoothingEnabled = true;
    bool dryCompensation = true;

    juce::AudioBuffer<float> moduleDry;      ///< signal entering the current module
    juce::AudioBuffer<float> globalDry;      ///< ring buffer for the latency-compensated dry path
    juce::AudioBuffer<float> dryBlock;       ///< one block read back out of the ring

    int dryWritePosition = 0;
    int totalLatency = 0;
    int preparedChannels = 0;
    int preparedBlockSize = 0;

    juce::SmoothedValue<float> inputGain { 1.0f };
    juce::SmoothedValue<float> outputGain { 1.0f };
    juce::SmoothedValue<float> globalMix { 1.0f };

    double pendingInputGain = 1.0, pendingOutputGain = 1.0, pendingGlobalMix = 1.0;
};

} // namespace shufflefx
