#include "dsp/colour/ColourModule.h"

#include <cmath>

namespace shufflefx
{

void ColourModule::prepare (double sampleRate, int maxBlockSize, int)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    processor.prepare (sr, maxBlockSize);
    scratch.setSize (2, juce::jmax (1, maxBlockSize), false, true, false);

    powerCoefficient = 1.0 - std::exp (-1.0 / (1.5 * sr));
    gainCoefficient = 1.0 - std::exp (-1.0 / (0.4 * sr));

    configured = false;
    reconfigure();
    reset();
}

void ColourModule::reset()
{
    processor.reset();
    inPower = outPower = 0.0;
    matchGain = 1.0;
}

void ColourModule::setSeed (std::uint32_t newSeed) noexcept
{
    if (newSeed != seed)
    {
        seed = newSeed;
        configured = false;
        reconfigure();
    }
}

void ColourModule::reconfigure() noexcept
{
    if (configured)
        return;

    processor.configure (effect, seed, juce::jmax (0, lfoShape), juce::jmax (0, lfoRate), juce::jmax (0, lfoPhase));
    configured = true;
}

void ColourModule::setParams (const ModuleParams& p)
{
    const auto whole = [&p] (int index) { return juce::roundToInt (p.value (index)); };

    // Structure: the effect and the curve. Rebaked only when one of them changes - this runs every block,
    // and baking a table per block is work for nothing.
    const auto newEffect = colourFxFor (moduleId, whole (colourParam::type));
    const auto newShape = whole (colourParam::shape);
    const auto newRate = whole (colourParam::rate);
    const auto newPhase = whole (colourParam::phase);

    if (newEffect != effect || newShape != lfoShape || newRate != lfoRate || newPhase != lfoPhase)
    {
        effect = newEffect;
        lfoShape = newShape;
        lfoRate = newRate;
        lfoPhase = newPhase;
        configured = false;
        reconfigure();
    }

    processor.setMacros (p.value (colourParam::a), p.value (colourParam::b), p.value (colourParam::c),
                         p.value (colourParam::depth), whole (colourParam::target));

    root = juce::jlimit (0, 11, whole (colourParam::key));
    scale = whole (colourParam::scale) == 1 ? ColourScale::minor : ColourScale::major;
}

void ColourModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto n = juce::jmin (wet.getNumSamples(), scratch.getNumSamples());
    const auto channels = wet.getNumChannels();

    if (n <= 0 || channels <= 0)
        return;

    auto* outL = wet.getWritePointer (0);
    auto* outR = channels > 1 ? wet.getWritePointer (1) : nullptr;
    auto* l = scratch.getWritePointer (0);
    auto* r = scratch.getWritePointer (1);

    std::copy (outL, outL + n, l);
    std::copy (outR != nullptr ? outR : outL, (outR != nullptr ? outR : outL) + n, r);

    processor.process (l, r, n, clock, 1.0, root, scale);

    // Non-finite output resets the effect and drops this block of it (CLAUDE.md: NaN/Inf is flushed in
    // release). A healthy effect never takes this path; the test suite asserts that.
    bool finite = true;

    for (int i = 0; i < n && finite; ++i)
        finite = std::isfinite (l[i]) && std::isfinite (r[i]);

    if (! finite)
    {
        jassertfalse;
        processor.reset();
        std::fill (l, l + n, 0.0f);
        std::fill (r, r + n, 0.0f);
    }

    for (int i = 0; i < n; ++i)
    {
        const auto inL = static_cast<double> (outL[i]);
        const auto inR = outR != nullptr ? static_cast<double> (outR[i]) : inL;

        // Level match: the effect's output is brought to its input's loudness over 1.5 s, limited to
        // -12 / +6 dB, so a colour changes the sound and not the level (D-141).
        inPower += powerCoefficient * (0.5 * (inL * inL + inR * inR) - inPower);
        outPower += powerCoefficient * (0.5 * (static_cast<double> (l[i]) * l[i] + static_cast<double> (r[i]) * r[i]) - outPower);
        const auto target = juce::jlimit (0.25, 2.0, std::sqrt ((inPower + 1.0e-10) / (outPower + 1.0e-10)));
        matchGain += gainCoefficient * (target - matchGain);

        outL[i] = colourdsp::softCeiling (static_cast<float> (l[i] * matchGain));

        if (outR != nullptr)
            outR[i] = colourdsp::softCeiling (static_cast<float> (r[i] * matchGain));
    }
}

} // namespace shufflefx
