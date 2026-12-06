#pragma once

#include "core/Recipe.h"
#include "dsp/Clock.h"
#include "dsp/Shapes.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace shufflefx
{

/** Resolved values for one module, already scaled by Amount. The chain hands this over; a module never
    sees a Recipe, a seed, the host or the GUI (CLAUDE.md, Modul-Grenzen).

    `mix` is here only so a module can report on itself; the blending is done by the chain, so that it is
    identical everywhere (DESIGN.md 5.1). */
struct ModuleParams
{
    double mix = 1.0;
    bool bypassed = false;

    double values[maxParamsPerModule] = {};
    int numValues = 0;

    double value (int index) const noexcept
    {
        return index >= 0 && index < numValues ? values[index] : 0.0;
    }
};

/** A curve a module applies to one of its own parameters (D-127, DSP_NOTES 17).

    Three modules own one of these: Distortion moves its Drive, Noise its Level and Modulation its Depth.
    The other four shapers move **Mix**, which is not the module's to move - `ModuleChain` carries those
    (CLAUDE.md, Modul-Grenzen).

    `depth` is set per block with the rest of the parameters, because Amount scales it and Amount is live;
    the table is baked only when the configuration changes. */
struct ModuleShaper
{
    shapes::ShapeTable table;
    double cycleInQuarters = 1.0;
    double phase = 0.0;
    double depth = 0.0;
    bool active = false;

    /** Bakes the curve. Not for the audio thread in a per-block sense - it writes 256 values - but it is
        allocation free, so applying a configuration that arrived from the message thread is allowed. */
    void configure (shapes::Shape shape, double curve, double cycle, double phaseOffset) noexcept
    {
        table.bake (shape, curve, shaperDuty, shaperSteps, shaperSmooth);
        cycleInQuarters = juce::jmax (1.0e-3, cycle);
        phase = phaseOffset;
        active = true;
    }

    /** The factor for this sample, or exactly 1.0 when there is nothing to do. The early return is not an
        optimisation: it is what makes depth 0 bit-identical to no shaper at all. */
    double multiplierAt (const ClockInfo& clock, int sample) const noexcept
    {
        if (! active || depth <= 0.0)
            return 1.0;

        return shapes::applyDepth (1.0, depth,
                                   static_cast<double> (table.at (clock.cyclePhaseAt (sample, cycleInQuarters,
                                                                                      phase))));
    }
};

/** What every effect module implements (DESIGN.md 5.1).

    A module gets the wet path and writes in place. It never mixes dry and wet, never rolls a value, and
    never allocates outside `prepare`. */
class IEffectModule
{
public:
    IEffectModule() = default;
    virtual ~IEffectModule() = default;

    // An interface is referenced, never copied: the chain holds pointers to objects the processor owns.
    IEffectModule (const IEffectModule&) = delete;
    IEffectModule& operator= (const IEffectModule&) = delete;

    virtual ModuleId getModuleId() const = 0;

    /** Allocate everything here, sized for the worst case. */
    virtual void prepare (double sampleRate, int maxBlockSize, int numChannels) = 0;

    /** Clear buffers and state. Must not reallocate. */
    virtual void reset() = 0;

    /** Called from the message thread or with parameters already swapped in; smoothing happens inside. */
    virtual void setParams (const ModuleParams&) = 0;

    virtual void process (juce::AudioBuffer<float>& wet, const ClockInfo&) = 0;

    /** The chain offers every module the block's dry signal before processing. Only Glue uses it, for the
        autogain comparison; everything else ignores it (docs/DSP_NOTES.md 4.2). */
    virtual void setDryReference (const juce::AudioBuffer<float>&, int) {}

    /** Must be constant for a given sample rate, whatever the parameters say (CLAUDE.md, Latenz). */
    virtual int getLatencySamples() const = 0;

    // There was a `hasTail()` here, answered by all eleven modules and read by nobody. It is gone, and
    // the reason is worth keeping: D-21 chose to crossfade the **whole chain** rather than the room
    // modules alone, so the TailManager never needs to know which module rings on. An interface that
    // eleven classes maintain and nothing reads is ballast that the twelfth would maintain too (D-94).
};

/** A module that does nothing at all.

    It exists so the chain can be tested on its own: order, bypass, per-module blending and latency
    compensation are all exercised without a DSP bug being able to hide in the result. An optional constant
    latency and a marker gain let a test see whether a module ran and where it sat in the chain. */
class PassThroughModule final : public IEffectModule
{
public:
    explicit PassThroughModule (ModuleId id, int latency = 0, float gain = 1.0f)
        : moduleId (id), latencySamples (latency), markerGain (gain) {}

    ModuleId getModuleId() const override { return moduleId; }

    void prepare (double, int, int numChannels) override
    {
        ++prepareCount;

        // A module that reports a latency and does not have one is a lie the tests would then verify. It
        // delays for real (D-85), which is what makes a comb filter visible when the chain forgets to
        // compensate the dry path.
        line.setSize (juce::jmax (1, numChannels), juce::jmax (1, latencySamples) + 1, false, true, true);
        line.clear();
        writePosition = 0;
    }

    void reset() override
    {
        ++resetCount;
        line.clear();
        writePosition = 0;
    }

    void setParams (const ModuleParams& p) override { lastParams = p; }

    void process (juce::AudioBuffer<float>& wet, const ClockInfo& clock) override
    {
        ++processCount;
        lastClock = clock;

        if (markerGain != 1.0f)
            wet.applyGain (markerGain);

        if (latencySamples <= 0)
            return;

        const auto length = line.getNumSamples();
        const auto channels = juce::jmin (wet.getNumChannels(), line.getNumChannels());

        for (int i = 0; i < wet.getNumSamples(); ++i)
        {
            const auto readIndex = (writePosition + 1) % length;

            for (int channel = 0; channel < channels; ++channel)
            {
                const auto delayed = line.getReadPointer (channel)[readIndex];
                line.getWritePointer (channel)[writePosition] = wet.getReadPointer (channel)[i];
                wet.getWritePointer (channel)[i] = delayed;
            }

            writePosition = readIndex;
        }
    }

    int getLatencySamples() const override { return latencySamples; }

    int prepareCount = 0, resetCount = 0, processCount = 0;
    ModuleParams lastParams;
    ClockInfo lastClock;

private:
    ModuleId moduleId;
    int latencySamples;
    float markerGain;

    juce::AudioBuffer<float> line;
    int writePosition = 0;
};

} // namespace shufflefx
