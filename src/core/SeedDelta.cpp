#include "core/SeedDelta.h"

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"

#include <cmath>

namespace shufflefx::delta
{

namespace
{

constexpr int versionBits  = 3;
constexpr int maskBits     = 4;
constexpr int checksumBits = 5;
constexpr int valueBits    = 12;      ///< D-117, point three
constexpr int slotValueBits = 10;
/** Up to format 3 a string carried 63 values, three slot fields and ten places. Eight reels with everything
    on hold are 120 values, and the rest was cut off without a word (D-145). */
constexpr int paramCountBitsIn (int version) noexcept { return version >= 4 ? 8 : 6; }
constexpr int slotCountBitsIn (int version) noexcept  { return version >= 4 ? 4 : 2; }

constexpr int structureSection = 1 << 3;
constexpr int paramSection     = 1 << 2;
constexpr int slotSection      = 1 << 1;
constexpr int orderSection     = 1 << 0;

/** Time and Glue aside, the modules that can be added or removed - the ten the structure mask covers. */
constexpr int structuralModules = numModules - 1;

const char* const slotFieldNames[] = { "mode", "position", "length", "every", "speed", "smooth" };
constexpr int numSlotFields = 6;

/** Bits out, most significant first. The buffer is a vector of bools rather than a packed integer because
    a delta is longer than 64 bits and this code runs when a user presses Copy, not per sample. */
class BitWriter
{
public:
    void write (std::uint32_t value, int bits)
    {
        for (int i = bits - 1; i >= 0; --i)
            data.push_back (((value >> i) & 1u) != 0u);
    }

    const std::vector<bool>& bits() const noexcept { return data; }
    int size() const noexcept { return static_cast<int> (data.size()); }

private:
    std::vector<bool> data;
};

class BitReader
{
public:
    explicit BitReader (std::vector<bool> source) : data (std::move (source)) {}

    /** Reads `bits`, or reports that they were not there. A reader that returned zeros at the end would
        turn a truncated delta into a plausible chain. */
    bool read (int bits, std::uint32_t& out) noexcept
    {
        if (position + bits > static_cast<int> (data.size()))
            return false;

        out = 0;

        for (int i = 0; i < bits; ++i)
            out = (out << 1) | (data[static_cast<size_t> (position++)] ? 1u : 0u);

        return true;
    }

    int remaining() const noexcept { return static_cast<int> (data.size()) - position; }

private:
    std::vector<bool> data;
    int position = 0;
};

/** The five check bits: `fnv1a64` over the payload, byte by byte, padded with zeros. The same hash the
    sub-seeds use, so there is one hash in this project and not two. */
std::uint32_t checksumFor (const std::vector<bool>& payload)
{
    std::uint64_t hash = 0xcbf29ce484222325ull;

    for (size_t i = 0; i < payload.size(); i += 8)
    {
        std::uint8_t byte = 0;

        for (size_t bit = 0; bit < 8 && i + bit < payload.size(); ++bit)
            byte = static_cast<std::uint8_t> ((static_cast<unsigned> (byte) << 1)
                                                  | (payload[i + bit] ? 1u : 0u));

        hash = (hash ^ byte) * 0x100000001b3ull;
    }

    return static_cast<std::uint32_t> (hash & 0x1Fu);
}

juce::String toBase32 (const std::vector<bool>& payload)
{
    juce::String text;

    for (size_t i = 0; i < payload.size(); i += 5)
    {
        std::uint32_t digit = 0;

        for (size_t bit = 0; bit < 5; ++bit)
            digit = (digit << 1) | (i + bit < payload.size() && payload[i + bit] ? 1u : 0u);

        text << seed::alphabet[digit];
    }

    return text;
}

bool fromBase32 (const juce::String& text, std::vector<bool>& out)
{
    out.clear();

    for (int i = 0; i < text.length(); ++i)
    {
        const auto digit = seed::decodeCharacter (text[i]);

        if (digit < 0)
            return false;

        for (int bit = 4; bit >= 0; --bit)
            out.push_back (((digit >> bit) & 1) != 0);
    }

    return true;
}

/** Where a value sits inside a range, 0 to 1, on the axis the parameter is drawn on. The same mapping the
    panel uses; it lives here because the encoding depends on it. */
double positionIn (Range range, double value, bool logarithmic) noexcept
{
    if (logarithmic && range.minimum > 0.0 && value > 0.0)
        return juce::jlimit (0.0, 1.0, std::log (value / range.minimum)
                                           / std::log (range.maximum / range.minimum));

    if (range.maximum <= range.minimum)
        return 0.0;

    return juce::jlimit (0.0, 1.0, (value - range.minimum) / (range.maximum - range.minimum));
}

double valueAt (Range range, double position, bool logarithmic) noexcept
{
    if (logarithmic && range.minimum > 0.0)
        return range.minimum * std::pow (range.maximum / range.minimum, position);

    return range.minimum + position * (range.maximum - range.minimum);
}

/** How many options a choice had in an older delta format, or 0 when it has always had today's count.

    Options are only ever appended, with weight 0, so a seed keeps its sound; a delta quantises the index
    over the list as it was when the string was written (D-134, D-135). */
int optionsInVersion (const ParamSpec& spec, int version) noexcept
{
    if (spec.kind != ParamKind::choice)
        return 0;

    if (version <= 1 && spec.labels == rateLabels)       return numGeneratorRates;
    if (version <= 2 && spec.labels == filterTypeLabels) return numGeneratorFilterTypes;
    if (version <= 2 && spec.labels == modRateLabels)    return numGeneratorModRates;
    if (version <= 2 && spec.labels == delayTimeLabels)  return numGeneratorDelayTimes;

    return 0;
}

} // namespace

Range editRange (const Recipe& recipe, ModuleId module, int index) noexcept
{
    const auto table = paramTable (module);

    if (table.specs == nullptr || index < 0 || index >= table.count)
        return { 0.0, 1.0 };

    const auto& spec = table.specs[index];

    if (spec.kind != ParamKind::ranged)
        return { 0.0, static_cast<double> (juce::jmax (1, spec.steps - 1)) };

    const auto drawn = paramRange (recipe, module, index);

    // An octave either way where the axis is logarithmic - that is what "wider" means on a frequency.
    if (spec.mapping == Mapping::logarithmic)
        return { drawn.minimum * 0.5, drawn.maximum * 2.0 };

    // A percentage has ends of its own, and they are the interesting ones: nothing and everything. Taken
    // as a union with what was drawn, not as a replacement - Space's Width is drawn from 1.0 to 1.4, and an
    // edit range of 0 to 1 would have excluded values the generator itself produces.
    if (juce::String (spec.unit) == "%")
        return { juce::jmin (0.0, drawn.minimum), juce::jmax (1.0, drawn.maximum) };

    const auto span = drawn.maximum - drawn.minimum;
    auto lower = drawn.minimum - span * 0.5;

    // A parameter the generator never takes below zero does not get a negative end out of this rule -
    // a predelay of minus twenty milliseconds is not a wider range, it is a wrong one.
    if (drawn.minimum >= 0.0)
        lower = juce::jmax (0.0, lower);

    return { lower, drawn.maximum + span * 0.5 };
}

/** What the string has to say about the chain itself (D-145): the modules that play although the seed alone
    does not draw them, and the ones it draws that do not. Read from the two chains and not from the flags -
    a held reel after a spin is such a module too, and a string that left it out named another chain. */
Overrides structureOf (const Recipe& generated)
{
    const auto plain = RecipeGenerator::generate (generated.seed);
    Overrides result;

    for (int m = 0; m < numEffectModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);

        if (generated.isActive (module) && ! plain.isActive (module))
            result.modules[info (module).id].added = true;
        else if (! generated.isActive (module) && plain.isActive (module))
            result.modules[info (module).id].removed = true;
    }

    return result;
}

/** The chain the decoder starts from: the seed with that structure and nothing else. Everything the string
    says about values and order is said against this one, on both sides. */
Recipe contextFor (std::uint32_t seedValue, const Overrides& structure)
{
    return RecipeGenerator::generate (seedValue, overrides::locksFor (structure, Recipe {}));
}

juce::String encode (const Recipe& rolled, const Overrides& stored, int asVersion)
{
    // With the hand order and the held places in it, whether or not the caller already put them there.
    auto generated = rolled;
    overrides::applyOrder (generated, stored);

    // A re-roll is resolved into plain values here (D-117): the counter is version-dependent and a shared
    // seed must sound the same after a generator bump. `applyTo` is what knows how to resolve it, and it
    // is the same function the engine goes through.
    const auto resolved = overrides::applyTo (generated, stored);
    const auto structure = structureOf (generated);
    const auto base = contextFor (generated.seed, structure);

    struct ParamEntry { int module, param; double value; };
    struct SlotEntry { int slot, field; std::uint32_t value; };

    std::vector<ParamEntry> params;
    std::vector<SlotEntry> slots;

    std::uint32_t added = 0, removed = 0;

    for (int m = 0; m < numModules; ++m)
    {
        const auto module = static_cast<ModuleId> (m);

        if (const auto found = structure.modules.find (juce::String (info (module).id)); found != structure.modules.end())
        {
            if (found->second.added)   added |= 1u << m;
            if (found->second.removed) removed |= 1u << m;
        }

        // Not `resolved`: a bypassed module is inactive there and still has its values (D-29.4).
        if (! generated.isActive (module))
            continue;

        if (module == ModuleId::time)
        {
            // The number of slots first: the fields of a second one need it to be there.
            if (resolved.slotCount != base.slotCount && asVersion >= 4)
                slots.push_back ({ 0, numSlotFields, resolved.slotCount });

            // Every slot field that differs from what the seed drew. A re-rolled Time is covered by the
            // same comparison, because `resolved` already carries the re-rolled slots.
            for (int slot = 0; slot < resolved.slotCount; ++slot)
            {
                const auto& now = resolved.slots[slot];
                const auto& seeded = base.slots[slot];

                const std::uint32_t nowValues[]    = { now.mode, now.position, now.length,
                                                       now.every, now.speed, now.smooth };
                const std::uint32_t seededValues[] = { seeded.mode, seeded.position, seeded.length,
                                                       seeded.every, seeded.speed, seeded.smooth };

                for (int field = 0; field < numSlotFields; ++field)
                    if (nowValues[field] != seededValues[field])
                        slots.push_back ({ slot, field, nowValues[field] });
            }

            continue;
        }

        const auto table = paramTable (module);

        for (int p = 0; p < table.count; ++p)
        {
            const auto isChoice = table.specs[p].kind == ParamKind::choice;

            const auto now = isChoice ? static_cast<double> (resolved.param (module, p))
                                      : paramValue (resolved, module, p);
            const auto seeded = isChoice ? static_cast<double> (base.param (module, p))
                                         : paramValue (base, module, p);

            if (! juce::exactlyEqual (now, seeded))
                params.push_back ({ m, p, now });
        }
    }

    std::vector<int> order;

    for (int i = 0; i < generated.orderLength; ++i)
        if (i >= base.orderLength || generated.order[i] != base.order[i])
        {
            for (int k = 0; k < generated.orderLength; ++k)
                if (static_cast<ModuleId> (generated.order[k]) != ModuleId::glue)
                    order.push_back (generated.order[k]);

            break;
        }

    if (params.empty() && slots.empty() && order.empty() && added == 0 && removed == 0)
        return {};

    BitWriter writer;
    writer.write (static_cast<std::uint32_t> (asVersion), versionBits);

    std::uint32_t mask = 0;

    if (added != 0 || removed != 0) mask |= structureSection;
    if (! params.empty())           mask |= paramSection;
    if (! slots.empty())            mask |= slotSection;
    if (! order.empty())            mask |= orderSection;

    writer.write (mask, maskBits);

    if ((mask & structureSection) != 0)
    {
        writer.write (added, structuralModules);
        writer.write (removed, structuralModules);
    }

    if ((mask & paramSection) != 0)
    {
        const auto most = static_cast<size_t> ((1 << paramCountBitsIn (asVersion)) - 1);
        writer.write (static_cast<std::uint32_t> (juce::jmin (most, params.size())), paramCountBitsIn (asVersion));

        // The range of a ranged value can depend on a choice of the same module - a reverb's decay on its
        // type. The decoder only knows the choices that travel, in this order, so the range is read from the
        // generated recipe with exactly those choices written in, on both sides. Reading it from the plain
        // generated recipe clipped a decay whose type a re-roll had changed (found with D-142).
        auto context = base;

        for (size_t i = 0; i < params.size() && i < most; ++i)
        {
            const auto& entry = params[i];
            const auto module = static_cast<ModuleId> (entry.module);
            const auto& spec = paramTable (module).specs[entry.param];

            // An older format is written only by the compatibility tests: over the shorter list it knew.
            const auto oldCount = optionsInVersion (spec, asVersion);
            const auto range = oldCount > 0 ? Range { 0.0, static_cast<double> (oldCount - 1) }
                                            : editRange (context, module, entry.param);

            if (spec.kind == ParamKind::choice)
                context.modules[entry.module].params[entry.param] =
                    static_cast<std::uint16_t> (juce::jlimit (0, spec.steps - 1, juce::roundToInt (entry.value)));
            const auto logarithmic = spec.kind == ParamKind::ranged
                                  && spec.mapping == Mapping::logarithmic;

            const auto quantised = juce::roundToInt (positionIn (range, entry.value, logarithmic)
                                                         * ((1 << valueBits) - 1));

            writer.write (static_cast<std::uint32_t> (entry.module), 4);
            writer.write (static_cast<std::uint32_t> (entry.param), 4);
            writer.write (static_cast<std::uint32_t> (juce::jlimit (0, (1 << valueBits) - 1, quantised)),
                          valueBits);
        }
    }

    if ((mask & slotSection) != 0)
    {
        const auto most = static_cast<size_t> ((1 << slotCountBitsIn (asVersion)) - 1);
        writer.write (static_cast<std::uint32_t> (juce::jmin (most, slots.size())), slotCountBitsIn (asVersion));

        for (size_t i = 0; i < slots.size() && i < most; ++i)
        {
            writer.write (static_cast<std::uint32_t> (slots[i].slot), 1);
            writer.write (static_cast<std::uint32_t> (slots[i].field), 3);
            writer.write (juce::jlimit (0u, (1u << slotValueBits) - 1u, slots[i].value), slotValueBits);
        }
    }

    if ((mask & orderSection) != 0)
    {
        // Four bits are fifteen places, and there are fifteen modules besides Glue.
        writer.write (static_cast<std::uint32_t> (order.size()), 4);

        for (const auto m : order)
            writer.write (static_cast<std::uint32_t> (m), 4);
    }

    auto payload = writer.bits();

    // **Padded before the checksum, not after it.** Base32 works in fives, so a payload that is not a
    // multiple of five gets filled up somewhere - and if that happens after the checksum, the decoder
    // reads the padding as the checksum and every round trip fails. Filling up first means the last five
    // bits of the string are always the check bits, whatever the payload's length.
    while (payload.size() % 5 != 0)
        payload.push_back (false);

    const auto check = checksumFor (payload);

    for (int i = checksumBits - 1; i >= 0; --i)
        payload.push_back (((check >> i) & 1u) != 0u);

    return toBase32 (payload);
}

ParseResult decode (const juce::String& body, const Recipe& generated, Overrides& out)
{
    std::vector<bool> payload;

    if (! fromBase32 (body, payload))
        return ParseResult::badCharacter;

    if (static_cast<int> (payload.size()) < versionBits + maskBits + checksumBits)
        return ParseResult::badLength;

    // The checksum covers everything before it. The trailing padding to a multiple of five is not part of
    // the payload, so it is cut before the hash - the encoder hashed the same bits.
    std::vector<bool> withoutCheck (payload.begin(), payload.end() - checksumBits);
    std::uint32_t stated = 0;

    for (int i = 0; i < checksumBits; ++i)
        stated = (stated << 1) | (payload[payload.size() - checksumBits + static_cast<size_t> (i)] ? 1u : 0u);

    BitReader reader (withoutCheck);

    std::uint32_t version = 0, mask = 0;

    if (! reader.read (versionBits, version) || ! reader.read (maskBits, mask))
        return ParseResult::badLength;

    // Older versions are still read: they differ only in how many options a choice was quantised over
    // (D-134, D-135).
    if (version < 1 || static_cast<int> (version) > formatVersion)
        return ParseResult::badVersion;

    if ((mask & structureSection) != 0)
    {
        std::uint32_t added = 0, removed = 0;

        if (! reader.read (structuralModules, added) || ! reader.read (structuralModules, removed))
            return ParseResult::badLength;

        for (int m = 0; m < structuralModules; ++m)
        {
            const auto id = juce::String (info (static_cast<ModuleId> (m)).id);

            if ((added & (1u << m)) != 0)   out.modules[id].added = true;
            if ((removed & (1u << m)) != 0) out.modules[id].removed = true;
        }
    }

    if ((mask & paramSection) != 0)
    {
        std::uint32_t count = 0;

        if (! reader.read (paramCountBitsIn (static_cast<int> (version)), count))
            return ParseResult::badLength;

        auto context = generated;     // the same context the encoder used, see there

        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t moduleIndex = 0, paramIndex = 0, quantised = 0;

            if (! reader.read (4, moduleIndex) || ! reader.read (4, paramIndex)
                || ! reader.read (valueBits, quantised))
                return ParseResult::badLength;

            if (static_cast<int> (moduleIndex) >= numModules)
                return ParseResult::badField;

            const auto module = static_cast<ModuleId> (moduleIndex);
            const auto table = paramTable (module);

            if (static_cast<int> (paramIndex) >= table.count)
                return ParseResult::badField;

            const auto& spec = table.specs[paramIndex];
            // An older delta knew fewer options, and its positions span that shorter list.
            const auto oldCount = optionsInVersion (spec, static_cast<int> (version));
            const auto range = oldCount > 0 ? Range { 0.0, static_cast<double> (oldCount - 1) }
                                            : editRange (context, module, static_cast<int> (paramIndex));
            const auto logarithmic = spec.kind == ParamKind::ranged
                                  && spec.mapping == Mapping::logarithmic;

            const auto position = static_cast<double> (quantised) / ((1 << valueBits) - 1);
            auto value = valueAt (range, position, logarithmic);

            // A choice is an option index, and it is rounded rather than interpolated.
            if (spec.kind == ParamKind::choice)
            {
                value = juce::jlimit (0.0, static_cast<double> (spec.steps - 1), std::round (value));
                context.modules[moduleIndex].params[paramIndex] = static_cast<std::uint16_t> (value);
            }

            out.modules[info (module).id].params[spec.name] = value;
        }
    }

    if ((mask & slotSection) != 0)
    {
        std::uint32_t count = 0;

        if (! reader.read (slotCountBitsIn (static_cast<int> (version)), count))
            return ParseResult::badLength;

        for (std::uint32_t i = 0; i < count; ++i)
        {
            std::uint32_t slot = 0, field = 0, value = 0;

            if (! reader.read (1, slot) || ! reader.read (3, field)
                || ! reader.read (slotValueBits, value))
                return ParseResult::badLength;

            if (static_cast<int> (field) == numSlotFields && version >= 4)
            {
                out.modules["time"].params["slots"] = value;
                continue;
            }

            if (static_cast<int> (field) >= numSlotFields)
                return ParseResult::badField;

            out.modules["time"].params["slot" + juce::String (slot) + "."
                                           + slotFieldNames[field]] = value;
        }
    }

    if ((mask & orderSection) != 0)
    {
        std::uint32_t length = 0;

        if (! reader.read (4, length))
            return ParseResult::badLength;

        out.order.clear();

        for (std::uint32_t i = 0; i < length; ++i)
        {
            std::uint32_t moduleIndex = 0;

            if (! reader.read (4, moduleIndex))
                return ParseResult::badLength;

            if (static_cast<int> (moduleIndex) >= numModules)
                return ParseResult::badField;

            out.order.push_back (info (static_cast<ModuleId> (moduleIndex)).id);
        }
    }

    // Checked last, so that a corrupt delta reports what is wrong with it rather than only that it is.
    if (checksumFor (withoutCheck) != stated)
        return ParseResult::badChecksum;

    return ParseResult::ok;
}

juce::String toString (std::uint32_t seedValue, const Recipe& generated, const Overrides& stored,
                     int asVersion)
{
    const auto body = encode (generated, stored, asVersion);
    // The seed keeps the generator version it was drawn with (D-141): a "V5-" seed with edits stays "V5-".
    const auto text = seed::toString (seedValue, generated.generatorVersion);

    return body.isEmpty() ? text : text + "*" + body;
}

seed::ParseResult fromString (const juce::String& text, Parsed& out, ParseResult& deltaResult)
{
    deltaResult = ParseResult::ok;
    out = {};

    const auto trimmed = text.trim();
    const auto star = trimmed.indexOfChar ('*');

    const auto seedText = star < 0 ? trimmed : trimmed.substring (0, star);
    const auto body = star < 0 ? juce::String() : trimmed.substring (star + 1);

    seed::Parsed parsed;
    const auto result = seed::parse (seedText, parsed);

    if (result != seed::ParseResult::ok)
        return result;

    out.seedValue = parsed.value;
    out.generatorVersion = parsed.generatorVersion;

    if (body.isEmpty())
        return seed::ParseResult::ok;

    out.hadDelta = true;

    // Two passes, and the order is the point: the structure section decides which modules the chain has,
    // so it is read first and the recipe is generated from it. Everything after that quantises against
    // ranges that depend on the recipe, and the encoder used exactly this one.
    Overrides structure;
    deltaResult = decode (body, RecipeGenerator::generate (out.seedValue), structure);

    if (deltaResult != ParseResult::ok)
        return seed::ParseResult::ok;

    Overrides locksOnly;

    for (const auto& [id, entry] : structure.modules)
        if (entry.added || entry.removed)
        {
            locksOnly.modules[id].added = entry.added;
            locksOnly.modules[id].removed = entry.removed;
        }

    const auto recipe = contextFor (out.seedValue, locksOnly);

    out.overrides = {};
    deltaResult = decode (body, recipe, out.overrides);

    return seed::ParseResult::ok;
}

} // namespace shufflefx::delta
