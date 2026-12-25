#include "core/Recipe.h"

#include <algorithm>
#include <cmath>

namespace shufflefx
{

std::uint32_t timeCost (const Recipe& recipe) noexcept
{
    if (recipe.slotCount == 0)
        return 0;

    // The most demanding slot sets the cost; a second slot adds a flat surcharge (D-39).
    std::uint32_t cost = 0;

    for (int i = 0; i < recipe.slotCount; ++i)
        cost = std::max (cost, timeModeCost (static_cast<TimeMode> (recipe.slots[i].mode)));

    return cost + (recipe.slotCount > 1 ? 15u : 0u);
}

Range paramRange (const Recipe& recipe, ModuleId module, int index) noexcept
{
    const auto table = paramTable (module);

    if (table.specs == nullptr || index < 0 || index >= table.count)
        return { 0.0, 0.0 };

    const auto& spec = table.specs[index];

    // Three ranges depend on another parameter of the same module.
    if (module == ModuleId::filter && index == 1)
    {
        switch (recipe.param (ModuleId::filter, 0))
        {
            case 0: return { 800.0, 8000.0 };    // LP
            case 1: return {  60.0,  600.0 };    // HP
            default: return { 300.0, 3000.0 };   // BP
        }
    }

    if (module == ModuleId::reverb && index == 2)
    {
        switch (recipe.param (ModuleId::reverb, 0))
        {
            case 0: return { 0.6, 1.8 };         // Room
            case 1: return { 1.0, 3.0 };         // Plate
            default: return { 1.8, 5.0 };        // Hall
        }
    }

    if (module == ModuleId::reverb && index == 4)
        return { 0.0, recipe.param (ModuleId::reverb, 0) == 2 ? 60.0 : 40.0 };

    // Vinyl crackle and static bursts are point events and carry much further than a broadband bed, so
    // they stop 8 dB below the others (F-5).
    if (module == ModuleId::noise && index == 1)
    {
        const auto type = recipe.param (ModuleId::noise, 0);
        return { -40.0, (type == 0 || type == 3) ? -32.0 : -24.0 };
    }

    if (module == ModuleId::delay && index == 5 && recipe.delayMixExtended)
        return { 0.12, 0.65 };                   // D-12, D-147

    return { spec.minimum, spec.maximum };
}

double paramValue (const Recipe& recipe, ModuleId module, int index) noexcept
{
    const auto table = paramTable (module);

    if (table.specs == nullptr || index < 0 || index >= table.count)
        return 0.0;

    const auto& spec = table.specs[index];
    const auto raw = recipe.param (module, index);

    if (spec.kind == ParamKind::choice)
        return static_cast<double> (raw);

    // A value the user set takes the place of the index, because it may lie outside what an index can say.
    const auto& source = recipe.modules[static_cast<int> (module)];

    if (source.hasEdit[index])
        return source.edited[index];

    const auto range = paramRange (recipe, module, index);
    const auto position = static_cast<double> (raw) / static_cast<double> (spec.steps - 1);

    if (spec.mapping == Mapping::logarithmic)
        return std::exp (std::log (range.minimum) + position * (std::log (range.maximum) - std::log (range.minimum)));

    return range.minimum + position * (range.maximum - range.minimum);
}

juce::String paramText (ModuleId module, int index, double value)
{
    const auto table = paramTable (module);

    if (table.specs == nullptr || index < 0 || index >= table.count)
        return {};

    const auto& spec = table.specs[index];

    if (spec.kind == ParamKind::choice)
    {
        const auto option = juce::jlimit (0, spec.steps - 1, static_cast<int> (value));
        return spec.labels[option];
    }

    const juce::String unit { spec.unit };

    // Ranges that live in 0 to 1 (or around 1, like width) read better as percentages. Note that
    // juce::String (double, 0) means "shortest representation", not "no decimals", so round explicitly.
    if (unit == "%" && spec.maximum <= 2.0)
        return juce::String (value * 100.0, 1) + " %";

    if (value >= 1000.0)
        return juce::String (juce::roundToInt (value)) + " " + unit;

    return juce::String (value, value < 10.0 ? 2 : 1) + (unit.isEmpty() ? juce::String() : " " + unit);
}

juce::String paramText (const Recipe& recipe, ModuleId module, int index)
{
    const auto table = paramTable (module);

    if (table.specs == nullptr || index < 0 || index >= table.count)
        return {};

    return paramText (module, index,
                      table.specs[index].kind == ParamKind::choice
                          ? static_cast<double> (recipe.param (module, index))
                          : paramValue (recipe, module, index));
}

} // namespace shufflefx
