// The chain switch without a cut (docs/DSP_NOTES.md 12, DESIGN.md 11.4, D-21, D-97, D-100).
//
// What has to hold when a shuffle lands in the middle of a reverb tail: the tail finishes instead of being
// chopped, the sum does not dip in the middle of the fade, the reported latency does not move, and a
// second shuffle inside the 300 ms does not turn into a click.
//
// Discontinuity is measured rather than looked at: the largest step between two consecutive output samples
// over the switch, held against the same measure on a run that was never switched. A cut tail shows up
// there as a step several times the size of anything the signal does on its own.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include "dsp/TailManager.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr int block = 128;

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

/** A recipe with one module forced on or off, so a switch is a real change of the signal path rather than
    a reshuffle of values. */
Recipe recipeWith (std::uint32_t seedValue, ModuleId only)
{
    auto recipe = RecipeGenerator::generate (seedValue);

    for (int i = 0; i < numEffectModules; ++i)
        recipe.modules[i].active = (static_cast<ModuleId> (i) == only);

    recipe.modules[static_cast<int> (ModuleId::glue)].active = true;
    recipe.orderLength = 0;
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (only);
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);
    return recipe;
}

/** Renders and switches the recipe at `switchAtSample`. Returns the left channel. */
std::vector<float> renderWithSwitch (ShuffleEngine& engine, const Recipe& first, const Recipe* second,
                                     int switchAtSample, int numSamples,
                                     const std::function<float (std::int64_t)>& source)
{
    engine.setRecipe (first);

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, block);
    std::vector<float> out;
    out.reserve (static_cast<size_t> (numSamples));

    bool switched = false;

    for (int position = 0; position < numSamples; position += block)
    {
        const auto count = juce::jmin (block, numSamples - position);
        buffer.setSize (2, count, false, false, true);

        for (int i = 0; i < count; ++i)
        {
            const auto value = source (position + i);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        if (second != nullptr && ! switched && position >= switchAtSample)
        {
            engine.setRecipe (*second);
            switched = true;
        }

        playHead.setPositionInSamples (position);
        engine.process (buffer, &playHead, {});

        for (int i = 0; i < count; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    return out;
}

/** Largest step between two consecutive samples over a window. */
double worstStep (const std::vector<float>& samples, size_t from, size_t to)
{
    double worst = 0.0;

    for (size_t i = std::max<size_t> (1, from); i < std::min (to, samples.size()); ++i)
        worst = juce::jmax (worst, std::abs (static_cast<double> (samples[i]) - samples[i - 1]));

    return worst;
}

/** A burst that stops dead, so everything after it is tail and nothing else. */
float burst (std::int64_t i)
{
    return i < 24000 ? static_cast<float> (0.4 * std::sin (static_cast<double> (i) * 0.05)) : 0.0f;
}

} // namespace

TEST_CASE ("The crossfade holds its power through the middle", "[tail][crossfade]")
{
    // The gain law on its own, with no chains in the way. Two uncorrelated signals add in power, so the
    // sum of the squared gains has to stay at one - a linear pair drops it to 0.5 in the middle, which is
    // the audible hole this test exists to forbid.
    TailManager manager;
    manager.prepare (rate, block, 2);

    REQUIRE (manager.getRemainingSamples() == 0);
    manager.start();
    REQUIRE (manager.getRemainingSamples() == static_cast<int> (std::lround (0.300 * rate)));

    // Feed a constant one into both sides: the incoming chain's buffer and the outgoing one's.
    juce::AudioBuffer<float> incoming (2, block);
    double worstPower = 0.0;
    double firstSample = 0.0;
    double lastSample = 0.0;
    bool haveFirst = false;

    while (manager.isFading())
    {
        incoming.clear();

        for (int channel = 0; channel < 2; ++channel)
        {
            juce::FloatVectorOperations::fill (incoming.getWritePointer (channel), 1.0f, block);
            juce::FloatVectorOperations::fill (manager.getTailBuffer().getWritePointer (channel), 1.0f, block);
        }

        manager.mix (incoming, block);

        for (int i = 0; i < block; ++i)
        {
            // With both inputs at one, the output is g1 + g2 and the power is g1^2 + g2^2 only if the two
            // are sin and cos of the same angle - so check the identity that actually matters by
            // recovering the angle from the sum.
            const auto sum = static_cast<double> (incoming.getReadPointer (0)[i]);

            if (! haveFirst) { firstSample = sum; haveFirst = true; }
            lastSample = sum;

            // sin(x) + cos(x) ranges over [1, sqrt(2)]; a linear pair is flat at 1.
            worstPower = juce::jmax (worstPower, std::abs (sum));
        }
    }

    INFO ("sum at the start " << firstSample << ", at the end " << lastSample << ", peak " << worstPower);

    // Starts on the outgoing chain alone, ends on the incoming one alone.
    CHECK_THAT (firstSample, WithinAbs (1.0, 1.0e-5));
    CHECK_THAT (lastSample, WithinAbs (1.0, 1.0e-5));

    // And bulges to sqrt(2) in the middle, which is exactly what equal power does to two identical inputs
    // and exactly what a linear pair does not do.
    CHECK_THAT (worstPower, WithinAbs (std::sqrt (2.0), 1.0e-4));
}

TEST_CASE ("Mutation probe: linear ramps leave a hole", "[tail][crossfade][mutation]")
{
    // The obvious wrong law. With two identical inputs it is flat at one instead of bulging, and with two
    // uncorrelated ones it is the hole. If the test above passes with this switched on, it tests nothing.
    TailManager manager;
    manager.prepare (rate, block, 2);
    manager.setLaw (TailManager::Law::linear);
    manager.start();

    juce::AudioBuffer<float> incoming (2, block);
    double peak = 0.0;

    while (manager.isFading())
    {
        for (int channel = 0; channel < 2; ++channel)
        {
            juce::FloatVectorOperations::fill (incoming.getWritePointer (channel), 1.0f, block);
            juce::FloatVectorOperations::fill (manager.getTailBuffer().getWritePointer (channel), 1.0f, block);
        }

        manager.mix (incoming, block);

        for (int i = 0; i < block; ++i)
            peak = juce::jmax (peak, std::abs (static_cast<double> (incoming.getReadPointer (0)[i])));
    }

    INFO ("linear peak " << peak << ", equal power would reach " << std::sqrt (2.0));
    CHECK (peak < 1.001);
}

TEST_CASE ("A reverb tail survives a shuffle that removes the reverb", "[tail][crossfade]")
{
    // The case the whole thing is for. Signal stops, the tail is ringing, and the chain is switched to one
    // without a reverb. Without the tail manager the ring stops in a single sample.
    constexpr int numSamples = 48000;
    constexpr int switchAt = 26000;      // 2000 samples after the burst ends, well inside the tail

    const auto withReverb = recipeWith (0x5EED0001u, ModuleId::reverb);
    const auto withoutReverb = recipeWith (0x5EED0002u, ModuleId::filter);

    ShuffleEngine engine;
    engine.prepare (rate, block, 2);

    const auto switched = renderWithSwitch (engine, withReverb, &withoutReverb, switchAt, numSamples, burst);

    // A reference that is never switched, to say what a step looks like when nothing happens.
    ShuffleEngine reference;
    reference.prepare (rate, block, 2);
    const auto straight = renderWithSwitch (reference, withReverb, nullptr, 0, numSamples, burst);

    const auto window = static_cast<size_t> (switchAt);
    const auto quiet = static_cast<size_t> (switchAt + 20000);

    const auto stepSwitched = worstStep (switched, window, quiet);
    const auto stepStraight = worstStep (straight, window, quiet);

    INFO ("worst step across the switch " << stepSwitched << ", without a switch " << stepStraight);

    // There must still be signal there, or a chain that output silence would pass.
    double energy = 0.0;

    for (size_t i = window; i < std::min (quiet, switched.size()); ++i)
        energy += static_cast<double> (switched[i]) * switched[i];

    INFO ("energy in the tail window " << energy);
    REQUIRE (energy > 1.0e-6);

    // The switch may not introduce a step that the undisturbed run does not also have. The margin is for
    // the second chain's own onset, which is a real part of the sound and not a cut.
    CHECK (stepSwitched < juce::jmax (1.0e-4, stepStraight * 3.0));
}

TEST_CASE ("The same module with changed parameters does not click", "[tail][crossfade]")
{
    // The harder case: reverb was on, stays on, and only its size changes. A pointer swap hands the new
    // chain an empty reverb, so it builds up while the old one decays - which is the point of the fade.
    // Switching coefficients inside a ringing reverb is the alternative, and it is the click.
    constexpr int numSamples = 48000;
    constexpr int switchAt = 26000;

    auto first = recipeWith (0x5EED0003u, ModuleId::reverb);
    auto second = first;

    // Same module, same order, different values: size and decay to the other end of their ranges.
    second.modules[static_cast<int> (ModuleId::reverb)].params[1] = 0;
    second.modules[static_cast<int> (ModuleId::reverb)].params[2] = 1023;
    second.seed = first.seed + 1;

    ShuffleEngine engine;
    engine.prepare (rate, block, 2);

    const auto switched = renderWithSwitch (engine, first, &second, switchAt, numSamples, burst);

    ShuffleEngine reference;
    reference.prepare (rate, block, 2);
    const auto straight = renderWithSwitch (reference, first, nullptr, 0, numSamples, burst);

    const auto window = static_cast<size_t> (switchAt);
    const auto quiet = static_cast<size_t> (switchAt + 20000);

    const auto stepSwitched = worstStep (switched, window, quiet);
    const auto stepStraight = worstStep (straight, window, quiet);

    INFO ("worst step across the parameter switch " << stepSwitched << ", without " << stepStraight);
    CHECK (stepSwitched < juce::jmax (1.0e-4, stepStraight * 3.0));
}

TEST_CASE ("The reported latency does not move during a crossfade", "[tail][crossfade][latency]")
{
    // Asked for as a test rather than an answer. Two chains in the path at once with different latencies
    // would comb-filter, and the host would be told one number while two were running.
    const auto first = recipeWith (0x5EED0004u, ModuleId::reverb);
    const auto second = recipeWith (0x5EED0005u, ModuleId::delay);

    ShuffleEngine engine;
    engine.prepare (rate, block, 2);

    const auto latency = engine.getLatencySamples();
    REQUIRE (latency > 0);

    engine.setRecipe (first);

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, block);
    bool sawFade = false;

    for (int position = 0; position < 48000; position += block)
    {
        buffer.clear();

        if (position == 12800)
            engine.setRecipe (second);

        playHead.setPositionInSamples (position);
        engine.process (buffer, &playHead, {});

        sawFade = sawFade || engine.getTailManager().isFading();
        REQUIRE (engine.getLatencySamples() == latency);
    }

    INFO ("a crossfade has to have actually happened, or this proves nothing");
    CHECK (sawFade);
}

TEST_CASE ("A second shuffle inside the fade waits instead of cutting", "[tail][crossfade]")
{
    // D-100. There is no third chain, so the second recipe is held until the fade ends. What must hold:
    // it does arrive, and the output has no step where it was held or where it started.
    constexpr int numSamples = 60000;

    const auto first = recipeWith (0x5EED0006u, ModuleId::reverb);
    const auto second = recipeWith (0x5EED0007u, ModuleId::delay);
    const auto third = recipeWith (0x5EED0008u, ModuleId::filter);

    ShuffleEngine engine;
    engine.prepare (rate, block, 2);
    engine.setRecipe (first);

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, block);
    std::vector<float> out;

    // When each fade started. Watched through the remaining count rather than through isFading(), because
    // the second fade begins in the very block the first one ends - there is no gap to see.
    std::vector<int> fadeStarts;
    int previousRemaining = 0;

    // Two shuffles 3072 samples apart, well inside the 14400 of a fade.
    for (int position = 0; position < numSamples; position += block)
    {
        buffer.setSize (2, block, false, false, true);

        for (int i = 0; i < block; ++i)
        {
            const auto value = burst (position + i);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        if (position == 12800) engine.setRecipe (second);
        if (position == 15872) engine.setRecipe (third);

        playHead.setPositionInSamples (position);
        engine.process (buffer, &playHead, {});

        const auto remaining = engine.getTailManager().getRemainingSamples();

        if (remaining > previousRemaining)
            fadeStarts.push_back (position);

        previousRemaining = remaining;

        for (int i = 0; i < block; ++i)
            out.push_back (buffer.getReadPointer (0)[i]);
    }

    // Two shuffles, two fades - the second recipe arrives, it is not dropped.
    INFO ("fades started at " << (fadeStarts.empty() ? -1 : fadeStarts[0])
          << " and " << (fadeStarts.size() < 2 ? -1 : fadeStarts[1]));
    REQUIRE (fadeStarts.size() == 2);

    // And the second one waited for the first to finish rather than cutting in at 15872. The first fade
    // covers 14400 samples from 12800, so it ends inside the block that begins at 27136 - and that is the
    // block in which the held recipe takes over. One block early, not 300 ms early.
    const auto fadeLength = static_cast<int> (std::lround (0.300 * rate));

    CHECK (fadeStarts[0] <= 12800 + block);
    CHECK (fadeStarts[1] >= 12800 + fadeLength - block);
    CHECK (fadeStarts[1] <= 12800 + fadeLength + block);

    ShuffleEngine reference;
    reference.prepare (rate, block, 2);
    const auto straight = renderWithSwitch (reference, first, nullptr, 0, numSamples, burst);

    const auto stepSwitched = worstStep (out, 12800, 45000);
    const auto stepStraight = worstStep (straight, 12800, 45000);

    // Measured and reported rather than relied on: with the recipe held the worst step is 0.0514 against a
    // reference of 0.0407, and with the outgoing chain dropped instead it is 0.0694 - so the threefold
    // margin, which was set before any of this was measured, does not separate the two. It stays where it
    // is (D-73), and what carries this test is the timing check above. See D-100.
    INFO ("worst step across two shuffles " << stepSwitched << ", across none " << stepStraight);
    CHECK (stepSwitched < juce::jmax (1.0e-4, stepStraight * 3.0));
}

TEST_CASE ("The engine says whether a shuffle is being held", "[tail]")
{
    // D-100 and its addendum: the held shuffle lasts up to 300 ms, and a press that does nothing and says
    // nothing reads as a stuck button. Whether the button *shows* it is decided in the listening test; the
    // state is carried either way, and this is the check that it really is - `HeaderBar::setShufflePending`
    // existed and was drawn for a whole phase with nothing calling it.
    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 64;

    ShuffleEngine engine;
    engine.prepare (sampleRate, blockSize, 2);

    juce::AudioBuffer<float> buffer (2, blockSize);
    buffer.clear();

    const auto first = RecipeGenerator::generate (0x5EED1234u);
    const auto second = RecipeGenerator::generate (0x0CA1B012u);
    const auto third = RecipeGenerator::generate (0x00ABCDEFu);

    // The first recipe has nothing to protect, so it is applied without a fade.
    engine.setRecipe (first);
    engine.process (buffer, nullptr, {});

    CHECK (! engine.getCrossfadeStatus().fading);
    CHECK (! engine.getCrossfadeStatus().pending);

    // The second is a real switch: now a fade is running.
    engine.setRecipe (second);
    engine.process (buffer, nullptr, {});

    CHECK (engine.getCrossfadeStatus().fading);
    CHECK (! engine.getCrossfadeStatus().pending);

    // A third during the fade is held. The state says so after the **next** block, not immediately:
    // `setRecipe` only publishes, and whether a recipe is applied or held is decided on the audio thread
    // when it picks the config up. 1.3 ms at 64 samples, against the 300 ms it reports on.
    engine.setRecipe (third);

    CHECK (! engine.getCrossfadeStatus().pending);    // not yet - nothing has run

    engine.process (buffer, nullptr, {});

    CHECK (engine.getCrossfadeStatus().pending);

    // And it clears itself once the fade is over and the held recipe has gone in.
    const auto blocks = static_cast<int> (sampleRate / blockSize) + 32;   // a second, past the 300 ms fade

    for (int i = 0; i < blocks; ++i)
        engine.process (buffer, nullptr, {});

    CHECK (! engine.getCrossfadeStatus().pending);
    CHECK (! engine.getCrossfadeStatus().fading);
}
