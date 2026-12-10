// The colour modules (D-141, D-142, DSP_NOTES 18).
//
// What is promised and checked here:
//   1. every one of the 24 effects gives finite output, at the edges of every macro and with full modulation
//   2. a colour module is level-safe: nothing leaves it above full scale, and the level stays near the input's
//   3. the same seed gives the same samples, whatever the block size
//   4. different seeds give measurably different results
//   5. the mode sets the colour: what is drawn, how strong, and how much the sound changes
//   6. Amount scales a colour module's change like every other module's
//   7. SHUFFLE does not land on a near-duplicate of the last few results

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/Colour.h"
#include "core/Hash.h"
#include "core/RecipeGenerator.h"
#include "core/Variety.h"
#include "dsp/RecipeApplier.h"
#include "dsp/ShuffleEngine.h"
#include "dsp/colour/ColourModule.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr double bpm = 120.0;

/** Drums plus a sustained minor chord, so tonal effects (freeze, resonator, vocoder) have something to
    hold and the drums give the grid effects transients. Peak about 0.7. */
float material (int index) noexcept
{
    const auto t = static_cast<double> (index) / rate;
    const auto chord = 0.12 * (std::sin (2.0 * colourdsp::pi * 220.0 * t)
                               + std::sin (2.0 * colourdsp::pi * 261.63 * t)
                               + std::sin (2.0 * colourdsp::pi * 329.63 * t))
                       + 0.05 * std::sin (2.0 * colourdsp::pi * 880.0 * t);
    return static_cast<float> (0.55 * testsignal::drumLoop (index, rate) + chord * 0.8);
}

ClockInfo clockAt (std::int64_t sample)
{
    ClockInfo clock;
    clock.bpm = bpm;
    clock.isPlaying = true;
    clock.ppqPerSample = bpm / 60.0 / rate;
    clock.sampleIndexAtBlockStart = sample;
    clock.ppqAtBlockStart = static_cast<double> (sample) * clock.ppqPerSample;
    return clock;
}

struct Render
{
    std::vector<float> left, right;
};

/** One colour module on its own, fully wet, the way the chain hands it a block. */
Render renderModule (ModuleId module, int type, double a, double b, double c, double depth, int numSamples,
                     int blockSize = 512)
{
    ColourModule unit (module);
    unit.prepare (rate, blockSize, 2);
    unit.setSeed (0x1234567u);

    ModuleParams p;
    p.numValues = colourParam::count;
    p.values[colourParam::type] = type;
    p.values[colourParam::a] = a;
    p.values[colourParam::b] = b;
    p.values[colourParam::c] = c;
    p.values[colourParam::mix] = 1.0;
    p.values[colourParam::shape] = 3;       // sine
    p.values[colourParam::rate] = 1;        // 1/8
    p.values[colourParam::depth] = depth;
    p.values[colourParam::phase] = 0;
    p.values[colourParam::target] = 0;
    p.values[colourParam::key] = 9;         // A
    p.values[colourParam::scale] = 1;       // minor
    unit.setParams (p);

    Render out;
    juce::AudioBuffer<float> buffer (2, blockSize);

    for (int position = 0; position < numSamples; position += blockSize)
    {
        const auto n = juce::jmin (blockSize, numSamples - position);
        buffer.setSize (2, n, false, false, true);

        for (int i = 0; i < n; ++i)
        {
            const auto x = material (position + i);
            buffer.getWritePointer (0)[i] = x;
            buffer.getWritePointer (1)[i] = x;
        }

        unit.process (buffer, clockAt (position));

        for (int i = 0; i < n; ++i)
        {
            out.left.push_back (buffer.getReadPointer (0)[i]);
            out.right.push_back (buffer.getReadPointer (1)[i]);
        }
    }

    return out;
}

/** A recipe through the whole engine, with the controls given. */
Render renderEngine (const Recipe& recipe, int numSamples, int blockSize = 512, double amount = 1.0)
{
    ShuffleEngine engine;
    engine.prepare (rate, blockSize, 2);
    engine.setRecipe (recipe);

    PerformanceControls controls;
    controls.amount = amount;

    Render out;
    juce::AudioBuffer<float> block (2, blockSize);

    for (int position = 0; position < numSamples; position += blockSize)
    {
        const auto n = juce::jmin (blockSize, numSamples - position);
        block.setSize (2, n, false, false, true);

        for (int i = 0; i < n; ++i)
        {
            const auto x = material (position + i);
            block.getWritePointer (0)[i] = x;
            block.getWritePointer (1)[i] = x;
        }

        engine.process (block, nullptr, controls);

        for (int i = 0; i < n; ++i)
        {
            out.left.push_back (block.getReadPointer (0)[i]);
            out.right.push_back (block.getReadPointer (1)[i]);
        }
    }

    return out;
}

/** The recipe with only its colour modules left in the chain (and Glue), so a measurement sees the colour
    and nothing else. */
Recipe colourOnly (const Recipe& source)
{
    auto recipe = source;
    int write = 0;

    for (int i = 0; i < recipe.orderLength; ++i)
    {
        const auto m = static_cast<ModuleId> (recipe.order[i]);

        if (isColourModule (m) || m == ModuleId::glue)
            recipe.order[write++] = recipe.order[i];
        else
            recipe.modules[static_cast<int> (m)].active = false;
    }

    recipe.orderLength = static_cast<std::uint8_t> (write);
    recipe.slotCount = 0;
    return recipe;
}

int colourCount (const Recipe& recipe)
{
    int count = 0;

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        count += recipe.isActive (m) ? 1 : 0;

    return count;
}

/** The first seed along the walk from `start` whose recipe has a colour module, in the given mode. */
std::uint32_t seedWithColour (std::uint32_t start, Mode mode)
{
    auto value = seed::withMode (start, mode);

    for (int i = 0; i < 400; ++i)
    {
        if (colourCount (RecipeGenerator::generate (value)) > 0)
            return value;

        value = seed::withMode (seed::nextForShuffle (value), mode);
    }

    return value;
}

double rms (const std::vector<float>& x, size_t from)
{
    double sum = 0.0;

    for (size_t i = from; i < x.size(); ++i)
        sum += static_cast<double> (x[i]) * x[i];

    return std::sqrt (sum / static_cast<double> (juce::jmax<size_t> (1, x.size() - from)));
}

/** Band energies on a log grid from a plain DFT over a few windows - the "spectral picture" of a render. */
std::vector<double> bandProfile (const std::vector<float>& x, size_t from)
{
    constexpr int bands = 24;
    constexpr int size = 2048;
    std::vector<double> energy (bands, 0.0);
    juce::dsp::FFT fft (11);
    std::vector<float> work (size * 2);

    for (size_t start = from; start + size <= x.size(); start += size)
    {
        for (int j = 0; j < size; ++j)
            work[static_cast<size_t> (j)] = x[start + static_cast<size_t> (j)]
                                            * static_cast<float> (0.5 - 0.5 * std::cos (2.0 * colourdsp::pi * j / size));

        std::fill (work.begin() + size, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);

        for (int k = 1; k < size / 2; ++k)
        {
            const auto hz = k * rate / size;
            const auto band = juce::jlimit (0, bands - 1,
                                            static_cast<int> (std::log (hz / 40.0) / std::log (20000.0 / 40.0) * bands));
            energy[static_cast<size_t> (band)] += static_cast<double> (work[static_cast<size_t> (k)]) * work[static_cast<size_t> (k)];
        }
    }

    return energy;
}

/** Mean absolute difference of the band levels in dB - how different two renders sound, roughly. */
double spectralDistanceDb (const std::vector<float>& a, const std::vector<float>& b, size_t from)
{
    const auto pa = bandProfile (a, from), pb = bandProfile (b, from);
    double sum = 0.0;

    for (size_t k = 0; k < pa.size(); ++k)
        sum += std::abs (10.0 * std::log10 (pa[k] + 1.0e-9) - 10.0 * std::log10 (pb[k] + 1.0e-9));

    return sum / static_cast<double> (pa.size());
}

std::vector<float> dryRender (int numSamples)
{
    std::vector<float> x (static_cast<size_t> (numSamples));

    for (int i = 0; i < numSamples; ++i)
        x[static_cast<size_t> (i)] = material (i);

    return x;
}

} // namespace

TEST_CASE ("Colour modules are ordinary modules with one table", "[colour]")
{
    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
    {
        INFO (info (m).id);
        CHECK (isColourModule (m));
        CHECK (paramTable (m).count == colourParam::count);
        CHECK (paramTable (m).count <= maxParamsPerModule);
        CHECK (info (m).moduleClass == ModuleClass::farbe);
        CHECK (juce::String (paramTable (m).specs[colourParam::type].name) == "Type");
        CHECK (paramTable (m).specs[colourParam::type].steps == colourTypesOf (m).count);
    }

    // The four groups hold all 24 effects, each once.
    int seen[numColourFx] = {};

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        for (int t = 0; t < colourTypesOf (m).count; ++t)
            ++seen[static_cast<int> (colourTypesOf (m).types[t])];

    for (int f = 0; f < numColourFx; ++f)
        CHECK (seen[f] == 1);
}

TEST_CASE ("The generator draws colour modules by mode, in one key per seed", "[colour]")
{
    int perMode[4] = {}, recipes[4] = {};
    int lofiByMode[4] = {};
    double strengthByMode[4] = {};
    int strengthCount[4] = {};
    int effectSeen[numColourFx] = {};

    for (std::uint32_t s = 0; s < 2000; ++s)
    {
        const auto value = static_cast<std::uint32_t> (splitmix64 (s) >> 32);
        const auto recipe = RecipeGenerator::generate (value);
        REQUIRE (recipe == RecipeGenerator::generate (value));

        const auto mode = static_cast<int> (recipe.mode);
        ++recipes[mode];
        perMode[mode] += colourCount (recipe);
        lofiByMode[mode] += recipe.isActive (ModuleId::lofi) ? 1 : 0;

        int key = -1, scale = -1;

        for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        {
            if (! recipe.isActive (m))
                continue;

            ++effectSeen[static_cast<int> (colourFxFor (m, recipe.param (m, colourParam::type)))];
            strengthByMode[mode] += paramValue (recipe, m, colourParam::a);
            ++strengthCount[mode];

            // One key and one scale for every colour of a seed.
            if (key < 0)
            {
                key = recipe.param (m, colourParam::key);
                scale = recipe.param (m, colourParam::scale);
            }

            CHECK (recipe.param (m, colourParam::key) == key);
            CHECK (recipe.param (m, colourParam::scale) == scale);
        }
    }

    for (int f = 0; f < numColourFx; ++f)
    {
        INFO ("effect " << colourFxInfo[f].name);
        CHECK (effectSeen[f] > 0);
    }

    const auto share = [&] (const int* counts, int mode) { return static_cast<double> (counts[mode]) / juce::jmax (1, recipes[mode]); };
    const auto strength = [&] (int mode) { return strengthByMode[mode] / juce::jmax (1, strengthCount[mode]); };

    INFO ("colour modules per recipe: S " << share (perMode, 0) << " R " << share (perMode, 1)
          << " D " << share (perMode, 2) << " C " << share (perMode, 3));
    INFO ("strength A: S " << strength (0) << " R " << strength (1) << " D " << strength (2) << " C " << strength (3));

    // More colour where the mode is louder, and Dirty is the Lo-Fi mode.
    CHECK (share (perMode, 0) < share (perMode, 2));
    CHECK (share (perMode, 0) < share (perMode, 3));
    CHECK (share (perMode, 0) > 0.05);
    CHECK (share (lofiByMode, 2) > share (lofiByMode, 0));
    CHECK (strength (0) < strength (1));
    CHECK (strength (1) < strength (2));
    CHECK (strength (2) < strength (3));
}

TEST_CASE ("Every colour effect gives finite, level-safe output", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 3.0);
    const auto dry = dryRender (length);
    const auto dryLevel = rms (dry, static_cast<size_t> (rate));
    const double corners[][3] = { { 0.0, 0.0, 0.0 }, { 1.0, 1.0, 1.0 }, { 0.5, 0.5, 0.5 }, { 1.0, 0.0, 1.0 }, { 0.0, 1.0, 0.0 } };

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
    {
        for (int t = 0; t < colourTypesOf (m).count; ++t)
        {
            const auto fx = colourFxFor (m, t);

            for (const auto& corner : corners)
            {
                INFO ("effect " << info (fx).name << " at " << corner[0] << "/" << corner[1] << "/" << corner[2]);

                const auto out = renderModule (m, t, corner[0], corner[1], corner[2], 1.0, length);

                float peak = 0.0f;
                bool finite = true;

                for (size_t i = 0; i < out.left.size(); ++i)
                {
                    finite = finite && std::isfinite (out.left[i]) && std::isfinite (out.right[i]);
                    peak = juce::jmax (peak, std::abs (out.left[i]), std::abs (out.right[i]));
                }

                REQUIRE (finite);
                CHECK (peak <= 1.0f);

                // Level-safe: after the first second the module sits within -15 / +6 dB of its input.
                const auto level = 0.5 * (rms (out.left, static_cast<size_t> (rate)) + rms (out.right, static_cast<size_t> (rate)));
                const auto db = 20.0 * std::log10 ((level + 1.0e-9) / dryLevel);
                CHECK (db < 6.0);

                // Pump, chop and the gated reverb take level away on purpose; everything else must stay present.
                if (fx != ColourFx::pump && fx != ColourFx::chop && fx != ColourFx::gated)
                    CHECK (db > -15.0);
            }
        }
    }
}

TEST_CASE ("Every colour effect changes the sound", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 3.0);
    const auto dry = dryRender (length);

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
    {
        for (int t = 0; t < colourTypesOf (m).count; ++t)
        {
            INFO ("effect " << info (colourFxFor (m, t)).name);
            const auto out = renderModule (m, t, 0.8, 0.6, 0.5, 0.5, length);

            double difference = 0.0;

            for (size_t i = static_cast<size_t> (rate); i < dry.size(); ++i)
                difference += std::abs (static_cast<double> (out.left[i]) - dry[i]);

            difference /= static_cast<double> (dry.size()) - rate;
            CHECK (difference > 0.005);
        }
    }
}

TEST_CASE ("Every colour effect renders the same samples at any block size", "[colour][determinism]")
{
    // Through the whole engine, one colour module alone with full modulation, at block sizes that share
    // no grid: 100 and 333. Bit for bit - an effect that decides anything per block fails here.
    constexpr int length = static_cast<int> (rate * 2.0);

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
    {
        for (int t = 0; t < colourTypesOf (m).count; ++t)
        for (int curveTarget = 0; curveTarget < 2; ++curveTarget)
        {
            INFO ("effect " << info (colourFxFor (m, t)).name << ", curve on " << (curveTarget == 0 ? "A" : "B"));

            auto recipe = RecipeGenerator::generate (0x5EED1234u);

            for (int i = 0; i < numEffectModules; ++i)
                recipe.modules[i].active = false;

            recipe.slotCount = 0;
            recipe.modules[static_cast<int> (m)].active = true;
            auto& target = recipe.modules[static_cast<int> (m)];
            target.params[colourParam::type] = static_cast<std::uint16_t> (t);
            target.params[colourParam::a] = 800;
            target.params[colourParam::b] = 600;
            target.params[colourParam::c] = 500;
            target.params[colourParam::mix] = 900;
            target.params[colourParam::depth] = 700;
            target.params[colourParam::rate] = 3;     // 1/16
            target.params[colourParam::target] = static_cast<std::uint16_t> (curveTarget);
            recipe.orderLength = 2;
            recipe.order[0] = static_cast<std::uint8_t> (m);
            recipe.order[1] = static_cast<std::uint8_t> (ModuleId::glue);

            const auto a = renderEngine (recipe, length, 100);
            const auto b = renderEngine (recipe, length, 333);

            size_t first = 0;

            while (first < a.left.size() && juce::exactlyEqual (a.left[first], b.left[first])
                   && juce::exactlyEqual (a.right[first], b.right[first]))
                ++first;

            INFO ("first difference at " << first << " of " << a.left.size());
            CHECK (first == a.left.size());
        }
    }
}

TEST_CASE ("The same seed renders the same samples at any block size", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 2.0);

    for (std::uint32_t s : { 0x11111111u, 0x5A5A1234u, 0x9ABCDEF0u, 0xC0FFEE11u })
    {
        const auto value = seedWithColour (s, Mode::chaos);
        const auto recipe = RecipeGenerator::generate (value);
        REQUIRE (colourCount (recipe) > 0);

        const auto a = renderEngine (recipe, length, 512);
        const auto b = renderEngine (recipe, length, 512);
        const auto c = renderEngine (recipe, length, 61);

        REQUIRE (a.left == b.left);
        REQUIRE (a.right == b.right);
        CHECK (a.left == c.left);
        CHECK (a.right == c.right);
    }
}

TEST_CASE ("Different seeds give measurably different results", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 2.0);
    const auto from = static_cast<size_t> (rate * 0.5);

    std::uint32_t value = seedWithColour (0x2A6B1D07u, Mode::dirty);
    int different = 0, pairs = 0;
    auto previous = renderEngine (RecipeGenerator::generate (value), length);

    for (int step = 0; step < 10; ++step)
    {
        value = seedWithColour (seed::nextForShuffle (value), Mode::dirty);
        const auto current = renderEngine (RecipeGenerator::generate (value), length);
        const auto distance = spectralDistanceDb (previous.left, current.left, from);
        INFO ("step " << step << " distance " << distance << " dB");
        different += distance > 1.0 ? 1 : 0;
        ++pairs;
        previous = current;
    }

    CHECK (different >= pairs - 1);
}

TEST_CASE ("Louder modes colour more", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 2.0);
    const auto from = static_cast<size_t> (rate * 0.5);
    // The chain with nothing but Glue, as the reference: what the colour modules add is measured against it.
    Recipe plain = RecipeGenerator::generate (0x0BADF00Du);
    plain = colourOnly (plain);

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        plain.modules[static_cast<int> (m)].active = false;

    plain.orderLength = 1;
    plain.order[0] = static_cast<std::uint8_t> (ModuleId::glue);
    const auto reference = renderEngine (plain, length);

    double mean[4] = {};
    int counted[4] = {};
    std::uint32_t value = 0x0BADF00Du;

    for (int s = 0; s < 40; ++s)
    {
        value = seed::nextForShuffle (value);

        for (int m = 0; m < 4; ++m)
        {
            const auto recipe = colourOnly (RecipeGenerator::generate (seed::withMode (value, static_cast<Mode> (m))));

            if (colourCount (recipe) == 0)
                continue;

            mean[m] += spectralDistanceDb (reference.left, renderEngine (recipe, length).left, from);
            ++counted[m];
        }
    }

    for (int m = 0; m < 4; ++m)
        mean[m] /= juce::jmax (1, counted[m]);

    INFO ("Subtle " << mean[0] << ", Rhythmic " << mean[1] << ", Dirty " << mean[2] << ", Chaos " << mean[3]
          << " dB (recipes with colour: " << counted[0] << " " << counted[1] << " " << counted[2] << " " << counted[3] << ")");
    CHECK (counted[0] > 0);
    CHECK (mean[0] < mean[2]);
    CHECK (mean[0] < mean[3]);
    CHECK (mean[1] < mean[3]);
}

TEST_CASE ("Amount scales a colour module's change", "[colour]")
{
    constexpr int length = static_cast<int> (rate * 2.0);
    const auto from = static_cast<size_t> (rate * 0.5);

    Recipe plain = colourOnly (RecipeGenerator::generate (0x0BADF00Du));

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        plain.modules[static_cast<int> (m)].active = false;

    plain.orderLength = 1;
    plain.order[0] = static_cast<std::uint8_t> (ModuleId::glue);
    const auto reference = renderEngine (plain, length);

    const double amounts[] = { 0.0, 0.5, 1.0 };
    double mean[3] = {};
    int counted = 0;
    std::uint32_t value = 0x13572468u;

    for (int s = 0; s < 10; ++s)
    {
        value = seedWithColour (seed::nextForShuffle (value), Mode::chaos);
        const auto recipe = colourOnly (RecipeGenerator::generate (value));
        ++counted;

        for (int k = 0; k < 3; ++k)
            mean[k] += spectralDistanceDb (reference.left, renderEngine (recipe, length, 512, amounts[k]).left, from);
    }

    for (auto& m : mean)
        m /= counted;

    INFO ("mean change at Amount 0 / 0.5 / 1: " << mean[0] << " " << mean[1] << " " << mean[2]);
    CHECK (mean[0] < 0.1);      // Amount 0 leaves the input
    CHECK (mean[1] > mean[0]);
    CHECK (mean[2] > mean[1]);
}

TEST_CASE ("SHUFFLE avoids near-duplicates of the last results", "[colour]")
{
    const auto fingerprintFor = [] (std::uint32_t candidate)
    {
        return variety::of (RecipeGenerator::generate (candidate));
    };

    const auto farShare = [&fingerprintFor] (bool withCheck)
    {
        variety::History history, judge;
        std::uint32_t value = 0x2A6B1D07u;
        int far = 0;
        constexpr int steps = 120;

        judge.add (fingerprintFor (value));

        for (int i = 0; i < steps; ++i)
        {
            value = withCheck ? variety::pickNext (value, history, fingerprintFor) : seed::nextForShuffle (value);
            const auto print = fingerprintFor (value);
            far += judge.nearest (print) >= variety::minimumDistance ? 1 : 0;
            judge.add (print);
        }

        return static_cast<double> (far) / steps;
    };

    const auto plain = farShare (false);
    const auto checked = farShare (true);
    INFO ("far from the last 8: plain walk " << plain << ", with check " << checked);
    CHECK (checked >= 0.95);
    CHECK (checked >= plain);

    variety::History h1, h2;
    CHECK (variety::pickNext (0x55AA55AAu, h1, fingerprintFor) == variety::pickNext (0x55AA55AAu, h2, fingerprintFor));
}

TEST_CASE ("Fingerprint distance is zero for the same recipe and grows with the colour type", "[colour]")
{
    auto a = RecipeGenerator::generate (seedWithColour (0x2A6B1D07u, Mode::chaos));
    const auto fa = variety::of (a);
    CHECK (variety::distance (fa, fa) == 0.0);

    auto b = a;

    for (auto m : { ModuleId::grain, ModuleId::tone, ModuleId::lofi, ModuleId::motion })
        if (b.isActive (m))
        {
            auto& type = b.modules[static_cast<int> (m)].params[colourParam::type];
            type = static_cast<std::uint16_t> ((type + 1) % colourTypesOf (m).count);
            break;
        }

    const auto fb = variety::of (b);
    CHECK (variety::distance (fa, fb) > 0.0);
    CHECK (variety::distance (fa, fb) < 0.5);
}

// Not part of the suite (hidden tag): renders short listening demos, one per mode, through the whole engine, each with at least one colour module.
//   ShuffleFX_tests "[.colour-demo]"   with SHUFFLEFX_DEMO_DIR set to an existing folder
TEST_CASE ("Colour demos", "[.colour-demo]")
{
    const auto folder = juce::File (juce::SystemStats::getEnvironmentVariable ("SHUFFLEFX_DEMO_DIR", {}));
    REQUIRE (folder.isDirectory());

    constexpr int length = static_cast<int> (rate * 8.0);
    const juce::String names[] = { "subtle", "rhythmic", "dirty", "chaos" };

    const auto write = [&folder] (const juce::String& name, const juce::AudioBuffer<float>& audio)
    {
        const auto file = folder.getChildFile (name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24);
        auto writer = format.createWriterFor (stream, options);
        REQUIRE (writer != nullptr);
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    };

    juce::AudioBuffer<float> dry (2, length);

    for (int i = 0; i < length; ++i)
        dry.setSample (0, i, material (i)), dry.setSample (1, i, material (i));

    write ("00-dry", dry);

    std::uint32_t value = 0x2A6B1D07u;

    for (int take = 0; take < 3; ++take)
    {
        value = seed::nextForShuffle (value);

        for (int m = 0; m < 4; ++m)
        {
            const auto mode = static_cast<Mode> (m);
            const auto seedValue = seed::withMode (value, mode);
            const auto recipe = RecipeGenerator::generate (seedWithColour (seedValue, mode));

            ShuffleEngine engine;
            engine.prepare (rate, 512, 2);
            engine.setRecipe (recipe);
            PerformanceControls controls;

            juce::AudioBuffer<float> out (2, length);
            juce::AudioBuffer<float> block (2, 512);

            for (int position = 0; position < length; position += 512)
            {
                for (int ch = 0; ch < 2; ++ch)
                    block.copyFrom (ch, 0, dry, ch, position, 512);

                engine.process (block, nullptr, controls);

                for (int ch = 0; ch < 2; ++ch)
                    out.copyFrom (ch, position, block, ch, 0, 512);
            }

            juce::String chain;

            for (int i = 0; i < recipe.orderLength; ++i)
            {
                const auto id = static_cast<ModuleId> (recipe.order[i]);

                if (id == ModuleId::glue)
                    continue;

                chain << (chain.isEmpty() ? "" : "-")
                      << (isColourModule (id) ? juce::String (info (colourFxFor (id, recipe.param (id, colourParam::type))).name)
                                              : juce::String (info (id).displayName));
            }

            const auto label = juce::String (take + 1) + "-" + names[m] + "-" + seed::toString (recipe.seed) + " " + chain;
            write (label, out);
        }
    }
}
