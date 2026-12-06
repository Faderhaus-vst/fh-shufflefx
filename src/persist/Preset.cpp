#include "persist/Preset.h"

#include "persist/StateChunk.h"

#include <cstring>

namespace shufflefx::persist
{

namespace
{

constexpr const char* formatName = "ShuffleFX preset";

} // namespace

juce::String toJson (const Preset& preset)
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty ("format", formatName);
    root->setProperty ("version", Preset::formatVersion);
    root->setProperty ("name", preset.name);

    // The chain as the project stores it, nested as an object rather than as a string, so the file can be
    // read by eye.
    root->setProperty ("chain", juce::JSON::parse (toJson (preset.state)));

    auto parameters = std::make_unique<juce::DynamicObject>();
    parameters->setProperty ("amount", preset.amount);
    parameters->setProperty ("mix", preset.mix);
    parameters->setProperty ("inGain", preset.inGainDb);
    parameters->setProperty ("outGain", preset.outGainDb);
    parameters->setProperty ("width", preset.widthPercent);
    root->setProperty ("parameters", parameters.release());

    juce::Array<juce::var> order;

    for (const auto& id : preset.chainOrder)
        order.add (id);

    root->setProperty ("chainOrder", juce::var (order));

    // **The values bit for bit.** The chain document rounds to six decimals - canonical for a project, and
    // inaudible - but a preset promises the same sound elsewhere, so every stored value is written a second
    // time as the 64 bits of its double, which no JSON reader can round (D-134).
    auto exact = std::make_unique<juce::DynamicObject>();

    for (const auto& [id, entry] : preset.state.overrides.modules)
    {
        if (entry.params.empty())
            continue;

        auto values = std::make_unique<juce::DynamicObject>();

        for (const auto& [name, value] : entry.params)
        {
            juce::int64 bits = 0;
            std::memcpy (&bits, &value, sizeof (bits));
            values->setProperty (juce::Identifier (name), juce::String::toHexString (bits));
        }

        exact->setProperty (juce::Identifier (id), values.release());
    }

    root->setProperty ("exactValues", exact.release());

    return juce::JSON::toString (juce::var (root.release()), false);
}

bool fromJson (const juce::String& json, Preset& out)
{
    juce::var root;

    if (juce::JSON::parse (json, root).failed())
        return false;

    auto* object = root.getDynamicObject();

    if (object == nullptr || object->getProperty ("format").toString() != formatName)
        return false;

    if (static_cast<int> (object->getProperty ("version")) > Preset::formatVersion)
        return false;

    Preset preset;
    preset.name = object->getProperty ("name").toString();

    if (fromJson (juce::JSON::toString (object->getProperty ("chain")), preset.state) != ParseResult::ok)
        return false;

    if (preset.state.seed.isEmpty())
        return false;

    // The exact values replace the rounded ones, where there are any for a stored value.
    if (auto* exact = object->getProperty ("exactValues").getDynamicObject())
        for (auto& [id, entry] : preset.state.overrides.modules)
            if (auto* values = exact->getProperty (juce::Identifier (id)).getDynamicObject())
                for (auto& [name, value] : entry.params)
                {
                    const auto text = values->getProperty (juce::Identifier (name)).toString();

                    if (text.isEmpty())
                        continue;

                    const auto bits = text.getHexValue64();
                    std::memcpy (&value, &bits, sizeof (value));
                }

    const auto read = [] (const juce::var& parameters, const char* key, float fallback, float low, float high)
    {
        const auto value = parameters.getProperty (key, fallback);
        return juce::jlimit (low, high, value.isVoid() ? fallback : static_cast<float> (static_cast<double> (value)));
    };

    const auto parameters = object->getProperty ("parameters");
    preset.amount = read (parameters, "amount", 1.0f, 0.0f, 1.0f);
    preset.mix = read (parameters, "mix", 1.0f, 0.0f, 1.0f);
    preset.inGainDb = read (parameters, "inGain", 0.0f, -24.0f, 12.0f);
    preset.outGainDb = read (parameters, "outGain", 0.0f, -24.0f, 12.0f);
    preset.widthPercent = read (parameters, "width", 100.0f, 0.0f, 200.0f);

    if (const auto* order = object->getProperty ("chainOrder").getArray())
        for (const auto& id : *order)
            preset.chainOrder.push_back (id.toString());

    out = preset;
    return true;
}

std::vector<juce::String> chainOrderOf (const Recipe& recipe)
{
    std::vector<juce::String> ids;

    for (int i = 0; i < recipe.orderLength; ++i)
        if (static_cast<ModuleId> (recipe.order[i]) != ModuleId::glue)
            ids.push_back (info (static_cast<ModuleId> (recipe.order[i])).id);

    return ids;
}

} // namespace shufflefx::persist
