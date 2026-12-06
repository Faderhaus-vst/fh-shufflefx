// How the autogain's target moves, at the eight recipes that sit low and at recipes with a gate
// (D-88 point 1, D-108, D-109).
//
// The question, set by the user: the asymmetric smoothing exists so the autogain does not chase a gate,
// and it costs 1.6 to 2.4 dB on eight recipes that only drift. Is there a criterion **on the signal** that
// tells the two apart? A rule about the recipe would be wrong - the autogain measures level, it should not
// have to know which modules are in the chain.
//
// Two measures, both fixed before anything was run:
//
//   depth  - the 5th to 95th percentile spread of the target in dB. A gate closing makes the wet level
//            collapse, so the demand leaps; a chorus moves it a little.
//   speed  - the median of |change| over 10 ms, in dB. A gate switches on a note grid; modulation and a
//            delay tail wander.
//
// The criterion is separation: if the two groups do not overlap on at least one measure, it exists. If
// they do, the middle way is dead and the asymmetry stays with its known price.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "dsp/ShuffleEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double motionRate = 48000.0;
constexpr int motionBlock = 480;          // 10 ms, which is the interval the speed is measured over
constexpr int motionSeconds = 10;

struct Motion
{
    double depthDb = 0.0;
    double speedDb = 0.0;
    double lowestDb = 0.0;
};

class MotionPlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void setPositionInSamples (std::int64_t sample)
    {
        const auto seconds = static_cast<double> (sample) / motionRate;
        position.setBpm (120.0);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * 2.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

    PositionInfo position;
};

Motion motionOf (std::uint32_t seedValue)
{
    ShuffleEngine engine;
    engine.prepare (motionRate, motionBlock, 2);
    engine.setRecipe (RecipeGenerator::generate (seedValue));

    MotionPlayHead playHead;
    juce::AudioBuffer<float> buffer (2, motionBlock);
    std::vector<double> samples;

    const auto blocks = motionSeconds * static_cast<int> (motionRate) / motionBlock;

    for (int block = 0; block < blocks; ++block)
    {
        const auto start = block * motionBlock;

        for (int i = 0; i < motionBlock; ++i)
        {
            const auto value = testsignal::drumLoop (start + i, motionRate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        playHead.setPositionInSamples (start);
        engine.process (buffer, &playHead, {});

        // The first three seconds are the filters and the envelope settling, not the recipe.
        if (block * motionBlock > 3 * static_cast<int> (motionRate))
            samples.push_back (engine.getGlue().getInstantDemandDb());
    }

    Motion motion;

    if (samples.size() < 8)
        return motion;

    std::vector<double> changes;
    changes.reserve (samples.size());

    for (size_t i = 1; i < samples.size(); ++i)
        changes.push_back (std::abs (samples[i] - samples[i - 1]));

    auto sorted = samples;
    std::sort (sorted.begin(), sorted.end());
    std::sort (changes.begin(), changes.end());

    motion.depthDb = sorted[sorted.size() * 19 / 20] - sorted[sorted.size() / 20];
    motion.speedDb = changes[changes.size() / 2];
    motion.lowestDb = sorted.front();
    return motion;
}

std::uint32_t valueOf (const char* seedText)
{
    seed::Parsed parsed;
    seed::parse (seedText, parsed);
    return parsed.value;
}

} // namespace

TEST_CASE ("How the autogain target moves, drifting against gated", "[glue][autogain][motion][.]")
{
    // Hidden by [.] like the full level survey: it is an investigation, run deliberately.
    //
    //     ShuffleFX_tests "[motion]"

    // The eight from D-108: low K weighted, autogain well inside its range, all with Time, Modulation or
    // Delay and none with a gate.
    const char* drifting[] =
    {
        "V3-1G4X-KFH", "V3-4RRF-TBZ", "V3-76SC-HXE", "V3-C8HE-18X",
        "V3-DHBX-BZ6", "V3-ECAA-CQJ", "V3-JSPB-7ZS", "V3-TG92-GGF"
    };

    // A handful with a gate, taken from the golden file in order so nothing is picked to suit the answer.
    std::vector<std::uint32_t> gated;
    {
        const auto file = juce::File (SHUFFLEFX_GOLDEN_DIR).getChildFile ("recipes_v1.json");
        juce::var root;
        REQUIRE (file.existsAsFile());
        REQUIRE (juce::JSON::parse (file.loadFileAsString(), root).wasOk());

        auto* recipes = root["recipes"].getArray();
        REQUIRE (recipes != nullptr);

        for (const auto& entry : *recipes)
        {
            if (gated.size() >= 8)
                break;

            const auto value = static_cast<std::uint32_t> (entry["seed"].toString().getHexValue64());

            if (RecipeGenerator::generate (value).isActive (ModuleId::gate))
                gated.push_back (value);
        }
    }

    REQUIRE (gated.size() == 8);

    juce::String report ("target motion, depth = 5th to 95th percentile spread, speed = median change per 10 ms\n");

    auto worstDriftDepth = 0.0, worstDriftSpeed = 0.0;
    auto leastGateDepth = 1.0e9, leastGateSpeed = 1.0e9;

    for (const auto* seedText : drifting)
    {
        const auto motion = motionOf (valueOf (seedText));
        report << "  drifting " << seedText << ": depth " << juce::String (motion.depthDb, 2)
               << " dB, speed " << juce::String (motion.speedDb, 3) << " dB per 10 ms\n";

        worstDriftDepth = juce::jmax (worstDriftDepth, motion.depthDb);
        worstDriftSpeed = juce::jmax (worstDriftSpeed, motion.speedDb);
    }

    for (auto value : gated)
    {
        const auto motion = motionOf (value);
        report << "  gated    " << seed::toString (value) << ": depth " << juce::String (motion.depthDb, 2)
               << " dB, speed " << juce::String (motion.speedDb, 3) << " dB per 10 ms\n";

        leastGateDepth = juce::jmin (leastGateDepth, motion.depthDb);
        leastGateSpeed = juce::jmin (leastGateSpeed, motion.speedDb);
    }

    report << "\n  drifting reaches at most: depth " << juce::String (worstDriftDepth, 2)
           << " dB, speed " << juce::String (worstDriftSpeed, 3) << "\n"
           << "  gated goes down to:       depth " << juce::String (leastGateDepth, 2)
           << " dB, speed " << juce::String (leastGateSpeed, 3) << "\n"
           << "  separated by depth: " << (leastGateDepth > worstDriftDepth ? "yes" : "no")
           << ", by speed: " << (leastGateSpeed > worstDriftSpeed ? "yes" : "no");

    UNSCOPED_INFO (report);

    // Reported, not asserted: the answer to "is there a criterion" is the finding, and a red test would
    // only say that this particular sample did not separate.
    SUCCEED();
}
