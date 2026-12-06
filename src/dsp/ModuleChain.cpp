#include "dsp/ModuleChain.h"

namespace shufflefx
{

namespace
{
/** Parameter smoothing time, DESIGN.md 11.4. */
constexpr double smoothingSeconds = 0.020;
}

void ModuleChain::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    preparedChannels = juce::jmax (1, numChannels);
    preparedBlockSize = juce::jmax (1, maxBlockSize);

    totalLatency = 0;

    for (auto* module : modules)
        if (module != nullptr)
        {
            module->prepare (sampleRate, preparedBlockSize, preparedChannels);
            totalLatency += module->getLatencySamples();
        }

    moduleDry.setSize (preparedChannels, preparedBlockSize, false, true, true);

    // One ring per module that has latency of its own. A module with none gets a zero length line and the
    // blend reads the block it just copied, which is the old behaviour exactly.
    for (int i = 0; i < numModules; ++i)
        moduleDryLines[static_cast<size_t> (i)].prepare (
            preparedChannels, preparedBlockSize,
            modules[static_cast<size_t> (i)] != nullptr ? modules[static_cast<size_t> (i)]->getLatencySamples() : 0);
    dryBlock.setSize (preparedChannels, preparedBlockSize, false, true, true);

    // One block of headroom on top of the latency, so a whole block can always be written before it is
    // read back.
    globalDry.setSize (preparedChannels, totalLatency + preparedBlockSize + 1, false, true, true);

    inputGain.reset (sampleRate, smoothingSeconds);
    outputGain.reset (sampleRate, smoothingSeconds);
    globalMix.reset (sampleRate, smoothingSeconds);

    for (size_t i = 0; i < moduleMix.size(); ++i)
    {
        moduleMix[i].reset (sampleRate, smoothingSeconds);
        moduleMix[i].setCurrentAndTargetValue (static_cast<float> (params[i].mix));
    }

    // Snap rather than ramp from a default, otherwise the first block after prepare is wrong.
    inputGain.setCurrentAndTargetValue (static_cast<float> (pendingInputGain));
    outputGain.setCurrentAndTargetValue (static_cast<float> (pendingOutputGain));
    globalMix.setCurrentAndTargetValue (static_cast<float> (pendingGlobalMix));

    reset();
}

void ModuleChain::reset()
{
    for (auto* module : modules)
        if (module != nullptr)
            module->reset();

    moduleDry.clear();

    for (auto& line : moduleDryLines)
    {
        line.ring.clear();
        line.writePosition = 0;
    }
    dryBlock.clear();
    globalDry.clear();
    dryWritePosition = 0;
}

void ModuleChain::addModule (IEffectModule* module)
{
    if (module == nullptr)
        return;

    modules[static_cast<size_t> (module->getModuleId())] = module;
}

void ModuleChain::DryLine::prepare (int numChannels, int blockSize, int latencySamples)
{
    latency = juce::jmax (0, latencySamples);
    ring.setSize (numChannels, latency + blockSize + 1, false, true, true);
    ring.clear();
    writePosition = 0;
}

void ModuleChain::DryLine::push (const juce::AudioBuffer<float>& source, int numSamples)
{
    const auto length = ring.getNumSamples();

    if (length <= 0)
        return;

    for (int channel = 0; channel < ring.getNumChannels(); ++channel)
    {
        const auto* in = source.getReadPointer (juce::jmin (channel, source.getNumChannels() - 1));
        auto* out = ring.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            out[(writePosition + i) % length] = in[i];
    }
}

void ModuleChain::DryLine::read (juce::AudioBuffer<float>& destination, int numSamples) const
{
    const auto length = ring.getNumSamples();

    if (length <= 0)
        return;

    const auto start = ((writePosition - latency) % length + length) % length;

    for (int channel = 0; channel < ring.getNumChannels(); ++channel)
    {
        const auto* in = ring.getReadPointer (channel);
        auto* out = destination.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            out[i] = in[(start + i) % length];
    }
}

void ModuleChain::setOrder (const std::uint8_t* ids, int count)
{
    orderLength = 0;

    for (int i = 0; i < count && orderLength < numModules; ++i)
    {
        const auto id = ids[i];

        if (id >= numModules || modules[id] == nullptr)
            continue;

        if (id == static_cast<std::uint8_t> (ModuleId::glue))
            continue;    // added below, so no caller can put it anywhere but last

        order[static_cast<size_t> (orderLength++)] = id;
    }

    // Distortion is always in the chain, bypassed when the recipe leaves it out (D-17, D-44). Its
    // oversampler is counted in the reported latency whatever the seed says, so it has to actually be in
    // the path - otherwise the plugin reports a latency it does not have and the dry path is delayed past
    // the wet. Inserted before Glue, which stays last.
    const auto distortionId = static_cast<std::uint8_t> (ModuleId::distortion);
    auto hasDistortion = false;

    for (int i = 0; i < orderLength; ++i)
        hasDistortion = hasDistortion || order[static_cast<size_t> (i)] == distortionId;

    if (! hasDistortion && modules[distortionId] != nullptr && orderLength < numModules)
        order[static_cast<size_t> (orderLength++)] = distortionId;

    if (modules[static_cast<size_t> (ModuleId::glue)] != nullptr && orderLength < numModules)
        order[static_cast<size_t> (orderLength++)] = static_cast<std::uint8_t> (ModuleId::glue);
}

void ModuleChain::snapBlends() noexcept
{
    for (auto& mix : moduleMix)
        mix.setCurrentAndTargetValue (mix.getTargetValue());

    globalMix.setCurrentAndTargetValue (globalMix.getTargetValue());
    inputGain.setCurrentAndTargetValue (inputGain.getTargetValue());
    outputGain.setCurrentAndTargetValue (outputGain.getTargetValue());
}

void ModuleChain::setModuleParams (ModuleId id, const ModuleParams& newParams)
{
    params[static_cast<size_t> (id)] = newParams;
    moduleMix[static_cast<size_t> (id)].setTargetValue (
        static_cast<float> (juce::jlimit (0.0, 1.0, newParams.mix)));

    if (auto* module = modules[static_cast<size_t> (id)])
        module->setParams (newParams);
}

void ModuleChain::setModuleShaper (ModuleId id, shapes::Shape shape, double curve,
                                   double cycleInQuarters, double phase) noexcept
{
    auto& shaper = mixShapers[static_cast<size_t> (id)];

    // Duty, steps and the smoothing are constants for these seven, because the delta format has no room
    // for them as parameters (D-127). The smoothing widens a pulse edge from one table entry to about
    // five; it is not what keeps the edge off a single sample, the table's own resolution does that.
    shaper.table.bake (shape, curve, shaperDuty, shaperSteps, shaperSmooth);
    shaper.cycleInQuarters = juce::jmax (1.0e-3, cycleInQuarters);
    shaper.phase = phase;
    shaper.active = true;
}

void ModuleChain::clearModuleShaper (ModuleId id) noexcept
{
    mixShapers[static_cast<size_t> (id)].active = false;
}

double ModuleChain::shaperDepthOf (ModuleId id) const noexcept
{
    if (! mixShapers[static_cast<size_t> (id)].active)
        return 0.0;

    const auto index = shaperParamIndex (id, ShaperParam::depth);

    if (index < 0)
        return 0.0;

    return juce::jlimit (0.0, 1.0, params[static_cast<size_t> (id)].value (index));
}

void ModuleChain::setInputGainDb (double db)
{
    pendingInputGain = juce::Decibels::decibelsToGain (db, -60.0);
    inputGain.setTargetValue (static_cast<float> (pendingInputGain));
}

void ModuleChain::setOutputGainDb (double db)
{
    pendingOutputGain = juce::Decibels::decibelsToGain (db, -60.0);
    outputGain.setTargetValue (static_cast<float> (pendingOutputGain));
}

void ModuleChain::setGlobalMix (double mix)
{
    pendingGlobalMix = juce::jlimit (0.0, 1.0, mix);
    globalMix.setTargetValue (static_cast<float> (pendingGlobalMix));
}

void ModuleChain::pushDry (const juce::AudioBuffer<float>& source, int numSamples)
{
    const auto ringLength = globalDry.getNumSamples();

    for (int channel = 0; channel < preparedChannels; ++channel)
    {
        const auto* in = source.getReadPointer (juce::jmin (channel, source.getNumChannels() - 1));
        auto* ring = globalDry.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            ring[(dryWritePosition + i) % ringLength] = in[i];
    }
}

void ModuleChain::readDry (juce::AudioBuffer<float>& destination, int numSamples)
{
    const auto ringLength = globalDry.getNumSamples();
    const auto readStart = ((dryWritePosition - totalLatency) % ringLength + ringLength) % ringLength;

    for (int channel = 0; channel < preparedChannels; ++channel)
    {
        const auto* ring = globalDry.getReadPointer (channel);
        auto* out = destination.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            out[i] = ring[(readStart + i) % ringLength];
    }
}

void ModuleChain::process (juce::AudioBuffer<float>& buffer, const ClockInfo& clock)
{
    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = juce::jmin (buffer.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0 || numSamples > preparedBlockSize)
        return;

    // Input gain first, so everything downstream and the dry path see the same signal.
    if (inputGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto gain = inputGain.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[i] *= gain;
        }
    }
    else
    {
        buffer.applyGain (0, numSamples, inputGain.getTargetValue());
    }

    // The dry path is captured here and delayed by exactly the plugin latency (DESIGN.md 9.4).
    pushDry (buffer, numSamples);

    // Glue compares dry against wet for its autogain. As long as nothing before it has latency this is
    // aligned; once the oversampler arrives the reference has to be delayed by it (docs/DSP_NOTES.md 4.4).
    for (int slot = 0; slot < orderLength; ++slot)
        if (auto* module = modules[order[static_cast<size_t> (slot)]])
            module->setDryReference (buffer, numSamples);

    for (int slot = 0; slot < orderLength; ++slot)
    {
        auto* module = modules[order[static_cast<size_t> (slot)]];

        if (module == nullptr)
            continue;

        const auto& moduleParams = params[order[static_cast<size_t> (slot)]];

        if (moduleParams.bypassed)
            continue;

        auto& mix = moduleMix[order[static_cast<size_t> (slot)]];

        // The curve on this module's mix, if it has one (D-127). Depth zero is the waiting state: the
        // shape is configured, the fields are in the panel, and nothing moves until someone turns it up.
        const auto moduleId = static_cast<ModuleId> (order[static_cast<size_t> (slot)]);
        const auto& shaper = mixShapers[order[static_cast<size_t> (slot)]];
        const auto shaperDepth = shaperDepthOf (moduleId);
        const auto shaped = shaperDepth > 0.0;

        // A shaped module blends even at mix 1.0 - that is the whole point of it - so the cheap path has
        // to know about the curve as well as about the target.
        const auto blending = mix.isSmoothing() || mix.getTargetValue() < 1.0f || shaped;

        // Keep what goes in, so the chain can blend around the module afterwards - delayed by the
        // module's own latency, or the blend would comb (D-85).
        auto& dryLine = moduleDryLines[order[static_cast<size_t> (slot)]];

        if (dryLine.latency > 0 && dryCompensation)
        {
            dryLine.push (buffer, numSamples);
            dryLine.read (moduleDry, numSamples);
            dryLine.writePosition = (dryLine.writePosition + numSamples) % juce::jmax (1, dryLine.ring.getNumSamples());
        }
        else
        {
            for (int channel = 0; channel < numChannels; ++channel)
                moduleDry.copyFrom (channel, 0, buffer, channel, 0, numSamples);
        }

        module->process (buffer, clock);

        if (! blending)
            continue;

        if (smoothingEnabled)
        {
            // Per sample, in lockstep across the channels: one getNextValue for the whole frame, or the
            // two channels would walk the ramp at different speeds and the image would wander.
            for (int i = 0; i < numSamples; ++i)
            {
                auto value = mix.getNextValue();

                if (shaped)
                {
                    // `value · (1 - depth + depth · curve)`: Depth is the excursion, not the value, so a
                    // curve at its top leaves the rolled mix exactly where it was and only ever takes
                    // away. The same form Gate uses, and the reason Depth 0 is bit-identical to no shaper.
                    const auto curve = static_cast<double> (
                        shaper.table.at (clock.cyclePhaseAt (i, shaper.cycleInQuarters, shaper.phase)));

                    value = static_cast<float> (shapes::applyDepth (value, shaperDepth, curve));
                }

                const auto dryAmount = 1.0f - value;

                for (int channel = 0; channel < numChannels; ++channel)
                {
                    auto* wet = buffer.getWritePointer (channel);
                    wet[i] = moduleDry.getReadPointer (channel)[i] * dryAmount + wet[i] * value;
                }
            }
        }
        else
        {
            const auto target = mix.getTargetValue();
            mix.setCurrentAndTargetValue (target);

            for (int i = 0; i < numSamples; ++i)
            {
                auto value = target;

                if (shaped)
                {
                    const auto curve = static_cast<double> (
                        shaper.table.at (clock.cyclePhaseAt (i, shaper.cycleInQuarters, shaper.phase)));

                    value = static_cast<float> (shapes::applyDepth (value, shaperDepth, curve));
                }

                const auto dryAmount = 1.0f - value;

                for (int channel = 0; channel < numChannels; ++channel)
                {
                    auto* wet = buffer.getWritePointer (channel);
                    wet[i] = moduleDry.getReadPointer (channel)[i] * dryAmount + wet[i] * value;
                }
            }
        }
    }

    // Global Mix around the whole chain, against the delay-compensated dry path.
    const auto mixIsOne = ! globalMix.isSmoothing()
                       && juce::exactlyEqual (globalMix.getTargetValue(), 1.0f);

    if (! mixIsOne)
    {
        readDry (dryBlock, numSamples);

        if (! smoothingEnabled)
            globalMix.setCurrentAndTargetValue (globalMix.getTargetValue());

        for (int i = 0; i < numSamples; ++i)
        {
            const auto mix = globalMix.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
            {
                auto* wet = buffer.getWritePointer (channel);
                wet[i] = dryBlock.getReadPointer (channel)[i] * (1.0f - mix) + wet[i] * mix;
            }
        }
    }

    if (outputGain.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto gain = outputGain.getNextValue();

            for (int channel = 0; channel < numChannels; ++channel)
                buffer.getWritePointer (channel)[i] *= gain;
        }
    }
    else
    {
        buffer.applyGain (0, numSamples, outputGain.getTargetValue());
    }

    dryWritePosition = (dryWritePosition + numSamples) % globalDry.getNumSamples();
}

} // namespace shufflefx
