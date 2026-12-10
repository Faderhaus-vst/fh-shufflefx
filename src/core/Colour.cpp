#include "core/Colour.h"

#include <juce_core/juce_core.h>


#include <cmath>

namespace shufflefx
{

namespace
{

// Subtle stays musical and light, Chaos goes wide and strong. The intensity ranges are the former layer's
// ranges at each mode's default Colour (D-141: 35 % + 65 % of Colour), so a mode colours about as much as
// it did with the Colour control where the mode put it. Tuning by ear is still open (D-142).
constexpr ColourModeProfile profiles[4] =
{
    //  intensity     mix          lfo%  lfo depth
    {   0.08, 0.30,   0.25, 0.50,  45,   0.10, 0.35 },   // Subtle
    {   0.21, 0.55,   0.35, 0.70,  85,   0.30, 0.75 },   // Rhythmic
    {   0.35, 0.75,   0.40, 0.75,  70,   0.25, 0.65 },   // Dirty
    {   0.40, 0.80,   0.45, 0.75,  95,   0.35, 0.85 }    // Chaos
};

} // namespace

const ColourModeProfile& colourProfileFor (Mode mode) noexcept
{
    return profiles[static_cast<int> (mode) & 3];
}

namespace colour
{

double noteHz (int pitchClass, int octave) noexcept
{
    const auto midi = 12 * (octave + 1) + ((pitchClass % 12) + 12) % 12;
    return 440.0 * std::pow (2.0, (midi - 69) / 12.0);
}

int chordIntervals (ColourScale scale, int kind, int* out) noexcept
{
    const auto third = scale == ColourScale::minor ? 3 : 4;
    const auto seventh = scale == ColourScale::minor ? 10 : 11;

    switch (kind & 3)
    {
        case 0:  out[0] = 0; out[1] = 7; out[2] = 12; return 3;
        case 1:  out[0] = 0; out[1] = third; out[2] = 7; return 3;
        case 2:  out[0] = 0; out[1] = third; out[2] = 7; out[3] = seventh; return 4;
        default: out[0] = 0; out[1] = 7; out[2] = 12; out[3] = 12 + third; return 4;
    }
}

const char* macroName (ColourFx fx, int which) noexcept
{
    const auto& i = info (fx);
    return which == 0 ? i.paramA : which == 1 ? i.paramB : i.paramC;
}

} // namespace colour
} // namespace shufflefx
