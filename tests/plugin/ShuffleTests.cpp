// SHUFFLE through the real processor and the real editor (D-146).

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

#include <cstdio>
#include <ctime>

using namespace shufflefx;

namespace
{

/** A processor with files of its own. */
struct Studio
{
    Studio() { folder.createDirectory(); }
    ~Studio() { processor.reset(); folder.deleteRecursively(); }

    void prepare()
    {
        for (; ! processor->prepareShuffle (clock); clock += 5.0)
            juce::Thread::sleep (5);
    }

    void finish()
    {
        while (! processor->finishShuffle())
            juce::Thread::sleep (2);
    }

    /** What the shuffle has to come out as. */
    juce::String expected() const
    {
        const auto& state = processor->getChainState();
        seed::Parsed parsed;
        REQUIRE (seed::parse (state.seed, parsed) == seed::ParseResult::ok);
        quality::Pool pool;
        auto heard = history;
        return seed::toString (quality::pickShuffle (seed::withMode (parsed.value, state.nextMode), heard, overrides::afterShuffle (state.overrides),
                                                     processor->getRecipe(), pool), currentGeneratorVersion);
    }

    juce::StringArray written() const { return persist::History (folder.getChildFile ("history.jsonl")).recent(); }

    juce::File folder = juce::File::createTempFile ("shufflefx-test");
    std::unique_ptr<ShuffleFXProcessor> processor = std::make_unique<ShuffleFXProcessor> (folder.getChildFile ("history.jsonl"),
                                                                                         folder.getChildFile ("favorites.json"));
    variety::History history;            ///< what the instance has heard: nothing, for the first shuffle
    double clock = 0.0;
};

#if JUCE_WINDOWS
double cpuMs()
{
    FILETIME made, gone, kernel, user;
    GetProcessTimes (GetCurrentProcess(), &made, &gone, &kernel, &user);
    const auto ms = [] (const FILETIME& t) { return static_cast<double> ((static_cast<std::uint64_t> (t.dwHighDateTime) << 32) | t.dwLowDateTime) / 10000.0; };
    return ms (kernel) + ms (user);
}
#else
double cpuMs() { return 1000.0 * static_cast<double> (std::clock()) / CLOCKS_PER_SEC; }
#endif

} // namespace

TEST_CASE ("A prepared shuffle happens with the click, an unprepared one later, and both are the same", "[plugin][shuffle]")
{
    Studio prepared, late;
    const auto expected = prepared.expected();
    const auto before = prepared.processor->getSeedText();

    prepared.prepare();

    // Prepared is not played: no seed, no history, no undo.
    CHECK (prepared.processor->getSeedText() == before);
    CHECK (prepared.written().isEmpty());
    CHECK (! prepared.processor->canUndo());

    CHECK (prepared.processor->requestShuffle());
    CHECK (prepared.processor->getSeedText() == expected);
    CHECK (! prepared.processor->finishShuffle());

    CHECK (! late.processor->requestShuffle());
    CHECK (late.processor->getSeedText() == before);
    late.finish();
    CHECK (late.processor->getSeedText() == expected);
    CHECK (late.processor->getEffectiveRecipe() == prepared.processor->getEffectiveRecipe());

    for (auto* studio : { &prepared, &late })
    {
        CHECK (studio->written() == juce::StringArray { expected });
        CHECK (studio->processor->canUndo());
        studio->processor->undo();
        CHECK (studio->processor->getSeedText() == before);
        CHECK (! studio->processor->canUndo());
    }
}

TEST_CASE ("Clicks before the shuffle has come are one shuffle, clicks after it one each", "[plugin][shuffle]")
{
    Studio studio;

    for (int i = 0; i < 5; ++i)
        CHECK (! studio.processor->requestShuffle());

    studio.finish();
    CHECK (studio.written().size() == 1);

    for (int i = 0; i < 3; ++i)
        if (! studio.processor->requestShuffle())
            studio.finish();

    CHECK (studio.written().size() == 4);
}

TEST_CASE ("What changes while a shuffle is pending counts for it, and loading a seed drops it", "[plugin][shuffle]")
{
    Studio studio;
    const auto other = seed::modeOf (initialSeedValue) == Mode::dirty ? Mode::chaos : Mode::dirty;

    CHECK (! studio.processor->requestShuffle());
    juce::Thread::sleep (20);
    studio.processor->setNextMode (other);
    const auto expected = studio.expected();
    studio.finish();
    CHECK (studio.processor->getSeedText() == expected);
    CHECK (seed::modeOf (studio.processor->getRecipe().seed) == other);

    if (! studio.processor->requestShuffle())
    {
        CHECK (studio.processor->isShufflePending());
        REQUIRE (studio.processor->setSeedText (seed::toString (0x5EED0042u)));
        CHECK (! studio.processor->isShufflePending());
        CHECK (! studio.processor->finishShuffle());
    }
}

TEST_CASE ("The editor and the processor go away in the middle of it", "[plugin][shuffle]")
{
    for (const auto wait : { 0, 5, 40, 150 })
    {
        Studio studio;
        std::unique_ptr<juce::AudioProcessorEditor> editor (studio.processor->createEditor());
        studio.processor->prepareShuffle (0.0);
        studio.processor->prepareShuffle (1000.0);
        juce::Thread::sleep (wait);
        editor.reset();
        CHECK (studio.written().isEmpty());

        editor.reset (studio.processor->createEditor());
        studio.processor->requestShuffle();
        juce::Thread::sleep (wait);
        editor.reset();
        CHECK (! studio.processor->isShufflePending());
        CHECK (! studio.processor->finishShuffle());

        // And without an editor that says so.
        studio.processor->requestShuffle();
        juce::Thread::sleep (wait);
        studio.processor.reset();
    }
}

TEST_CASE ("How long a shuffle takes and what preparing it costs", "[.shuffle-timing]")
{
    Studio studio;
    studio.processor->prepareToPlay (48000.0, 512);
    studio.prepare();
    studio.processor->requestShuffle();
    const auto nowMs = [] { return juce::Time::getMillisecondCounterHiRes(); };

    for (int i = 0; i < 12; ++i)
    {
        const auto t0 = nowMs(), c0 = cpuMs();
        studio.prepare();
        const auto t1 = nowMs(), c1 = cpuMs();
        REQUIRE (studio.processor->requestShuffle());
        const auto t2 = nowMs(), c2 = cpuMs();
        studio.processor->requestShuffle();
        const auto t3 = nowMs();
        studio.finish();
        const auto t4 = nowMs(), c4 = cpuMs();
        std::printf ("%d reels | preparing: %4.0f ms, cpu %4.0f ms | click prepared: %5.2f ms | click unprepared: returns after %5.2f ms, sound after %4.0f ms, cpu %4.0f ms\n",
                     studio.processor->reelCount(), t1 - t0, c1 - c0, t2 - t1, t3 - t2, t4 - t2, c4 - c2);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (studio.processor->createEditor());

    for (const auto wait : { 10, 60, 150 })
    {
        studio.processor->requestShuffle();
        juce::Thread::sleep (wait);
        const auto t0 = nowMs();
        studio.processor->stopShuffling();
        std::printf ("stopped after %d ms: took %.1f ms\n", wait, nowMs() - t0);
    }
}

int main (int count, char** arguments)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    return Catch::Session().run (count, arguments);
}
