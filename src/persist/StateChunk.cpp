#include "persist/StateChunk.h"

#include <cmath>

namespace shufflefx::persist
{

namespace
{

/** Rounds to 6 decimals so that write -> read -> write is byte-identical (see StateChunk.h). */
double canonical (double v) noexcept
{
    if (! std::isfinite (v))
        return 0.0;

    return std::round (v * 1.0e6) / 1.0e6;
}

juce::var moduleOverrideToVar (const ModuleOverride& m)
{
    auto* obj = new juce::DynamicObject();

    if (m.locked)   obj->setProperty ("locked",   true);
    if (m.removed)  obj->setProperty ("removed",  true);
    if (m.added)    obj->setProperty ("added",    true);
    if (m.released) obj->setProperty ("released", true);
    if (m.bypassed) obj->setProperty ("bypassed", true);
    if (m.rerollCount != 0) obj->setProperty ("reroll", m.rerollCount);

    // One-based, so that a file without the entry reads as "no place held" (D-137).
    if (m.place >= 0) obj->setProperty ("place", m.place + 1);

    if (! m.params.empty())
    {
        auto* params = new juce::DynamicObject();

        for (const auto& [id, value] : m.params)   // std::map: sorted, hence canonical order
            params->setProperty (juce::Identifier (id), canonical (value));

        obj->setProperty ("params", juce::var (params));
    }

    return juce::var (obj);
}

juce::var overridesToVar (const Overrides& o)
{
    auto* obj = new juce::DynamicObject();

    juce::Array<juce::var> order;
    for (const auto& id : o.order)
        order.add (id);
    obj->setProperty ("order", juce::var (order));

    auto* modules = new juce::DynamicObject();
    for (const auto& [id, mod] : o.modules)
        modules->setProperty (juce::Identifier (id), moduleOverrideToVar (mod));
    obj->setProperty ("modules", juce::var (modules));

    return juce::var (obj);
}

bool readBool (const juce::DynamicObject& obj, const char* key)
{
    const auto v = obj.getProperty (key);
    return v.isBool() ? static_cast<bool> (v) : false;
}

ModuleOverride readModuleOverride (const juce::var& v)
{
    ModuleOverride m;

    if (auto* obj = v.getDynamicObject())
    {
        m.locked   = readBool (*obj, "locked");
        m.removed  = readBool (*obj, "removed");
        m.added    = readBool (*obj, "added") || readBool (*obj, "restored");   // one thing since D-145
        m.released = readBool (*obj, "released");
        m.bypassed = readBool (*obj, "bypassed");
        m.rerollCount = juce::jmax (0, static_cast<int> (obj->getProperty ("reroll")));
        m.place = juce::jlimit (0, 16, static_cast<int> (obj->getProperty ("place"))) - 1;

        if (auto* params = obj->getProperty ("params").getDynamicObject())
        {
            for (const auto& prop : params->getProperties())
            {
                const auto& value = prop.value;

                if (value.isDouble() || value.isInt() || value.isInt64())
                    m.params[prop.name.toString()] = canonical (static_cast<double> (value));
            }
        }
    }

    return m;
}

Overrides readOverrides (const juce::var& v)
{
    Overrides o;

    if (auto* obj = v.getDynamicObject())
    {
        if (auto* order = obj->getProperty ("order").getArray())
            for (const auto& id : *order)
                if (id.isString())
                    o.order.push_back (id.toString());

        if (auto* modules = obj->getProperty ("modules").getDynamicObject())
            for (const auto& prop : modules->getProperties())
                o.modules[prop.name.toString()] = readModuleOverride (prop.value);
    }

    return o;
}

} // namespace

juce::String toJson (const ChainState& s)
{
    auto* root = new juce::DynamicObject();

    root->setProperty ("version",   ChainState::schemaVersion);
    root->setProperty ("seed",      s.seed);
    root->setProperty ("overrides", overridesToVar (s.overrides));
    root->setProperty ("nextMode",  static_cast<int> (s.nextMode));
    root->setProperty ("instantSpin", s.instantSpin);

    return juce::JSON::toString (juce::var (root), juce::JSON::FormatOptions().withSpacing (juce::JSON::Spacing::multiLine));
}

ParseResult fromJson (const juce::String& json, ChainState& out)
{
    out = ChainState();

    juce::var root;
    const auto parse = juce::JSON::parse (json, root);

    auto* obj = root.getDynamicObject();

    if (parse.failed() || obj == nullptr)
        return ParseResult::malformedJson;

    // Missing version is treated as version 1 (the first shipped schema).
    const auto versionVar = obj->getProperty ("version");
    const int version = (versionVar.isInt() || versionVar.isInt64() || versionVar.isDouble())
                            ? static_cast<int> (versionVar)
                            : 1;

    if (version > ChainState::schemaVersion)
        return ParseResult::unsupportedVersion;

    const ChainState defaults;

    const auto seedVar = obj->getProperty ("seed");
    out.seed      = seedVar.isString() ? seedVar.toString() : defaults.seed;
    out.overrides = readOverrides (obj->getProperty ("overrides"));

    // A chunk from before the style was its own choice (D-145): the seed's, which is what it was then.
    seed::Parsed parsed;
    const auto seedMode = seed::parse (out.seed, parsed) == seed::ParseResult::ok ? seed::modeOf (parsed.value) : defaults.nextMode;
    const auto mode = obj->getProperty ("nextMode");
    out.nextMode = mode.isInt() ? static_cast<Mode> (juce::jlimit (0, 3, static_cast<int> (mode))) : seedMode;
    out.instantSpin = static_cast<bool> (obj->getProperty ("instantSpin"));

    // A version 1 chunk still carries amount, globalMix, inGain, outGain and width. They are deliberately
    // not read: the host owns those values now, and reading them here would fight whatever it restores
    // (D-80). Unknown fields are ignored, which is what makes the old chunk loadable at all.

    return ParseResult::ok;
}

void toMemoryBlock (const ChainState& state, juce::MemoryBlock& dest)
{
    const auto json = toJson (state);
    dest.replaceAll (json.toRawUTF8(), json.getNumBytesAsUTF8());
}

ParseResult fromMemoryBlock (const void* data, int sizeInBytes, ChainState& out)
{
    if (data == nullptr || sizeInBytes <= 0)
    {
        out = ChainState();
        return ParseResult::malformedJson;
    }

    return fromJson (juce::String::fromUTF8 (static_cast<const char*> (data), sizeInBytes), out);
}

} // namespace shufflefx::persist
