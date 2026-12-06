// Quantised integer draws (docs/DECISIONS.md D-34). These are the primitives every generator decision
// goes through, so a bias here would tilt every seed.

#include <catch2/catch_test_macros.hpp>

#include <juce_core/juce_core.h>

#include "core/Distributions.h"

#include <array>
#include <vector>

using namespace shufflefx;
using dist::Shape;

namespace
{

/** Histogram of many draws, used to tell the shapes apart by their actual profile. */
std::vector<int> histogram (Shape shape, std::uint32_t steps, int draws, std::uint64_t seed = 1)
{
    Pcg32 rng { seed };
    std::vector<int> counts (steps, 0);

    for (int i = 0; i < draws; ++i)
        ++counts[dist::drawIndex (rng, steps, shape)];

    return counts;
}

double meanIndex (const std::vector<int>& counts)
{
    double weighted = 0.0, total = 0.0;

    for (size_t i = 0; i < counts.size(); ++i)
    {
        weighted += static_cast<double> (i) * counts[i];
        total += counts[i];
    }

    return total > 0.0 ? weighted / total : 0.0;
}

} // namespace

TEST_CASE ("Every shape stays inside the range", "[dist]")
{
    for (auto shape : { Shape::uniform, Shape::centred, Shape::lowBiased, Shape::highBiased })
        for (std::uint32_t steps : { 1u, 2u, 3u, 8u, 100u, 4096u })
        {
            Pcg32 rng { 42 };

            for (int i = 0; i < 2000; ++i)
                REQUIRE (dist::drawIndex (rng, steps, shape) < steps);
        }
}

TEST_CASE ("A degenerate range always returns zero", "[dist]")
{
    Pcg32 rng { 7 };

    for (auto shape : { Shape::uniform, Shape::centred, Shape::lowBiased, Shape::highBiased })
    {
        CHECK (dist::drawIndex (rng, 0, shape) == 0);
        CHECK (dist::drawIndex (rng, 1, shape) == 0);
    }
}

TEST_CASE ("Uniform is flat", "[dist]")
{
    const auto counts = histogram (Shape::uniform, 8, 80000);

    for (auto c : counts)
    {
        REQUIRE (c > 9400);
        REQUIRE (c < 10600);
    }
}

TEST_CASE ("Centred peaks in the middle and thins at the edges", "[dist]")
{
    const auto counts = histogram (Shape::centred, 9, 90000);

    // The middle bucket must be clearly the tallest, and both ends clearly the shortest.
    const auto middle = counts[4];

    for (size_t i = 0; i < counts.size(); ++i)
        if (i != 4)
            REQUIRE (counts[i] < middle);

    REQUIRE (counts.front() < middle / 3);
    REQUIRE (counts.back() < middle / 3);

    // And it is roughly symmetric about the centre, allowing for the documented half-step offset.
    const auto mean = meanIndex (counts);
    INFO ("mean index " << mean << ", centre is 4");
    REQUIRE (mean > 3.3);
    REQUIRE (mean < 4.0);
}

TEST_CASE ("Low biased falls monotonically", "[dist]")
{
    const auto counts = histogram (Shape::lowBiased, 8, 80000);

    for (size_t i = 1; i < counts.size(); ++i)
        REQUIRE (counts[i] < counts[i - 1]);

    REQUIRE (meanIndex (counts) < 2.7);       // flat would be 3.5
}

TEST_CASE ("High biased rises monotonically", "[dist]")
{
    const auto counts = histogram (Shape::highBiased, 8, 80000);

    for (size_t i = 1; i < counts.size(); ++i)
        REQUIRE (counts[i] > counts[i - 1]);

    REQUIRE (meanIndex (counts) > 4.3);       // flat would be 3.5
}

TEST_CASE ("Low and high biased are mirror images of each other", "[dist]")
{
    const auto low  = histogram (Shape::lowBiased,  8, 80000, 99);
    const auto high = histogram (Shape::highBiased, 8, 80000, 99);

    for (size_t i = 0; i < low.size(); ++i)
    {
        const auto mirrored = high[high.size() - 1 - i];
        INFO ("bucket " << i << ": low " << low[i] << " vs mirrored high " << mirrored);
        REQUIRE (std::abs (low[i] - mirrored) < low[i] / 10 + 200);
    }
}

TEST_CASE ("The shapes are actually different from one another", "[dist]")
{
    // A copy-paste slip that made two shapes identical would otherwise pass every test above.
    const auto uniform = meanIndex (histogram (Shape::uniform,    64, 40000));
    const auto centred = meanIndex (histogram (Shape::centred,    64, 40000));
    const auto low     = meanIndex (histogram (Shape::lowBiased,  64, 40000));
    const auto high    = meanIndex (histogram (Shape::highBiased, 64, 40000));

    REQUIRE (low < centred);
    REQUIRE (centred < high);
    REQUIRE (std::abs (uniform - centred) < 2.0);   // same centre, different width
    REQUIRE (high - low > 20.0);
}

TEST_CASE ("Weighted choice follows the weights", "[dist]")
{
    const std::array<std::uint32_t, 4> weights { 60, 30, 10, 0 };

    Pcg32 rng { 0xABC };
    std::array<int, 4> counts {};

    for (int i = 0; i < 100000; ++i)
        ++counts[dist::weightedChoice (rng, weights.data(), 4)];

    INFO ("counts " << counts[0] << " " << counts[1] << " " << counts[2] << " " << counts[3]);
    CHECK (counts[0] > 59000);
    CHECK (counts[0] < 61000);
    CHECK (counts[1] > 29000);
    CHECK (counts[1] < 31000);
    CHECK (counts[2] > 9500);
    CHECK (counts[2] < 10500);
    CHECK (counts[3] == 0);          // a zero weight must be unreachable
}

TEST_CASE ("Weighted choice copes with degenerate weights", "[dist]")
{
    Pcg32 rng { 1 };

    const std::array<std::uint32_t, 3> allZero { 0, 0, 0 };
    CHECK (dist::weightedChoice (rng, allZero.data(), 3) == 0);

    const std::array<std::uint32_t, 3> single { 0, 5, 0 };
    for (int i = 0; i < 100; ++i)
        REQUIRE (dist::weightedChoice (rng, single.data(), 3) == 1);
}

TEST_CASE ("Weighted order is a permutation that omits zero weights", "[dist]")
{
    const std::array<std::uint32_t, 6> weights { 10, 0, 5, 1, 0, 20 };

    Pcg32 rng { 0xFEED };
    std::array<std::uint32_t, 6> scratch {}, order {};

    const auto written = dist::weightedOrder (rng, weights.data(), 6, scratch.data(), order.data());

    REQUIRE (written == 4);          // four non-zero weights

    std::array<int, 6> seen {};
    for (std::uint32_t i = 0; i < written; ++i)
    {
        REQUIRE (order[i] < 6);
        REQUIRE (weights[order[i]] > 0);
        ++seen[order[i]];
    }

    for (auto count : seen)
        REQUIRE (count <= 1);        // no index appears twice
}

TEST_CASE ("Weighted order puts heavy entries first more often", "[dist]")
{
    const std::array<std::uint32_t, 3> weights { 80, 15, 5 };

    std::array<int, 3> firsts {};

    for (std::uint32_t seed = 0; seed < 5000; ++seed)
    {
        Pcg32 rng { seed };
        std::array<std::uint32_t, 3> scratch {}, order {};

        REQUIRE (dist::weightedOrder (rng, weights.data(), 3, scratch.data(), order.data()) == 3);
        ++firsts[order[0]];
    }

    INFO ("firsts " << firsts[0] << " " << firsts[1] << " " << firsts[2]);
    CHECK (firsts[0] > 3800);
    CHECK (firsts[0] < 4200);
    CHECK (firsts[2] < 350);
}

TEST_CASE ("drawBool follows its percentage", "[dist]")
{
    Pcg32 rng { 3 };
    int trues = 0;

    for (int i = 0; i < 100000; ++i)
        if (dist::drawBool (rng, 35))
            ++trues;

    CHECK (trues > 34000);
    CHECK (trues < 36000);

    CHECK_FALSE (dist::drawBool (rng, 0));
    CHECK (dist::drawBool (rng, 100));
}

TEST_CASE ("Golden distribution file matches this build", "[dist][golden]")
{
    const auto file = juce::File (SHUFFLEFX_GOLDEN_DIR).getChildFile ("distributions_v1.json");
    INFO ("golden file: " << file.getFullPathName());
    REQUIRE (file.existsAsFile());

    juce::var root;
    REQUIRE (juce::JSON::parse (file.loadFileAsString(), root).wasOk());
    REQUIRE (static_cast<int> (root["format"]) == 1);

    const auto shapeFromName = [] (const juce::String& name)
    {
        if (name == "uniform")    return Shape::uniform;
        if (name == "centred")    return Shape::centred;
        if (name == "lowBiased")  return Shape::lowBiased;
        if (name == "highBiased") return Shape::highBiased;
        FAIL ("unknown shape name: " << name);
        return Shape::uniform;
    };

    auto* draws = root["drawCases"].getArray();
    REQUIRE (draws != nullptr);
    REQUIRE (draws->size() > 0);

    for (const auto& c : *draws)
    {
        const auto steps = static_cast<std::uint32_t> (static_cast<int> (c["steps"]));
        const auto shape = shapeFromName (c["shape"].toString());
        INFO ("draw case " << c["shape"].toString() << " steps " << static_cast<int> (steps));

        Pcg32 rng { static_cast<std::uint64_t> (c["seed"].toString().getHexValue64()) };

        for (const auto& expected : *c["draws"].getArray())
            REQUIRE (dist::drawIndex (rng, steps, shape) == static_cast<std::uint32_t> (static_cast<int> (expected)));
    }

    auto* histograms = root["histogramCases"].getArray();
    REQUIRE (histograms != nullptr);

    for (const auto& c : *histograms)
    {
        const auto steps = static_cast<std::uint32_t> (static_cast<int> (c["steps"]));
        const auto shape = shapeFromName (c["shape"].toString());
        INFO ("histogram case " << c["shape"].toString() << " steps " << static_cast<int> (steps));

        Pcg32 rng { static_cast<std::uint64_t> (c["seed"].toString().getHexValue64()) };
        std::vector<int> counts (steps, 0);

        for (int i = 0, n = static_cast<int> (c["draws"]); i < n; ++i)
            ++counts[dist::drawIndex (rng, steps, shape)];

        auto* expected = c["counts"].getArray();
        REQUIRE (expected != nullptr);
        REQUIRE (expected->size() == static_cast<int> (steps));

        for (std::uint32_t i = 0; i < steps; ++i)
            REQUIRE (counts[i] == static_cast<int> ((*expected)[static_cast<int> (i)]));
    }

    auto* weighted = root["weightedCases"].getArray();
    REQUIRE (weighted != nullptr);

    for (const auto& c : *weighted)
    {
        auto* weightArray = c["weights"].getArray();
        REQUIRE (weightArray != nullptr);

        std::vector<std::uint32_t> weights;
        for (const auto& w : *weightArray)
            weights.push_back (static_cast<std::uint32_t> (static_cast<int> (w)));

        const auto seed = static_cast<std::uint64_t> (c["seed"].toString().getHexValue64());
        const auto count = static_cast<std::uint32_t> (weights.size());

        Pcg32 choiceRng { seed };
        for (const auto& expected : *c["choices"].getArray())
            REQUIRE (dist::weightedChoice (choiceRng, weights.data(), count)
                     == static_cast<std::uint32_t> (static_cast<int> (expected)));

        Pcg32 orderRng { seed };
        std::vector<std::uint32_t> scratch (count), order (count);
        const auto written = dist::weightedOrder (orderRng, weights.data(), count, scratch.data(), order.data());

        auto* expectedOrder = c["order"].getArray();
        REQUIRE (expectedOrder != nullptr);
        REQUIRE (written == static_cast<std::uint32_t> (expectedOrder->size()));

        for (std::uint32_t i = 0; i < written; ++i)
            REQUIRE (order[i] == static_cast<std::uint32_t> (static_cast<int> ((*expectedOrder)[static_cast<int> (i)])));
    }
}
