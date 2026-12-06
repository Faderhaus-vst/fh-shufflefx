/*  Reading tools for the generator. Neither is a test: they exist so a person can look at what the
    generator actually produces before any of it is frozen (TASKS.md Phase 2).

    Usage:
        ShuffleFX_tools dump <seed> [<seed> ...]     one recipe per seed, readable
        ShuffleFX_tools sample <count>               `count` recipes spread across all four modes
        ShuffleFX_tools stats <count>                module and rule statistics per mode
*/

#include <juce_core/juce_core.h>

#include "core/Hash.h"
#include "core/RecipeGenerator.h"

using namespace shufflefx;

namespace
{

juce::String pad (const juce::String& text, int width)
{
    return text.paddedRight (' ', width);
}

void dumpRecipe (const Recipe& recipe)
{
    juce::String out;

    out << "=== " << seed::toString (recipe.seed) << "   mode " << toString (recipe.mode)
        << "   budget " << static_cast<int> (recipe.budgetUsed) << "/"
        << static_cast<int> (RecipeGenerator::limitsFor (recipe.mode).budget)
        << "   swing ";

    out << juce::String (static_cast<double> (recipe.swing) / (rangedSteps - 1) * 18.0, 1) << " %\n";

    out << "    chain: ";

    for (int i = 0; i < recipe.orderLength; ++i)
        out << (i > 0 ? " > " : "") << info (static_cast<ModuleId> (recipe.order[i])).displayName;

    out << "\n";

    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto m = static_cast<ModuleId> (recipe.order[i]);

        if (m == ModuleId::glue)
        {
            out << "    " << pad ("Glue", 12) << "always on, width and autogain are performance controls\n";
            continue;
        }

        out << "    " << pad (info (m).displayName, 12);

        if (m == ModuleId::time)
        {
            out << "slots " << static_cast<int> (recipe.slotCount) << "\n";

            for (int s = 0; s < recipe.slotCount; ++s)
            {
                const auto& slot = recipe.slots[s];
                const auto slotMode = static_cast<TimeMode> (slot.mode);

                out << "        slot " << (s + 1) << ": " << pad (timeModeLabels[slot.mode], 10)
                    << " at beat " << juce::String (timePositions[slot.position], 2)
                    << ", length " << juce::String (static_cast<double> (timeLength48 (slotMode, slot.length)) / 12.0, 3) << " beats"
                    << ", every " << everyLabels[slot.every];

                if (slotMode == TimeMode::stutter)
                {
                    out << ", accel " << juce::String (1.0 + 1.5 * slot.speed / (rangedSteps - 1.0), 2) << "x";
                }
                else if (slotMode == TimeMode::tapeStop)
                {
                    // A fraction of the slot rather than a duration, so it fits at any tempo (F-3).
                    const auto fraction = 0.25 + 0.75 * slot.speed / (rangedSteps - 1.0);
                    const auto nextBeat = (s + 1 < recipe.slotCount) ? timePositions[recipe.slots[s + 1].position] : 5.0;
                    const auto slotBeats = nextBeat - timePositions[slot.position];

                    out << ", brake " << juce::String (fraction, 2) << " of slot ("
                        << juce::String (juce::roundToInt (fraction * slotBeats * 500.0)) << " ms at 120 BPM)";
                }

                out << ", smooth " << juce::String (2.0 + 13.0 * slot.smooth / (rangedSteps - 1.0), 1) << " ms\n";
            }

            continue;
        }

        const auto table = paramTable (m);

        for (int p = 0; p < table.count; ++p)
        {
            // Values that only apply to another variant would be noise in the listing.
            const juce::String name { table.specs[p].name };

            if (m == ModuleId::distortion)
            {
                const auto type = recipe.param (m, 0);

                if ((name == "Bits" || name == "Rate") && type != 3) continue;
                if (name == "Freq" && type != 4) continue;
            }

            if (m == ModuleId::modulation)
            {
                const auto synced = recipe.param (m, 1) == 0;

                if (name == "Rate sync" && ! synced) continue;
                if (name == "Rate free" && synced) continue;

                // Feedback exists only for Phaser and Flanger (F-1).
                if (name == "Feedback" && recipe.param (m, 0) == 0) continue;
            }

            if (m == ModuleId::character && name == "Age" && recipe.param (m, 0) != 0)
                continue;

            // The blend is read only by the band-pass; for the other two types it is a rolled value that
            // nothing acts on, and printing it invites the reader to look for an effect that is not there.
            if (m == ModuleId::filter && name == "BP blend" && recipe.param (m, 0) != 2)
                continue;

            // A filter with no sweep is not a shaper, so its curve settings say nothing.
            if (m == ModuleId::filter && recipe.param (m, 3) == 0
                && (name == "Shape" || name == "Rate" || name == "Curve" || name == "Duty" || name == "Steps"))
                continue;

            const auto shapeIndexOf = [&] { return static_cast<int> (recipe.param (m, m == ModuleId::filter ? 4 : 0)); };

            if (name == "Duty" && shapeIndexOf() != 2) continue;      // Pulse only
            if (name == "Steps" && shapeIndexOf() != 4) continue;     // Staircase only

            if (p > 0)
                out << " · ";

            out << name << " " << paramText (recipe, m, p);
        }

        out << "   [intensity " << juce::String (RecipeGenerator::intensityOf (recipe, m), 2) << "]\n";
    }

    if (recipe.contrastSkipped)
        out << "    contrast rule skipped (fewer than two modules, or none can reach 35 %)\n";

    if (recipe.delayMixExtended)
        out << "    delay mix range extended to 45 % (gate leaves gaps)\n";

    std::printf ("%s\n", out.toRawUTF8());
}

/** A seed whose top two bits carry the wanted mode, derived from an index without any randomness. */
std::uint32_t seedForSample (Mode mode, int index)
{
    const auto spread = splitmix64 (static_cast<std::uint64_t> (index) + 1);
    return seed::withMode (static_cast<std::uint32_t> (spread & 0xFFFFFFFFu), mode);
}

int runStats (int count)
{
    const Mode modes[] = { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos };

    for (auto mode : modes)
    {
        const auto limits = RecipeGenerator::limitsFor (mode);

        int activeCount[numEffectModules] = {};
        int sizeHistogram[numModules + 1] = {};
        int timeModeCount[numTimeModes] = {};
        int twoSlots = 0, timeActive = 0, contrastSkipped = 0, contrastApplied = 0;
        int budgetSum = 0, sizeSum = 0;
        int overBudget = 0, overLimit = 0, classClash = 0, glueNotLast = 0;

        for (int i = 0; i < count; ++i)
        {
            const auto recipe = RecipeGenerator::generate (seedForSample (mode, i));

            int active = 0;
            bool seenClass[static_cast<int> (ModuleClass::none)] = {};

            for (int m = 0; m < numEffectModules; ++m)
                if (recipe.modules[m].active)
                {
                    ++activeCount[m];
                    ++active;

                    const auto moduleClass = info (static_cast<ModuleId> (m)).moduleClass;

                    if (moduleClass != ModuleClass::raum)
                    {
                        if (seenClass[static_cast<int> (moduleClass)])
                            ++classClash;

                        seenClass[static_cast<int> (moduleClass)] = true;
                    }
                }

            ++sizeHistogram[active];
            sizeSum += active;
            budgetSum += static_cast<int> (recipe.budgetUsed);

            if (active > limits.maxModules)  ++overLimit;
            if (recipe.budgetUsed > limits.budget) ++overBudget;
            if (recipe.orderLength == 0 || recipe.order[recipe.orderLength - 1] != static_cast<std::uint8_t> (ModuleId::glue))
                ++glueNotLast;

            if (recipe.isActive (ModuleId::time))
            {
                ++timeActive;

                if (recipe.slotCount > 1)
                    ++twoSlots;

                for (int s = 0; s < recipe.slotCount; ++s)
                    ++timeModeCount[recipe.slots[s].mode];
            }

            if (recipe.contrastSkipped)
                ++contrastSkipped;
            else
            {
                bool quiet = false;

                for (int m = 0; m < numEffectModules && ! quiet; ++m)
                    if (recipe.modules[m].active
                        && RecipeGenerator::intensityOf (recipe, static_cast<ModuleId> (m)) < 0.40)
                        quiet = true;

                if (quiet)
                    ++contrastApplied;
            }
        }

        juce::String out;
        out << "\n### " << toString (mode) << "   " << count << " seeds   max "
            << limits.maxModules << " modules, budget " << static_cast<int> (limits.budget) << "\n\n";

        out << "  module      active\n";

        for (int m = 0; m < numEffectModules; ++m)
        {
            const auto percent = 100.0 * activeCount[m] / count;
            out << "  " << pad (info (static_cast<ModuleId> (m)).displayName, 12)
                << pad (juce::String (percent, 1) + " %", 9)
                << juce::String::repeatedString ("#", juce::roundToInt (percent / 2.0)) << "\n";
        }

        out << "\n  modules per recipe: ";

        for (int n = 0; n <= limits.maxModules + 1; ++n)
            if (sizeHistogram[n] > 0)
                out << n << "x" << juce::String (100.0 * sizeHistogram[n] / count, 1) << "%  ";

        out << " mean " << juce::String (static_cast<double> (sizeSum) / count, 2) << "\n";
        out << "  mean budget used:   " << juce::String (static_cast<double> (budgetSum) / count, 1)
            << " of " << static_cast<int> (limits.budget) << "\n";

        if (timeActive > 0)
        {
            out << "  time slots:         two slots in " << juce::String (100.0 * twoSlots / timeActive, 1)
                << " % of recipes with Time\n  time modes:         ";

            int totalSlots = 0;

            for (int t = 0; t < numTimeModes; ++t)
                totalSlots += timeModeCount[t];

            for (int t = 0; t < numTimeModes; ++t)
                if (timeModeCount[t] > 0)
                    out << timeModeLabels[t] << " " << juce::String (100.0 * timeModeCount[t] / totalSlots, 1) << "%  ";

            out << "\n";
        }
        else
        {
            out << "  time:               never selected\n";
        }

        out << "  contrast rule:      satisfied " << juce::String (100.0 * contrastApplied / count, 1)
            << " %, skipped " << juce::String (100.0 * contrastSkipped / count, 1) << " %\n";

        out << "  rule violations:    over limit " << overLimit << ", over budget " << overBudget
            << ", class clash " << classClash << ", glue not last " << glueNotLast << "\n";

        std::printf ("%s", out.toRawUTF8());
    }

    return 0;
}

} // namespace

int main (int argc, char* argv[])
{
    const juce::StringArray args (argv + 1, argc - 1);

    if (args.size() >= 2 && args[0] == "dump")
    {
        for (int i = 1; i < args.size(); ++i)
        {
            seed::Parsed parsed;

            if (seed::parse (args[i], parsed) != seed::ParseResult::ok)
            {
                std::fprintf (stderr, "not a valid seed: %s\n", args[i].toRawUTF8());
                return 1;
            }

            dumpRecipe (RecipeGenerator::generate (parsed.value));
        }

        return 0;
    }

    if (args.size() == 2 && args[0] == "sample")
    {
        const auto count = args[1].getIntValue();
        const Mode modes[] = { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos };

        for (int i = 0; i < count; ++i)
            dumpRecipe (RecipeGenerator::generate (seedForSample (modes[i % 4], i / 4)));

        return 0;
    }

    if (args.size() == 2 && args[0] == "stats")
        return runStats (args[1].getIntValue());

    // Machine-readable form, used by the Python reference to compare recipe for recipe.
    if (args.size() == 2 && args[0] == "json")
    {
        const auto count = args[1].getIntValue();
        const Mode modes[] = { Mode::subtle, Mode::rhythmic, Mode::dirty, Mode::chaos };

        std::printf ("[");

        for (int i = 0; i < count; ++i)
        {
            const auto seedValue = seedForSample (modes[i % 4], i / 4);
            const auto recipe = RecipeGenerator::generate (seedValue);

            juce::String out;

            if (i > 0)
                out << ",";

            out << "\n{\"seed\":" << static_cast<juce::int64> (seedValue)
                << ",\"swing\":" << static_cast<int> (recipe.swing)
                << ",\"slotCount\":" << static_cast<int> (recipe.slotCount)
                << ",\"budgetUsed\":" << static_cast<int> (recipe.budgetUsed)
                << ",\"distPreFilter\":" << (recipe.distPreFilter ? "true" : "false")
                << ",\"delayPreReverb\":" << (recipe.delayPreReverb ? "true" : "false")
                << ",\"contrastSkipped\":" << (recipe.contrastSkipped ? "true" : "false")
                << ",\"delayMixExtended\":" << (recipe.delayMixExtended ? "true" : "false")
                << ",\"slots\":[";

            for (int sIdx = 0; sIdx < recipe.slotCount; ++sIdx)
            {
                const auto& slot = recipe.slots[sIdx];
                out << (sIdx > 0 ? "," : "") << "[" << static_cast<int> (slot.mode) << ","
                    << static_cast<int> (slot.position) << "," << static_cast<int> (slot.length) << ","
                    << static_cast<int> (slot.every) << "," << static_cast<int> (slot.speed) << ","
                    << static_cast<int> (slot.smooth) << "]";
            }

            out << "],\"order\":[";

            for (int o = 0; o < recipe.orderLength; ++o)
                out << (o > 0 ? "," : "") << static_cast<int> (recipe.order[o]);

            out << "],\"modules\":{";

            bool firstModule = true;

            for (int m = 0; m < numModules; ++m)
            {
                if (! recipe.modules[m].active)
                    continue;

                out << (firstModule ? "" : ",") << "\"" << info (static_cast<ModuleId> (m)).id << "\":[";
                firstModule = false;

                const auto table = paramTable (static_cast<ModuleId> (m));

                for (int prm = 0; prm < table.count; ++prm)
                    out << (prm > 0 ? "," : "") << static_cast<int> (recipe.modules[m].params[prm]);

                out << "]";
            }

            out << "}}";
            std::printf ("%s", out.toRawUTF8());
        }

        std::printf ("\n]\n");
        return 0;
    }

    std::fprintf (stderr, "usage: ShuffleFX_tools dump <seed>... | sample <count> | stats <count>\n");
    return 1;
}
