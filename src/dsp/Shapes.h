#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <cmath>

/** The eight shape archetypes as a baked table (DESIGN.md 6, D-63).

    The formulas are frozen: a curve decides what a seed sounds like, so changing a direction here changes
    every existing seed. Baked once per parameter change, read per sample, never allocated in process. */
namespace shufflefx::shapes
{

enum class Shape : std::uint8_t
{
    rampDown, rampUp, pulse, sine, staircase, doubleHit, offbeat, swing
};

inline constexpr int tableSize = 256;

/** Raw archetype value at phase `p` in [0, 1). Result in [0, 1]. */
inline double evaluate (Shape shape, double p, double curve, double duty, int steps) noexcept
{
    p = p - std::floor (p);

    switch (shape)
    {
        case Shape::rampDown:  return std::pow (1.0 - p, curve);
        case Shape::rampUp:    return std::pow (p, curve);
        case Shape::pulse:     return p < duty ? 1.0 : 0.0;
        case Shape::sine:      return 0.5 + 0.5 * std::cos (juce::MathConstants<double>::twoPi * p);

        case Shape::staircase:
        {
            const auto n = juce::jmax (2, steps);
            const auto step = std::floor (p * n);
            return 1.0 - step / (n - 1.0);
        }

        case Shape::doubleHit:
        {
            // Two short raised-cosine dips, so the drop has no corner to click on.
            const auto halfWidth = juce::jmax (0.02, duty * 0.5) * 0.5;
            double value = 1.0;

            for (double centre : { 0.25, 0.75 })
            {
                auto distance = std::abs (p - centre);
                distance = juce::jmin (distance, 1.0 - distance);      // wrap around the cycle

                if (distance < halfWidth)
                    value -= 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * distance / halfWidth);
            }

            return juce::jlimit (0.0, 1.0, value);
        }

        case Shape::offbeat:
        {
            // Open on the beat, closed between: a gate wants the offbeats cut out, not held open.
            const auto doubled = p * 2.0;
            return (doubled - std::floor (doubled)) < 0.5 ? 1.0 : 0.0;
        }

        case Shape::swing:
            // A sixth, not a third. A third is a full triplet and reads as a shifted bar rather than as
            // groove; a sixth sits at a light shuffle, which is what the global swing range asks for.
            return 0.5 + 0.5 * std::cos (juce::MathConstants<double>::twoPi * (p - 1.0 / 6.0));
    }

    return 1.0;
}

/** A baked curve. Rebuilt only when a shape parameter changes, then read per sample. */
class ShapeTable
{
public:
    ShapeTable() { bake (Shape::rampDown, 1.0, 0.5, 3); }

    /** Bakes the curve. `smooth` is a fraction of the cycle and rounds the corners with a centred,
        circular moving average (D-81) - centred because a shaper that arrives late is worse than one that
        arrives hard, and circular because a window that stops at the edge turns a periodic curve into one
        with a step at phase zero, which is a click exactly once per cycle. */
    void bake (Shape shape, double curve, double duty, int steps, double smooth = 0.0) noexcept
    {
        const auto safeCurve = juce::jlimit (0.1, 8.0, curve);
        const auto safeDuty = juce::jlimit (0.01, 0.99, duty);

        for (int i = 0; i < tableSize; ++i)
            table[static_cast<size_t> (i)] =
                static_cast<float> (evaluate (shape, static_cast<double> (i) / tableSize, safeCurve, safeDuty, steps));

        smoothCircular (juce::jlimit (0.0, 1.0, smooth));

        // One extra point so interpolation at the end wraps without a branch. For a shape that does not
        // start where it ends - the two ramps and the staircase - this makes the last 1/256 of the cycle
        // the reset edge, interpolating from the final value back to the first. That is what an LFO has to
        // do, and interpolating it is gentler than jumping, but it means the very end of the cycle is
        // already on the way back.
        table[static_cast<size_t> (tableSize)] = table[0];
    }

    /** Centred circular moving average over the table. Stack only, no allocation, so it stays usable from
        the audio thread where the configuration is applied. */
    void smoothCircular (double fraction) noexcept
    {
        const auto width = static_cast<int> (std::lround (fraction * tableSize));

        if (width < 2)
            return;

        float source[tableSize];

        for (int i = 0; i < tableSize; ++i)
            source[i] = table[static_cast<size_t> (i)];

        const auto half = width / 2;

        for (int i = 0; i < tableSize; ++i)
        {
            double sum = 0.0;

            for (int k = 0; k < width; ++k)
            {
                auto index = (i - half + k) % tableSize;

                if (index < 0)
                    index += tableSize;

                sum += source[index];
            }

            table[static_cast<size_t> (i)] = static_cast<float> (sum / width);
        }

        table[static_cast<size_t> (tableSize)] = table[0];
    }

    /** Linear interpolation at phase `p` in [0, 1). */
    float at (double p) const noexcept
    {
        p = p - std::floor (p);

        const auto position = p * tableSize;
        const auto index = static_cast<int> (position);
        const auto fraction = static_cast<float> (position - index);

        const auto a = table[static_cast<size_t> (index)];
        const auto b = table[static_cast<size_t> (index + 1)];

        return a + (b - a) * fraction;
    }

private:
    std::array<float, tableSize + 1> table {};
};

/** What a shaper does to a value: `value · (1 - depth + depth · curve)` (D-127, DSP_NOTES 17).

    **Depth is the excursion, not the value.** At depth 0 the result is the value untouched, bit for bit,
    which is what makes "the shape is always there and waits" true rather than approximately true. At the
    top of the curve the value is also untouched; a shaper only ever takes away, so a rolled mix stays the
    ceiling it was drawn as.

    One function rather than the same line in four places - the chain applies it to a mix, and Distortion,
    Noise and Modulation apply it to a parameter of their own. Four copies of a formula are four chances
    for one of them to drift. */
inline double applyDepth (double value, double depth, double curve) noexcept
{
    return value * (1.0 - depth + depth * curve);
}

} // namespace shufflefx::shapes
