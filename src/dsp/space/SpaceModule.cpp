#include "dsp/space/SpaceModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** Gain at the centre position, computed the same way the process loop computes it so that dividing by it
    at pan amount zero gives exactly one rather than one minus an ulp. A literal would not: nothing
    guarantees that std::cos(pi/4) equals the decimal expansion of it. */
const double centreGain = std::cos (juce::MathConstants<double>::pi * 0.25);
}

void SpaceModule::prepare (double sampleRate, int, int)
{
    const auto rate = sampleRate > 0.0 ? sampleRate : 44100.0;

    width.reset (rate, smoothingSeconds);
    panAmount.reset (rate, smoothingSeconds);

    width.setCurrentAndTargetValue (width.getTargetValue());
    panAmount.setCurrentAndTargetValue (panAmount.getTargetValue());
}

void SpaceModule::reset()
{
    // Nothing accumulates: both the matrix and the pan are functions of the current sample.
}

void SpaceModule::setParams (const ModuleParams& params)
{
    // Indices follow the space table in Recipe.h: 2 Width, 3 Pan amount.
    width.setTargetValue (juce::jlimit (0.0, 2.0, params.value (2)));
    panAmount.setTargetValue (juce::jlimit (0.0, 1.0, params.value (3)));
}

void SpaceModule::setShape (shapes::Shape shape, double curve, double duty, int steps)
{
    shapeTable.bake (shape, curve, duty, steps);
}

void SpaceModule::setTiming (double newCycleInQuarters, double newPhaseOffset) noexcept
{
    cycleInQuarters = newCycleInQuarters > 0.0 ? newCycleInQuarters : 1.0;
    phaseOffset = newPhaseOffset;
}

SpaceModule::PanGains SpaceModule::gainsFor (double position, PanLaw law) noexcept
{
    const auto p = juce::jlimit (-1.0, 1.0, position);

    if (law == PanLaw::linear)
        return { 0.5 * (1.0 - p), 0.5 * (1.0 + p) };     // the wrong law, kept for the probe

    // Equal power: the sum of the squares is one at every position, so a movement over the bar does not
    // dip in the middle. Linear does, by 3 dB, and that dip is audible as pumping in time with the shape.
    const auto angle = (p + 1.0) * juce::MathConstants<double>::pi * 0.25;

    return { std::cos (angle), std::sin (angle) };
}

void SpaceModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = wet.getNumChannels();

    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (numChannels < 2)
    {
        // One channel has neither a side signal nor a stereo image. Advancing the smoothing keeps the
        // module in step with the rest of the chain rather than freezing where it stood.
        width.skip (numSamples);
        panAmount.skip (numSamples);
        return;
    }

    auto* left = wet.getWritePointer (0);
    auto* right = wet.getWritePointer (1);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto w = width.getNextValue();
        const auto amount = panAmount.getNextValue();

        // Width first: mid/side, stretch the side, back again. At w == 1 this is the identity, exactly,
        // because M + S == L and M - S == R algebraically.
        const auto mid = 0.5 * (static_cast<double> (left[i]) + static_cast<double> (right[i]));
        const auto side = 0.5 * (static_cast<double> (left[i]) - static_cast<double> (right[i])) * w;

        auto l = mid + side;
        auto r = mid - side;

        // Then the pan, from the shape at this sample's song position. Both channels see the same step.
        const auto shapeValue = static_cast<double> (shapeTable.at (clock.cyclePhaseAt (i, cycleInQuarters,
                                                                                        phaseOffset)));
        const auto gains = gainsFor ((2.0 * shapeValue - 1.0) * amount, panLaw);

        // Referenced to the centre, so pan amount zero leaves the level alone instead of dropping 3 dB.
        // The sum of the squares stays constant across the movement either way; this only chooses where
        // unity sits, and it has to sit at the centre or Amount zero would not be neutral.
        left[i] = static_cast<float> (l * gains.left / centreGain);
        right[i] = static_cast<float> (r * gains.right / centreGain);
    }
}

} // namespace shufflefx
