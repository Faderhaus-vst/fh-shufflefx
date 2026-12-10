#include "dsp/ShuffleEngine.h"

namespace shufflefx
{

ShuffleEngine::Chain::Chain()
{
    // Registered once, in a fixed order. The chain's latency is the sum over everything registered here,
    // whatever the recipe later activates (CLAUDE.md, Latenz). Both chains register the same modules, so
    // both report the same latency - which is what lets them be crossfaded at all.
    chain.addModule (&time);
    chain.addModule (&gate);
    chain.addModule (&filter);
    chain.addModule (&space);
    chain.addModule (&character);
    chain.addModule (&modulation);
    chain.addModule (&pitch);
    chain.addModule (&distortion);
    chain.addModule (&noise);
    chain.addModule (&delay);
    chain.addModule (&reverb);
    chain.addModule (&grain);
    chain.addModule (&tone);
    chain.addModule (&lofi);
    chain.addModule (&motion);
    chain.addModule (&glue);
}

void ShuffleEngine::Chain::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    // Twice on purpose, once either side of prepare.
    //
    // Before: every module snaps its smoothed values to their targets inside its own prepare, so setting
    // the targets first is what makes the first block start on the recipe instead of sliding onto it from
    // a default nobody chose. A gate would otherwise open its depth over the first 20 ms.
    //
    // After: anything a module derives from the sample rate - the reverb's predelay in samples, for one -
    // was computed against the old rate the first time round and has to be recomputed against the new one.
    applyConfig (config);
    resolveParams (1.0);

    chain.prepare (sampleRate, maxBlockSize, numChannels);

    applyConfig (config);
    resolveParams (1.0);
    chain.snapBlends();
}

void ShuffleEngine::Chain::reset()
{
    chain.reset();
}

void ShuffleEngine::Chain::applyConfig (const Config& newConfig) noexcept
{
    config = newConfig;

    chain.setOrder (config.order, config.orderLength);

    if (config.recipe.isActive (ModuleId::filter))
    {
        // Baking the shape table is arithmetic into a fixed array, no allocation, so it is allowed here.
        filter.setShape (static_cast<shapes::Shape> (config.filterShape),
                         config.filterCurve, config.filterDuty, config.filterSteps);
        filter.setSweepTiming (config.filterCycleInQuarters, 0.0);
    }

    if (config.recipe.isActive (ModuleId::gate))
    {
        gate.setShape (static_cast<shapes::Shape> (config.gateShape),
                       config.gateCurve, config.gateDuty, config.gateSteps, config.gateSmooth);
        gate.setTiming (config.gateCycleInQuarters, config.gatePhase);
    }

    if (config.recipe.isActive (ModuleId::space))
    {
        space.setShape (static_cast<shapes::Shape> (config.spaceShape),
                        config.spaceCurve, config.spaceDuty, config.spaceSteps);
        space.setTiming (config.spaceCycleInQuarters, config.spacePhase);
    }

    // The shapers, handed to whoever owns them: the chain for the four that move Mix, the module itself
    // for the three that move a parameter of their own (D-127).
    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto& setup = config.shapers[i];

        if (shaperMovesMix (module))
        {
            if (setup.active)
                chain.setModuleShaper (module, static_cast<shapes::Shape> (setup.shape), setup.curve,
                                       setup.cycleInQuarters, setup.phase);
            else
                chain.clearModuleShaper (module);
        }
    }

    const auto configureOwn = [this] (ModuleId module, ModuleShaper& target)
    {
        const auto& setup = config.shapers[static_cast<int> (module)];

        if (setup.active)
            target.configure (static_cast<shapes::Shape> (setup.shape), setup.curve,
                              setup.cycleInQuarters, setup.phase);
        else
            target.active = false;
    };

    configureOwn (ModuleId::distortion, distortion.shaper);
    configureOwn (ModuleId::noise, noise.shaper);
    configureOwn (ModuleId::modulation, modulation.shaper);

    time.setSlots (config.timeSlots, config.timeSlotCount);

    // The runtime hash needs the seed; it is the only module that draws at all (D-92).
    noise.setSeed (config.recipe.seed);

    // The grain effects of the colour modules use the same hash (D-142).
    for (auto* colour : { &grain, &tone, &lofi, &motion })
        colour->setSeed (config.recipe.seed);

    // The oversampler runs whatever the recipe says, so the module is bypassed rather than left out - the
    // reported latency must not move with the seed (D-44, D-85).
    distortion.setBypassed (! config.recipe.isActive (ModuleId::distortion));

    if (config.recipe.isActive (ModuleId::modulation))
        modulation.setSyncedCycleInQuarters (config.modulationCycleInQuarters);

    if (config.recipe.isActive (ModuleId::delay))
        delay.setNoteLengthInQuarters (config.delayInQuarters);

    // Force the next resolve: a new recipe means new values whatever Amount is doing.
    resolvedAmount = -1.0;
}

void ShuffleEngine::Chain::resolveParams (double amount) noexcept
{
    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);

        if (! config.recipe.isActive (module))
            continue;

        chain.setModuleParams (module, RecipeApplier::apply (config.recipe, module, amount));
    }

    if (config.recipe.isActive (ModuleId::filter))
        filter.setTypeAndAmount (config.recipe.param (ModuleId::filter, 0), amount);

    resolvedAmount = amount;
}

void ShuffleEngine::Chain::setControls (const PerformanceControls& controls) noexcept
{
    // The four gains smooth inside the chain and inside Glue, both over the same 20 ms as every module
    // parameter, so setting a target per block is enough and cannot zipper.
    chain.setInputGainDb (controls.inGainDb);
    chain.setOutputGainDb (controls.outGainDb);
    chain.setGlobalMix (controls.globalMix);
    glue.setWidthPercent (controls.widthPercent);
}

// -----------------------------------------------------------------------------------------------------

ShuffleEngine::ShuffleEngine() = default;

void ShuffleEngine::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    preparedSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    preparedChannels = juce::jmax (1, numChannels);

    clock.prepare (preparedSampleRate);

    // Both chains and the crossfade buffer are allocated here, never at a shuffle (DESIGN.md 11.4).
    for (auto& instance : chains)
        instance.prepare (preparedSampleRate, maxBlockSize, preparedChannels);

    tail.prepare (preparedSampleRate, maxBlockSize, preparedChannels);
    analyzer.prepare (preparedSampleRate);

    activeIndex = 0;
    tailIndex = 1;
    hasPending = false;
    hasRecipe = false;
    needsBlendSnap = true;
}

void ShuffleEngine::reset()
{
    clock.reset();

    for (auto& instance : chains)
        instance.reset();

    tail.reset();
    analyzer.reset();
    hasPending = false;
}

void ShuffleEngine::setRecipe (const Recipe& recipe)
{
    Config config;

    config.recipe = recipe;
    config.swing = swingFraction (recipe.swing);

    // The chain order comes from the recipe. Modules that do not exist yet are still in it; the chain
    // ignores ids it never had registered, so the relative order of the ones that do exist is preserved.
    config.orderLength = juce::jmin (static_cast<int> (recipe.orderLength), numModules);

    for (int i = 0; i < config.orderLength; ++i)
        config.order[i] = recipe.order[i];

    if (recipe.isActive (ModuleId::filter))
    {
        // Curve and duty are inert at neutral, so Amount never moves them and they can be baked once.
        const auto shaping = RecipeApplier::apply (recipe, ModuleId::filter, 1.0);

        config.filterShape = recipe.param (ModuleId::filter, 4);
        config.filterSteps = recipe.param (ModuleId::filter, 8) == 0 ? 3 : 4;
        config.filterCurve = shaping.value (6);
        config.filterDuty = shaping.value (7);
        config.filterCycleInQuarters = rateInQuarters (recipe.param (ModuleId::filter, 5));
    }

    if (recipe.isActive (ModuleId::gate))
    {
        // Indices from the gate's table in Recipe.h: 0 Shape, 1 Rate, 3 Phase, 4 Smooth, 6 Curve,
        // 7 Duty, 8 Steps. Curve, duty, smooth and steps are all inert at neutral, so Amount never moves
        // them and the table can be baked once per recipe.
        const auto shaping = RecipeApplier::apply (recipe, ModuleId::gate, 1.0);

        config.gateShape = recipe.param (ModuleId::gate, 0);
        config.gateSteps = recipe.param (ModuleId::gate, 8) == 0 ? 3 : 4;
        config.gateCurve = shaping.value (6);
        config.gateDuty = shaping.value (7);
        config.gateSmooth = shaping.value (4);
        config.gateCycleInQuarters = rateInQuarters (recipe.param (ModuleId::gate, 1));

        // Phase is one of 0, 25, 50, 75 percent of a cycle (DESIGN.md 5.2).
        config.gatePhase = 0.25 * recipe.param (ModuleId::gate, 3);
    }

    if (recipe.isActive (ModuleId::space))
    {
        // Indices from the space table in Recipe.h: 0 Shape, 1 Rate, 4 Phase, 6 Curve, 7 Duty, 8 Steps.
        const auto shaping = RecipeApplier::apply (recipe, ModuleId::space, 1.0);

        config.spaceShape = recipe.param (ModuleId::space, 0);
        config.spaceSteps = recipe.param (ModuleId::space, 8) == 0 ? 3 : 4;
        config.spaceCurve = shaping.value (6);
        config.spaceDuty = shaping.value (7);
        config.spaceCycleInQuarters = rateInQuarters (recipe.param (ModuleId::space, 1));

        // Space's phase is a continuous 0 to 100 percent of a cycle, unlike the gate's four positions.
        config.spacePhase = shaping.value (4);
    }

    if (recipe.isActive (ModuleId::modulation))
    {
        // Rate sync counts bars of four quarters: one, a half, two - and four or eight when set by hand.
        config.modulationCycleInQuarters =
            4.0 * modRateBars[juce::jlimit (0, numModRates - 1, static_cast<int> (recipe.param (ModuleId::modulation, 2)))];
    }

    // --- the seven shapers of version 5 (D-127, DSP_NOTES 17) -----------------------------------------
    //
    // One loop rather than seven blocks, because the block is identical for all of them: the five entries
    // sit at `shaperBaseIndex` in the same order everywhere. Curve is inert at neutral like every other
    // shaping parameter, so it is resolved at Amount 1.0 and baked once per recipe; depth is not.
    for (int i = 0; i < numModules; ++i)
    {
        const auto module = static_cast<ModuleId> (i);
        const auto base = shaperBaseIndex (module);

        if (base < 0 || ! recipe.isActive (module))
            continue;

        const auto shaping = RecipeApplier::apply (recipe, module, 1.0);
        auto& setup = config.shapers[i];

        setup.active = true;
        setup.shape = recipe.param (module, base + static_cast<int> (ShaperParam::shape));
        setup.cycleInQuarters = rateInQuarters (recipe.param (module, base + static_cast<int> (ShaperParam::rate)));
        setup.phase = 0.25 * recipe.param (module, base + static_cast<int> (ShaperParam::phase));
        setup.curve = shaping.value (base + static_cast<int> (ShaperParam::curve));
    }

    if (recipe.isActive (ModuleId::delay))
        config.delayInQuarters = delayTimeQuarters[juce::jlimit (0, numDelayTimes - 1, static_cast<int> (recipe.param (ModuleId::delay, 0)))];

    if (recipe.isActive (ModuleId::time))
    {
        // Everything the module needs, resolved here rather than in it: quantised indices are the
        // generator's business, quarter notes and seconds are the module's (D-105).
        config.timeSlotCount = juce::jlimit (0, 2, static_cast<int> (recipe.slotCount));

        for (int i = 0; i < config.timeSlotCount; ++i)
        {
            const auto& source = recipe.slots[i];
            auto& target = config.timeSlots[i];

            target.mode = static_cast<TimeMode> (juce::jlimit (0, numTimeModes - 1,
                                                               static_cast<int> (source.mode)));
            target.active = true;

            // Positions are beats in a 4/4 bar, so beat 3.0 is two quarters after the bar line.
            target.startInQuarters = timePositions[juce::jlimit (0, numTimePositions - 1,
                                                                 static_cast<int> (source.position))] - 1.0;

            const auto lengthCount = timeLengthCount (target.mode);
            const auto lengthIndex = juce::jlimit (0, juce::jmax (0, lengthCount - 1),
                                                   static_cast<int> (source.length));
            target.grainInQuarters = static_cast<double> (timeLength48 (target.mode, lengthIndex)) / 12.0;

            target.every = static_cast<int> (everyValues[juce::jlimit (0, 2,
                                                                       static_cast<int> (source.every))]);

            const auto normalised = static_cast<double> (source.speed) / (rangedSteps - 1);

            // Stutter shortens its grain by 1.0 to 2.5; a tape stop brakes over 0.25 to 1.0 of its slot
            // (F-3); scratch is fixed at 2x and does not read this.
            target.speed = target.mode == TimeMode::stutter ? 1.0 + 1.5 * normalised
                                                            : 0.25 + 0.75 * normalised;

            target.smoothSeconds = 0.002 + 0.013 * static_cast<double> (source.smooth) / (rangedSteps - 1);
        }

        // Slot duration runs to the next slot or to the bar line. A tape stop is the one mode allowed past
        // it, because the silence after the brake belongs to the effect (D-15).
        for (int i = 0; i < config.timeSlotCount; ++i)
        {
            auto& target = config.timeSlots[i];
            auto end = 4.0;

            for (int j = 0; j < config.timeSlotCount; ++j)
                if (j != i && config.timeSlots[j].startInQuarters > target.startInQuarters)
                    end = juce::jmin (end, config.timeSlots[j].startInQuarters);

            if (target.mode == TimeMode::tapeStop && juce::approximatelyEqual (end, 4.0))
                end = target.startInQuarters + juce::jmax (target.grainInQuarters, 4.0 - target.startInQuarters);

            target.endInQuarters = end;
        }
    }

    // Publish: fill the buffer this thread owns, then swap it for whatever was waiting, marked fresh.
    // Release ordering, so the audio thread cannot see the new index before the values behind it.
    configs[static_cast<size_t> (writeSlot)] = config;
    writeSlot = published.exchange (writeSlot | freshBit, std::memory_order_release) & slotMask;
}

void ShuffleEngine::beginSwitch (const Config& config, double amount) noexcept
{
    // A swap, not a copy: the chain that was audible keeps every filter state, delay line and envelope it
    // had, and simply stops being the one the host hears (DESIGN.md 11.4).
    std::swap (activeIndex, tailIndex);

    auto& incoming = chains[activeIndex];

    incoming.applyConfig (config);
    incoming.resolveParams (amount);

    // Snapped, not ramped. The crossfade is the only transition that should be audible; a second one
    // inside the incoming chain would run against it and the sum would be neither equal power nor
    // predictable.
    incoming.chain.snapBlends();

    tail.start();
}

void ShuffleEngine::takePublishedConfig() noexcept
{
    // Always swap, even when nothing is new: the slot that comes back is one this thread then owns either
    // way, so the permutation holds, and the fresh bit says whether it is worth applying.
    const auto previous = published.exchange (readSlot, std::memory_order_acquire);
    readSlot = previous & slotMask;

    if ((previous & freshBit) == 0)
        return;

    const auto& config = configs[static_cast<size_t> (readSlot)];

    if (! hasRecipe)
    {
        // Nothing to protect yet, so no fade (D-100).
        chains[activeIndex].applyConfig (config);
        chains[activeIndex].resolveParams (lastAmount);
        chains[activeIndex].chain.snapBlends();
        hasRecipe = true;
        return;
    }

    if (tail.isFading())
    {
        // Held rather than applied: there is no third chain, and dropping the outgoing one mid-fade is a
        // louder click than the one the fade exists to prevent (D-100).
        pending = config;
        hasPending = true;
        return;
    }

    beginSwitch (config, lastAmount);
}

void ShuffleEngine::process (juce::AudioBuffer<float>& buffer, juce::AudioPlayHead* playHead,
                             const PerformanceControls& controls)
{
    // Here, not only in the processor. The processor sets it too, as JUCE convention has it, but the engine
    // is what the tests drive - and without it they render under a floating point environment the plugin
    // never runs in. That is not academic: it showed up as the Analyzer changing the audio it only reads.
    // With denormals computed rather than flushed, the state of the chain's filters differs in the last
    // bits depending on what else has run, and the difference is real but invisible in the shipped
    // configuration. Same class as D-77 and D-78: a test that measures something other than what runs.
    juce::ScopedNoDenormals noDenormals;

    takePublishedConfig();

    const auto numSamples = buffer.getNumSamples();
    const auto fading = tail.isFading();

    auto& active = chains[activeIndex];
    active.setControls (controls);

    if (fading)
        chains[tailIndex].setControls (controls);

    // Amount is different from the four gains: it scales every module parameter, so a change means
    // resolving the recipe again. The resolved values land as smoothing targets, and the per-module mix is
    // smoothed by the chain, so the block-rate staircase never reaches the output as a step.
    const auto amount = juce::jlimit (0.0, 1.0, controls.amount);
    lastAmount = amount;

    if (! juce::approximatelyEqual (amount, active.resolvedAmount))
        active.resolveParams (amount);

    if (needsBlendSnap)
    {
        // The first block knows the Amount the host actually sends; prepare had to guess.
        active.chain.snapBlends();
        needsBlendSnap = false;
    }

    // The outgoing chain follows Amount too, against its own recipe. Freezing it would be simpler and
    // would show up as the tail ignoring an Amount ride for 300 ms.
    if (fading && ! juce::approximatelyEqual (amount, chains[tailIndex].resolvedAmount))
        chains[tailIndex].resolveParams (amount);

    const auto info = clock.processBlock (playHead, numSamples, active.config.swing);

    if (! fading)
    {
        active.chain.process (buffer, info);
        analyzer.process (buffer, numSamples);
        return;
    }

    // Both chains have to see the same input, and the active one writes over it, so the copy comes first.
    auto& tailBuffer = tail.getTailBuffer();
    const auto numChannels = juce::jmin (buffer.getNumChannels(), tailBuffer.getNumChannels());

    for (int channel = 0; channel < numChannels; ++channel)
        juce::FloatVectorOperations::copy (tailBuffer.getWritePointer (channel),
                                           buffer.getReadPointer (channel), numSamples);

    // A view onto the scratch buffer with this block's length. The constructor refers to the pointers it
    // is given; it does not allocate.
    juce::AudioBuffer<float> tailView (tailBuffer.getArrayOfWritePointers(), numChannels, numSamples);

    // The same musical position for both, but each with its own swing: the outgoing recipe swung the way
    // it swung, and a tail that suddenly follows the new recipe's swing would shift under the fade.
    auto tailInfo = info;
    tailInfo.swing = chains[tailIndex].config.swing;

    active.chain.process (buffer, info);
    chains[tailIndex].chain.process (tailView, tailInfo);

    const auto fadeFinished = tail.mix (buffer, numSamples);

    // After the crossfade, not before it: during a shuffle the buffer still lacks the outgoing chain until
    // mix has run, and the walls are meant to show what leaves the plugin.
    analyzer.process (buffer, numSamples);

    if (fadeFinished)
    {
        // The fade is over and that chain is silent. Clearing it here rather than when it is next needed
        // keeps the cost - roughly 2 MB of buffers - out of the block that has to start a new sound.
        chains[tailIndex].reset();

        if (hasPending)
        {
            hasPending = false;
            beginSwitch (pending, amount);
        }
    }

    // Once per block, at the end, so the editor sees the state this block left behind rather than the one
    // it started from.
    publishStatus();
}

} // namespace shufflefx
