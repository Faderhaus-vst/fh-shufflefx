// What a second complete chain costs (DESIGN 12.2, D-97).
//
// DESIGN asks for two complete A/B chains, all modules including the oversampler. That is a statement about
// memory and CPU that has never been counted, and it has to be counted before the crossfade is built on it
// rather than discovered afterwards.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"

#include <algorithm>
#include <memory>
#include <vector>

using namespace shufflefx;

TEST_CASE ("The cost of a second complete engine", "[cost][statistics]")
{
    constexpr double rate = 48000.0;
    constexpr int block = 64;          // the worst case a host is likely to ask for
    constexpr double seconds = 5.0;

    // Every figure is the best of five runs, not a single one. Three was not enough: the test still went
    // red twice while an unrelated build was running on the same machine, and a red that means "something
    // else was busy" teaches people to ignore red. Wall clock under whatever else the machine
    // is doing has a long upper tail and a hard floor: the fastest run is the one least disturbed, and it
    // is the only estimate of the actual work that is stable enough to assert on. Measured single-shot,
    // this test saw one engine at 3.5 percent and two at anything from 7 to 11.
    constexpr int repeats = 5;

    // A recipe with everything the chain can run, so neither engine idles.
    auto full = RecipeGenerator::generate (0x12345678u);

    for (int i = 0; i < numEffectModules; ++i)
        full.modules[i].active = true;

    full.orderLength = 0;

    for (int i = 0; i < numModules; ++i)
        full.order[full.orderLength++] = static_cast<std::uint8_t> (i);

    // `keepFading` restarts the crossfade every block, so the engine never leaves the state in which both
    // of its chains run. That is the comparison that says whether the idle chain is really idle; an
    // absolute percentage would say it too, but only in a Release build.
    // The same seed with nothing switched on. Not silence: the oversampler and the limiter run whatever
    // the recipe says, because the reported latency must not move with it (DESIGN 11.4, D-44, D-85). So
    // this is the floor a plugin instance costs when every module is out of the chain, and the ratio
    // against it is what says what the modules themselves cost - a number that means the same thing
    // tomorrow, unlike a percentage (D-101).
    auto bare = RecipeGenerator::generate (0x12345678u);

    for (int i = 0; i < numModules; ++i)
        bare.modules[i].active = false;

    bare.orderLength = 0;
    bare.slotCount = 0;

    const auto once = [&] (int engines, bool keepFading,
                           GlueModule::WindowMinimum window, bool analyzerOn = true,
                           bool emptyChain = false)
    {
        std::vector<std::unique_ptr<ShuffleEngine>> chain;

        for (int i = 0; i < engines; ++i)
        {
            chain.push_back (std::make_unique<ShuffleEngine>());
            chain.back()->prepare (rate, block, 2);
            chain.back()->setRecipe (emptyChain ? bare : full);
            chain.back()->getGlue().setWindowMinimumMethod (window);
            chain.back()->getAnalyzer().setEnabled (analyzerOn);
        }

        juce::AudioBuffer<float> buffer (2, block);
        const auto blocks = static_cast<int> (seconds * rate / block);

        if (keepFading)
        {
            // One block applies the first recipe to the active chain; a second setRecipe then performs a
            // real switch, so the outgoing chain holds the full recipe as well. Without this the tail
            // chain is still on its empty default and the measurement says nothing about two full chains.
            buffer.clear();

            for (auto& engine : chain)
            {
                engine->process (buffer, nullptr, {});
                engine->setRecipe (full);
                engine->process (buffer, nullptr, {});
            }
        }

        const auto start = juce::Time::getHighResolutionTicks();

        for (int b = 0; b < blocks; ++b)
        {
            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < block; ++i)
                    buffer.getWritePointer (channel)[i] = testsignal::drumLoop (b * block + i, rate);

            for (auto& engine : chain)
            {
                if (keepFading)
                    engine->getTailManager().start();

                engine->process (buffer, nullptr, {});
            }
        }

        const auto elapsed = juce::Time::highResolutionTicksToSeconds (
            juce::Time::getHighResolutionTicks() - start);

        return 100.0 * elapsed / seconds;
    };

    // Interleaved, not one configuration after the other. Every figure here is used as a *ratio* against
    // another, and two figures taken from separate blocks of time carry whatever the machine was doing in
    // between - which is how this test came to fail once while an unrelated build was running. Round robin
    // makes the four measurements share the same conditions; the minimum over the rounds does the rest.
    struct Round { double one, two, scan, fading, noAnalyzer, empty; };
    std::vector<Round> rounds;

    for (int round = 0; round < repeats; ++round)
        rounds.push_back ({ once (1, false, GlueModule::WindowMinimum::deque),
                            once (2, false, GlueModule::WindowMinimum::deque),
                            once (1, false, GlueModule::WindowMinimum::linearScan),
                            once (1, true, GlueModule::WindowMinimum::deque),
                            once (1, false, GlueModule::WindowMinimum::deque, false),
                            once (1, false, GlueModule::WindowMinimum::deque, true, true) });

    // **Absolute figures are the fastest of the rounds. Ratios come from one round, not from two minima.**
    //
    // Those are different rules and both are in CLAUDE.md, and this test used the first one for both until
    // it went red twice with nothing wrong: `one` took its minimum from a lucky round and `two` from a less
    // lucky one, and the quotient of two independently minimised numbers is not a quotient that happened
    // anywhere. That is the mistake D-101 was written about, in miniature and inside the test that
    // D-101 came from.
    //
    // The estimator for a ratio is the **median** of the per-round ratios, not the minimum and not the
    // quotient of two minima. A minimum is the right estimator for a single figure, where the danger is
    // only in one direction - a disturbed run is slower, never faster. A ratio is claimed from both sides
    // here ("about two, not more and not less"), and a minimum would hide a regression on the upper side
    // exactly as reliably as it removes noise on the lower one.
    //
    // Measured across four runs of this test: the fastest round's quotient wandered between 1.97 and 2.39,
    // the median between 2.02 and 2.14. The band below is 1.7 to 2.3 and only the second of those fits
    // inside it.
    const auto medianRatio = [&rounds] (double Round::* a, double Round::* b)
    {
        std::vector<double> ratios;

        for (const auto& round : rounds)
            ratios.push_back (round.*a / juce::jmax (0.001, round.*b));

        std::sort (ratios.begin(), ratios.end());

        return ratios[ratios.size() / 2];
    };

    const auto minimumOf = [&rounds] (double Round::* field)
    {
        auto smallest = 1.0e9;

        for (const auto& round : rounds)
            smallest = juce::jmin (smallest, round.*field);

        return smallest;
    };

    const auto one = minimumOf (&Round::one);
    const auto two = minimumOf (&Round::two);
    const auto scan = minimumOf (&Round::scan);
    const auto fading = minimumOf (&Round::fading);
    const auto noAnalyzer = minimumOf (&Round::noAnalyzer);
    const auto empty = minimumOf (&Round::empty);

    // Vocabulary, since D-97 is read off these numbers: since the TailManager an *engine* holds two chains
    // and runs one of them, so "one engine" below is the steady load of a plugin instance, not of a chain.
    UNSCOPED_INFO ("one engine: " << one << " percent of a core, two engines: " << two
                   << " percent, factor " << (two / juce::jmax (0.001, one)));

    // The sizes that dominate, from the constants in the modules. Counted rather than guessed, and stated
    // so that the number in the report can be checked against the code.
    const auto delayLine = 4.0 * rate * 2 * sizeof (float);                        // 4 s, stereo
    const auto tapeLine = CharacterModule::nominalDelaySeconds * rate * 2 * sizeof (float) * 2;
    const auto modulationLine = 0.030 * rate * 2 * sizeof (float);
    const auto reverbLines = (8 * 1617 + 6 * 556) * 2 * sizeof (double) * 2;       // combs and allpasses
    const auto perChain = delayLine + tapeLine + modulationLine + reverbLines;

    UNSCOPED_INFO ("dominant buffers per chain: " << (perChain / 1024.0) << " kB, of which the delay is "
                   << (delayLine / 1024.0) << " kB; an engine holds two chains, so "
                   << (2.0 * perChain / 1024.0) << " kB per instance (DESIGN 11.4)");

    // What is asserted is the architectural claim, not the absolute figure: a second instance costs a
    // second instance and nothing worse. The absolute numbers are a finding and live in D-97.
    const auto secondEngine = medianRatio (&Round::two, &Round::one);
    UNSCOPED_INFO ("two engines / one, median over the rounds: " << secondEngine);

    CHECK (secondEngine < 2.3);
    CHECK (secondEngine > 1.7);

    // And the claim the TailManager rests on (DESIGN 11.4, D-97): the second chain inside one engine costs
    // nothing while it is not fading. Held as a ratio rather than as a percentage, so it means the same in
    // both build configurations.
    UNSCOPED_INFO ("limiter window as a linear scan: " << scan << " percent, as a deque: " << one);

    // The Analyzer runs whether or not an editor is open, so what it costs is a permanent cost and belongs
    // measured rather than assumed (D-103). Back to back in this run, like everything else here.
    UNSCOPED_INFO ("with the Analyzer: " << one << " percent, without it: " << noAnalyzer
                   << ", difference " << (one - noAnalyzer));

    UNSCOPED_INFO ("one engine in permanent crossfade: " << fading << " percent, idle " << one
                   << ", factor " << (fading / juce::jmax (0.001, one)));

    const auto crossfade = medianRatio (&Round::fading, &Round::one);
    UNSCOPED_INFO ("crossfade / idle, median over the rounds: " << crossfade);

    CHECK (crossfade > 1.5);

    // **The figure that survives the session** (D-101): what the twelve modules cost over an instance that
    // runs only the oversampler and the limiter. A percentage is relative to whatever this machine was
    // doing this afternoon; this ratio is not.
    const auto modules = medianRatio (&Round::one, &Round::empty);

    UNSCOPED_INFO ("full chain: " << one << " percent, empty chain: " << empty
                   << " percent; the twelve modules cost " << modules
                   << " times the bare instance (median over the rounds)");

    // Bounds set before the measurement, and both are architectural rather than a target. Below: the
    // modules have to cost something, or they are not running. Above: ten times the floor would mean one
    // instance is worth ten, and that is a runaway rather than a chain.
    CHECK (modules > 1.0);
    CHECK (modules < 10.0);
}
