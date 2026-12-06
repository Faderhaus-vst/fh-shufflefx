// The determinism contract (DESIGN.md 14, CLAUDE.md "Nichts darf von der Blockgröße abhängen"):
// the same seed, sample rate and song position must give the same samples, whatever the host hands over
// in one call. A host that renders offline uses a different block size than one that plays live, and the
// two have to agree bit for bit.
//
// This drives the whole engine - clock, chain, four modules, the handover FIFO - rather than a single
// module, because block-size dependence hides in the seams: a coefficient grid tied to the block start, a
// smoothing step taken per block, a phase derived from a counter instead of from the song position.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/Hash.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"

#include <cmath>

#include <cstring>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double renderSampleRate = 48000.0;
constexpr double renderBpm = 120.0;

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void setPositionInSamples (std::int64_t sample, double bpm)
    {
        const auto seconds = static_cast<double> (sample) / renderSampleRate;

        position.setBpm (bpm);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * bpm / 60.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

    PositionInfo position;
};

/** Renders `numSamples` of the frozen measurement signal through one engine at a fixed block size.

    The play head is positioned from the absolute sample index, so both runs see the same musical time at
    the same sample - which is the only thing that may be allowed to drive the result. */
std::vector<float> render (std::uint32_t seedValue, int blockSize, int numSamples, double bpm = renderBpm)
{
    ShuffleEngine engine;
    engine.prepare (renderSampleRate, blockSize, 2);

    engine.setRecipe (RecipeGenerator::generate (seedValue));

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, blockSize);
    std::vector<float> output;
    output.reserve (static_cast<size_t> (numSamples) * 2);

    for (int position = 0; position < numSamples; position += blockSize)
    {
        const auto samplesThisBlock = juce::jmin (blockSize, numSamples - position);
        buffer.setSize (2, samplesThisBlock, false, false, true);

        for (int i = 0; i < samplesThisBlock; ++i)
        {
            const auto value = testsignal::drumLoop (position + i, renderSampleRate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        playHead.setPositionInSamples (position, bpm);
        engine.process (buffer, &playHead, {});

        for (int i = 0; i < samplesThisBlock; ++i)
            for (int channel = 0; channel < 2; ++channel)
                output.push_back (buffer.getReadPointer (channel)[i]);
    }

    return output;
}

/** A hash of the rendered samples, so a mismatch is one number rather than a wall of them. Bit patterns,
    not values: two renders that differ in the last bit must not hash the same. */
std::uint64_t hashOf (const std::vector<float>& samples)
{
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (auto sample : samples)
    {
        std::uint32_t bits = 0;
        std::memcpy (&bits, &sample, sizeof (bits));

        h ^= bits;
        h *= 0x100000001b3ull;
    }

    return h;
}

/** Golden seeds whose recipe contains at least one module that is actually built.

    Filtering matters more than it looks: 79 of the 200 golden recipes contain none of Filter, Delay and
    Reverb, and those render as a near pass-through. A determinism test over them would pass while proving
    nothing, and two different such seeds hash the same - which is how this filter came to exist. */
const std::vector<std::uint32_t>& seedsWithBuiltModules()
{
    static const std::vector<std::uint32_t> seeds = []
    {
        std::vector<std::uint32_t> result;

        const auto file = juce::File (SHUFFLEFX_GOLDEN_DIR).getChildFile ("recipes_v1.json");
        juce::var root;

        if (! file.existsAsFile() || ! juce::JSON::parse (file.loadFileAsString(), root).wasOk())
            return result;

        auto* recipes = root["recipes"].getArray();

        if (recipes == nullptr)
            return result;

        for (const auto& entry : *recipes)
        {
            const auto value = static_cast<std::uint32_t> (entry["seed"].toString().getHexValue64());
            const auto recipe = RecipeGenerator::generate (value);

            if (recipe.isActive (ModuleId::filter) || recipe.isActive (ModuleId::delay)
                || recipe.isActive (ModuleId::reverb))
                result.push_back (value);
        }

        return result;
    }();

    return seeds;
}

std::uint32_t goldenSeedAt (int index)
{
    const auto& seeds = seedsWithBuiltModules();
    return seeds.empty() ? 0u : seeds[static_cast<size_t> (index) % seeds.size()];
}

} // namespace

TEST_CASE ("A render is identical at 64 and at 4096 samples per block", "[render][determinism]")
{
    constexpr int numSamples = 48000 * 4;      // four seconds, long enough for a bar of every rate

    REQUIRE (seedsWithBuiltModules().size() > 50);

    for (int index = 0; index < 12; ++index)
    {
        const auto seedValue = goldenSeedAt (index * 7);
        INFO ("seed " << seed::toString (seedValue));

        const auto small = render (seedValue, 64, numSamples);
        const auto large = render (seedValue, 4096, numSamples);

        REQUIRE (small.size() == large.size());

        const auto hashSmall = hashOf (small);
        const auto hashLarge = hashOf (large);

        if (hashSmall != hashLarge)
        {
            // Point at the first divergence: which sample, and by how much. A difference in the last bit
            // means an ordering problem, a large one means a module is reading the wrong position.
            size_t first = 0;
            while (first < small.size() && juce::exactlyEqual (small[first], large[first]))
                ++first;

            UNSCOPED_INFO ("first difference at interleaved sample " << first << " of " << small.size()
                           << ": " << small[first] << " vs " << large[first]);
        }

        REQUIRE (hashSmall == hashLarge);
    }
}

TEST_CASE ("A render is identical at an odd block size too", "[render][determinism]")
{
    // 64 and 4096 are both multiples of the filter's 16-sample coefficient grid, so they would agree even
    // if that grid were tied to the block start instead of to the song position. 100 and 333 are not.
    constexpr int numSamples = 48000 * 2;

    for (int index = 0; index < 6; ++index)
    {
        const auto seedValue = goldenSeedAt (index * 11 + 3);
        INFO ("seed " << seed::toString (seedValue));

        REQUIRE (hashOf (render (seedValue, 100, numSamples))
                 == hashOf (render (seedValue, 333, numSamples)));
    }
}

TEST_CASE ("A render repeats exactly when the same seed is set again", "[render][determinism]")
{
    // The promise a seed makes. Two engines, same seed, same signal, same numbers.
    const auto seedValue = goldenSeedAt (7);

    REQUIRE (hashOf (render (seedValue, 512, 48000))
             == hashOf (render (seedValue, 512, 48000)));

    // And a different seed must not accidentally produce the same render, or the test above proves nothing.
    CHECK (hashOf (render (seedValue, 512, 48000))
           != hashOf (render (goldenSeedAt (8), 512, 48000)));
}

TEST_CASE ("Latency does not depend on which modules the seed activates", "[render][determinism]")
{
    // CLAUDE.md, Latenz: getLatencySamples() is constant for a sample rate. The obvious wrong version sums
    // over the *active* modules, which works until a seed without Glue... there is none, so the mistake
    // would hide until the oversampler arrives in Phase 5 and Distortion becomes optional.
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        ShuffleEngine engine;
        engine.prepare (rate, 512, 2);

        const auto latency = engine.getLatencySamples();
        INFO ("sample rate " << rate << ", latency " << latency);

        // Not merely "more than zero": the sum has to contain every module that has latency, or a module
        // could stop reporting its own and nothing would notice (D-85). Two do at the moment - the
        // limiter's 1 ms lookahead and Character's 3 ms tape line - and both are always registered, so the
        // total is at least their sum whatever the seed says.
        // Every module that has latency, not merely the ones the seed happens to use: the oversampler in
        // Distortion runs bypassed as well, which is the point of it running at all (D-44).
        DistortionModule reference;
        reference.prepare (rate, 512, 2);

        const auto expected = static_cast<int> (std::lround (GlueModule::lookaheadMs * 0.001 * rate))
                            + static_cast<int> (std::lround (CharacterModule::nominalDelaySeconds * rate))
                            + reference.getLatencySamples();

        INFO ("expected at least " << expected);
        REQUIRE (latency >= expected);

        for (int index = 0; index < 40; ++index)
        {
            engine.setRecipe (RecipeGenerator::generate (goldenSeedAt (index)));

            juce::AudioBuffer<float> buffer (2, 512);
            buffer.clear();
            FakePlayHead playHead;
            playHead.setPositionInSamples (0, renderBpm);
            engine.process (buffer, &playHead, {});

            REQUIRE (engine.getLatencySamples() == latency);
        }

        // An empty recipe must report the same latency as a full one.
        auto empty = RecipeGenerator::generate (goldenSeedAt (0));

        for (int i = 0; i < numModules; ++i)
            empty.modules[i].active = false;

        empty.orderLength = 0;
        engine.setRecipe (empty);

        juce::AudioBuffer<float> buffer (2, 512);
        buffer.clear();
        FakePlayHead playHead;
        playHead.setPositionInSamples (0, renderBpm);
        engine.process (buffer, &playHead, {});

        CHECK (engine.getLatencySamples() == latency);
    }
}


TEST_CASE ("The reported latency does not move when the recipe changes during playback",
           "[render][determinism][latency]")
{
    // The claim this pins: the reported latency is the sum over the **registered** modules, and a shuffle
    // changes which of them are active, never which are registered. So it cannot move - not between two
    // recipes, not between a full recipe and an empty one, and not while audio is running.
    //
    // It matters because of the crossfade (DESIGN 12.2, D-97): two chains will run in parallel for 300 ms,
    // and if the reported latency could move with the recipe, the host would be told one number while two
    // different ones were in the path.
    ShuffleEngine engine;
    engine.prepare (renderSampleRate, 512, 2);

    const auto latency = engine.getLatencySamples();
    REQUIRE (latency > 0);

    juce::AudioBuffer<float> buffer (2, 512);
    FakePlayHead playHead;

    const auto processOnce = [&] (int position)
    {
        buffer.clear();
        playHead.setPositionInSamples (position, renderBpm);
        engine.process (buffer, &playHead, {});
    };

    processOnce (0);

    // A full recipe, an empty one, and back, with audio running between each.
    auto full = RecipeGenerator::generate (goldenSeedAt (0));

    for (int i = 0; i < numEffectModules; ++i)
        full.modules[i].active = true;

    auto empty = full;

    for (int i = 0; i < numModules; ++i)
        empty.modules[i].active = false;

    empty.orderLength = 0;

    for (const auto& recipe : { full, empty, full })
    {
        engine.setRecipe (recipe);

        for (int block = 0; block < 4; ++block)
        {
            processOnce (block * 512);
            REQUIRE (engine.getLatencySamples() == latency);
        }
    }
}
