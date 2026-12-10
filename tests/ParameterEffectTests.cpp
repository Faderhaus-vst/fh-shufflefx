// Every rolled parameter has to reach the output (D-98).
//
// The defect this exists for: `NoiseModule::toneDb` was set, smoothed, advanced per sample - and never
// read. The compiler cannot see that, because the value *is* assigned. A search over all eleven modules
// then found three more: Distortion Tone, Distortion Pre/Post and Reverb Type.
//
// So the check is not "is the member read" but "does the output change". A parameter nobody reads cannot
// change the output, whatever the code looks like. It runs over `paramTable`, so a parameter added to the
// table tomorrow is covered without anyone remembering to add a case here.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr int block = 256;
constexpr int renderSamples = 48000;   // a second, so a delay gets its repeats

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void setPositionInSamples (std::int64_t sample)
    {
        const auto seconds = static_cast<double> (sample) / rate;
        position.setBpm (120.0);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * 2.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

    PositionInfo position;
};

/** A recipe in which only `only` is active, plus Glue, which is always last and always on. Isolating the
    module is what makes a difference attributable to it. */
Recipe soloRecipe (ModuleId only)
{
    auto recipe = RecipeGenerator::generate (0x51501234u);

    for (int i = 0; i < numEffectModules; ++i)
        recipe.modules[i].active = (static_cast<ModuleId> (i) == only);

    recipe.modules[static_cast<int> (ModuleId::glue)].active = true;
    recipe.orderLength = 0;
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (only);
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);
    return recipe;
}

std::vector<float> renderSignal (const Recipe& recipe)
{
    ShuffleEngine engine;
    engine.prepare (rate, block, 2);
    engine.setRecipe (recipe);

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, block);

    std::vector<float> out;
    out.reserve (static_cast<size_t> (renderSamples) * 2);

    for (int position = 0; position < renderSamples; position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            // The two channels are decorrelated by a prime offset, and that is not cosmetic: with L equal
            // to R the side signal is zero, and Width, Ping pong and Space's phase then cannot change
            // anything whatever the code does. A mono test signal reported all three as dead.
            buffer.getWritePointer (0)[i] = testsignal::drumLoopWithHeadroom (position + i, rate);
            buffer.getWritePointer (1)[i] = testsignal::drumLoopWithHeadroom (position + i + 971, rate);
        }

        playHead.setPositionInSamples (position);
        engine.process (buffer, &playHead, {});

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block; ++i)
                out.push_back (buffer.getReadPointer (channel)[i]);
    }

    return out;
}

std::uint64_t render (const Recipe& recipe)
{
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (auto sample : renderSignal (recipe))
    {
        std::uint32_t bits = 0;
        std::memcpy (&bits, &sample, sizeof (bits));
        h ^= bits;
        h *= 0x100000001b3ull;
    }

    return h;
}

/** How far two renders are apart, as the energy of their difference against their own energy. Bit equality
    is the wrong measure wherever two settings are *meant* to sound alike but not identical: a quantisation
    step apart already gives different bits and says nothing. */
double relativeDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    double difference = 0.0, energy = 0.0;

    for (size_t i = 0; i < juce::jmin (a.size(), b.size()); ++i)
    {
        const auto d = static_cast<double> (a[i]) - b[i];
        difference += d * d;
        energy += static_cast<double> (a[i]) * a[i];
    }

    return std::sqrt (difference / juce::jmax (1.0e-20, energy));
}

// Pitch is in the list since generator version 4, and its entry here is what answers "who calls
// `PitchModule`" (CLAUDE.md 1.3): all three of its parameters reach the output only if `ShuffleEngine`
// actually registered the module. Leave the registration out and the three go dead at once.
const ModuleId modules[] =
{
    ModuleId::gate, ModuleId::filter, ModuleId::character, ModuleId::pitch, ModuleId::distortion,
    ModuleId::noise, ModuleId::space, ModuleId::modulation, ModuleId::delay, ModuleId::reverb
};

const char* nameOf (ModuleId id)
{
    switch (id)
    {
        case ModuleId::gate:       return "gate";
        case ModuleId::filter:     return "filter";
        case ModuleId::character:  return "character";
        case ModuleId::distortion: return "distortion";
        case ModuleId::noise:      return "noise";
        case ModuleId::space:      return "space";
        case ModuleId::modulation: return "modulation";
        case ModuleId::delay:      return "delay";
        case ModuleId::reverb:     return "reverb";
        case ModuleId::time:       return "time";
        case ModuleId::pitch:      return "pitch";
        case ModuleId::grain:      return "grain";
        case ModuleId::tone:       return "tone";
        case ModuleId::lofi:       return "lofi";
        case ModuleId::motion:     return "motion";
        case ModuleId::glue:       return "glue";
    }

    return "?";
}

/** A recipe with every ranged parameter of this module wide open.

    Without this the test lies in both directions. Sweep at its minimum makes the filter's whole shape
    section look dead; a low Mix makes the delay's feedback and filters look dead. What is being asked is
    whether the *module* can hear the parameter, not whether this particular recipe happens to. */
Recipe openRecipe (ModuleId id)
{
    auto recipe = soloRecipe (id);
    const auto table = paramTable (id);

    for (int i = 0; i < table.count; ++i)
        if (table.specs[i].kind == ParamKind::ranged)
            recipe.modules[static_cast<int> (id)].params[i] = static_cast<std::uint16_t> (table.specs[i].steps - 1);

    return recipe;
}

} // namespace

TEST_CASE ("Every rolled parameter reaches the output", "[parameters][coverage]")
{
    std::vector<std::string> dead;

    for (auto id : modules)
    {
        const auto table = paramTable (id);
        REQUIRE (table.specs != nullptr);

        for (int index = 0; index < table.count; ++index)
        {
            const auto& spec = table.specs[index];
            const auto top = static_cast<std::uint16_t> (spec.steps - 1);
            const auto middle = static_cast<std::uint16_t> (spec.steps / 2);

            bool heard = false;

            // Two probe values, because the ends of a range are not always two different things: Space's
            // Phase is a position in a cycle, so nought and one hundred percent are the same offset and
            // comparing them reported it as dead. The middle catches that and any other parameter whose
            // effect is not monotonic in its index.
            for (auto high : { top, middle })
            {
            if (heard)
                break;

            // Under every value of every choice parameter, one at a time. A parameter can belong to one
            // variant - Bits is Bitcrush's, Freq is RingMod's, Rate free is the free sync's - and testing
            // only the type would report those three as dead. Dead means dead under all of them.
            for (int choice = 0; choice < table.count && ! heard; ++choice)
            {
                if (table.specs[choice].kind != ParamKind::choice || choice == index)
                    continue;

                for (std::uint16_t variant = 0; variant < table.specs[choice].steps && ! heard; ++variant)
                {
                    auto low = openRecipe (id);
                    low.modules[static_cast<int> (id)].params[choice] = variant;

                    auto raised = low;
                    low.modules[static_cast<int> (id)].params[index] = 0;
                    raised.modules[static_cast<int> (id)].params[index] = high;

                    heard = render (low) != render (raised);
                }
            }

            // A module without any choice parameter, or one where every variant was the same: on its own.
            if (! heard)
            {
                auto low = openRecipe (id);
                auto raised = low;
                low.modules[static_cast<int> (id)].params[index] = 0;
                raised.modules[static_cast<int> (id)].params[index] = high;
                heard = render (low) != render (raised);
            }
            }

            if (! heard)
                dead.push_back (std::string (nameOf (id)) + " " + std::to_string (index)
                                + " (" + spec.name + ")");
        }
    }

    for (const auto& entry : dead)
        UNSCOPED_INFO ("no effect on the output: " << entry);

    INFO (dead.size() << " parameters have no effect");
    CHECK (dead.empty());
}

TEST_CASE ("Room, Plate and Hall differ at the same decay and the same predelay",
           "[parameters][coverage][reverb]")
{
    // The criterion the user set for the reverb type (D-98), and it is deliberately stricter than the test
    // above. That one passes on the type already, but for the wrong reason: `paramRange` derives the decay
    // and predelay *ranges* from the type, so changing the type changes two values and of course the
    // output moves. That makes the type a range switch, not a character.
    //
    // Holding the quantised *index* equal is not enough either, and that was the first version of this
    // test: index 512 means 1.2 seconds in Room's range and 3.4 in Hall's. What has to be held equal is the
    // resolved **value**, so the index is searched per type for the one that lands on it.
    //
    // It failed when it was written - all three sat 2.4e-05 apart, which is the quantisation of one decay
    // step - and that measurement is what D-99 was built on. Since then the type reaches the module and
    // moves the comb lengths, the diffusion and the damping.
    constexpr double targetDecay = 1.8;      // in Room's range, Plate's and Hall's alike
    constexpr long targetPredelaySamples = 0;   // the only value all three ranges hit exactly

    /** The quantised index whose resolved value comes closest to `target`. */
    const auto indexFor = [] (const Recipe& recipe, int param, double target)
    {
        std::uint16_t best = 0;
        auto bestError = 1.0e9;

        for (int candidate = 0; candidate < 1024; ++candidate)
        {
            auto probe = recipe;
            probe.modules[static_cast<int> (ModuleId::reverb)].params[param] =
                static_cast<std::uint16_t> (candidate);

            const auto error = std::abs (paramValue (probe, ModuleId::reverb, param) - target);

            if (error < bestError)
            {
                bestError = error;
                best = static_cast<std::uint16_t> (candidate);
            }
        }

        return best;
    };

    std::vector<std::vector<float>> renders;

    for (std::uint16_t type = 0; type < 3; ++type)
    {
        auto recipe = openRecipe (ModuleId::reverb);
        recipe.modules[static_cast<int> (ModuleId::reverb)].params[0] = type;

        recipe.modules[static_cast<int> (ModuleId::reverb)].params[2] = indexFor (recipe, 2, targetDecay);

        // The predelay is set to zero rather than to a matched value, and that is the only way to hold it
        // truly equal: the module rounds it to whole samples and the three ranges quantise differently -
        // Hall's step is 2.8 samples, Room's 1.9 - so a target near 30 ms lands on 1440 samples for two of
        // them and 1439 for the third. A tail displaced by one sample differs from itself by eight percent
        // and walked straight through the threshold below. Index zero is zero in all three ranges.
        recipe.modules[static_cast<int> (ModuleId::reverb)].params[4] = 0;

        const auto decay = paramValue (recipe, ModuleId::reverb, 2);
        const auto predelaySamples = std::lround (paramValue (recipe, ModuleId::reverb, 4) * 0.001 * rate);

        INFO ("type " << type << ": decay " << decay << " s, predelay " << predelaySamples << " samples");

        // The test is worthless if the two are not actually equal, so that is checked rather than assumed.
        REQUIRE (std::abs (decay - targetDecay) < 0.01);
        REQUIRE (predelaySamples == targetPredelaySamples);

        renders.push_back (renderSignal (recipe));
    }

    // Not bit equality: at equal decay the three still land a quantisation step apart (1.79961 against
    // 1.8 seconds), and that alone gives three different renders. The first version of this test passed on
    // exactly that and proved nothing.
    //
    // The threshold is five percent of the signal's own energy, about -26 dB, and it was set before any of
    // this was measured. A room against a plate is a difference anyone hears; if the three sit closer than
    // that, the type is a range switch.
    constexpr double audible = 0.05;

    const auto roomPlate = relativeDifference (renders[0], renders[1]);
    const auto plateHall = relativeDifference (renders[1], renders[2]);
    const auto roomHall = relativeDifference (renders[0], renders[2]);

    INFO ("Room against Plate " << roomPlate << ", Plate against Hall " << plateHall
          << ", Room against Hall " << roomHall << ", threshold " << audible);

    CHECK (roomPlate > audible);
    CHECK (plateHall > audible);
    CHECK (roomHall > audible);
}

TEST_CASE ("At Amount zero the Time module contributes nothing", "[time][parameters]")
{
    // D-61: every module's neutral position has to be exactly the input, and Time is the one where that is
    // not obvious - its Mix is fixed at 100 percent and Amount is the only thing that can turn it down
    // (D-27, D-105 gap 12). If the blend let a sliver of grain through at zero, a seed would change the
    // sound at a setting that promises not to.
    auto withTime = RecipeGenerator::generate (0x71E00001u);

    for (int i = 0; i < numEffectModules; ++i)
        withTime.modules[i].active = (static_cast<ModuleId> (i) == ModuleId::time);

    withTime.modules[static_cast<int> (ModuleId::glue)].active = true;
    withTime.orderLength = 0;
    withTime.order[withTime.orderLength++] = static_cast<std::uint8_t> (ModuleId::time);
    withTime.order[withTime.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);
    withTime.slotCount = 1;
    withTime.slots[0] = { static_cast<std::uint8_t> (TimeMode::repeat), 3, 1, 0, 512, 200 };

    auto withoutTime = withTime;
    withoutTime.modules[static_cast<int> (ModuleId::time)].active = false;
    withoutTime.orderLength = 1;
    withoutTime.order[0] = static_cast<std::uint8_t> (ModuleId::glue);

    // Two and a half bars at 120 bpm. The slot sits on beat 4 of the bar, so a one second render - what
    // the sweep above uses - ends before it ever fires.
    constexpr int timeRenderSamples = static_cast<int> (5.0 * rate);

    const auto renderAt = [] (const Recipe& recipe, double amount)
    {
        ShuffleEngine engine;
        engine.prepare (rate, block, 2);
        engine.setRecipe (recipe);

        FakePlayHead playHead;
        juce::AudioBuffer<float> buffer (2, block);
        std::vector<float> out;

        PerformanceControls controls;
        controls.amount = amount;

        for (int position = 0; position < timeRenderSamples; position += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto value = testsignal::drumLoopWithHeadroom (position + i, rate);
                buffer.getWritePointer (0)[i] = value;
                buffer.getWritePointer (1)[i] = value;
            }

            playHead.setPositionInSamples (position);
            engine.process (buffer, &playHead, controls);

            for (int i = 0; i < block; ++i)
                out.push_back (buffer.getReadPointer (0)[i]);
        }

        return out;
    };

    const auto timeAtZero = renderAt (withTime, 0.0);
    const auto noTimeAtZero = renderAt (withoutTime, 0.0);

    REQUIRE (timeAtZero.size() == noTimeAtZero.size());

    for (size_t i = 0; i < timeAtZero.size(); ++i)
    {
        INFO ("sample " << i);
        REQUIRE (juce::exactlyEqual (timeAtZero[i], noTimeAtZero[i]));
    }

    // And at full Amount it must actually do something, or the check above passes on a module that is
    // silent everywhere.
    const auto timeAtFull = renderAt (withTime, 1.0);
    CHECK (relativeDifference (timeAtFull, timeAtZero) > 0.05);
}
