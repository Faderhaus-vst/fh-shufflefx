#include "core/Variety.h"

#include <algorithm>

namespace shufflefx::variety
{

namespace
{

/** The parameter that names what kind of module this is, or -1 when the module has none. Time reads its
    first slot's mode instead. */
int typeParamOf (ModuleId m) noexcept
{
    switch (m)
    {
        case ModuleId::gate:       return 0;   // Shape
        case ModuleId::filter:     return 0;   // Type
        case ModuleId::character:  return 0;
        case ModuleId::distortion: return 0;
        case ModuleId::noise:      return 0;
        case ModuleId::space:      return 0;   // Shape
        case ModuleId::modulation: return 0;
        case ModuleId::delay:      return 0;   // Time
        case ModuleId::reverb:     return 0;
        case ModuleId::pitch:      return 0;   // Semitones
        case ModuleId::grain: case ModuleId::tone: case ModuleId::lofi: case ModuleId::motion:
            return colourParam::type;          // which colour effect (D-142)
        case ModuleId::time: case ModuleId::glue: break;
    }

    return -1;
}

void push (Fingerprint& f, std::uint16_t token) noexcept
{
    if (f.count < static_cast<int> (f.tokens.size()))
        f.tokens[static_cast<size_t> (f.count++)] = token;
}

} // namespace

Fingerprint of (const Recipe& recipe) noexcept
{
    Fingerprint f;

    for (int i = 0; i < numEffectModules; ++i)
    {
        const auto m = static_cast<ModuleId> (i);

        if (! recipe.isActive (m))
            continue;

        int kind = 0;

        if (m == ModuleId::time)
            kind = recipe.slotCount > 0 ? recipe.slots[0].mode : 0;
        else if (const auto p = typeParamOf (m); p >= 0)
            kind = recipe.param (m, p);

        if (m == ModuleId::pitch)
            kind /= 3;    // neighbouring intervals are the same idea

        // Two tokens per module: "this module" and "this module of this kind". A shared module of another
        // kind then counts as half a match rather than as nothing or as everything.
        push (f, static_cast<std::uint16_t> (0x1000 + i * 0x40));
        push (f, static_cast<std::uint16_t> (0x1000 + i * 0x40 + 1 + (kind & 0x3F)));
    }

    std::sort (f.tokens.begin(), f.tokens.begin() + f.count);
    f.count = static_cast<int> (std::unique (f.tokens.begin(), f.tokens.begin() + f.count) - f.tokens.begin());
    return f;
}

double distance (const Fingerprint& a, const Fingerprint& b) noexcept
{
    if (a.count == 0 && b.count == 0)
        return 0.0;

    int i = 0, j = 0, shared = 0;

    while (i < a.count && j < b.count)
    {
        const auto x = a.tokens[static_cast<size_t> (i)], y = b.tokens[static_cast<size_t> (j)];

        if (x == y) { ++shared; ++i; ++j; }
        else if (x < y) ++i;
        else ++j;
    }

    const auto unionSize = a.count + b.count - shared;
    return 1.0 - static_cast<double> (shared) / static_cast<double> (juce::jmax (1, unionSize));
}

void History::add (const Fingerprint& f) noexcept
{
    entries[static_cast<size_t> (next)] = f;
    next = (next + 1) % historyLength;
    size = juce::jmin (size + 1, historyLength);
}

double History::nearest (const Fingerprint& f) const noexcept
{
    double best = 1.0;

    for (int i = 0; i < size; ++i)
        best = juce::jmin (best, distance (f, entries[static_cast<size_t> (i)]));

    return best;
}

std::uint32_t pickNext (std::uint32_t current, History& history,
                        const std::function<Fingerprint (std::uint32_t)>& fingerprintFor)
{
    if (history.getSize() == 0)
        history.add (fingerprintFor (current));

    auto candidate = current;
    auto chosen = seed::nextForShuffle (current);
    Fingerprint chosenPrint;
    auto bestDistance = -1.0;

    for (int attempt = 0; attempt < maxCandidates; ++attempt)
    {
        candidate = seed::nextForShuffle (candidate);
        const auto print = fingerprintFor (candidate);
        const auto d = history.nearest (print);

        if (d > bestDistance)
        {
            bestDistance = d;
            chosen = candidate;
            chosenPrint = print;
        }

        if (d >= minimumDistance)
            break;
    }

    history.add (chosenPrint);
    return chosen;
}

} // namespace shufflefx::variety
