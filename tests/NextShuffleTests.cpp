// The shuffle that is worked out before it is asked for (D-146): the same answer as `pickShuffle`, only to the
// question that is asked, and never in the way.

#include <catch2/catch_test_macros.hpp>

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "dsp/NextShuffle.h"

using namespace shufflefx;
using Question = NextShuffle::Question;

namespace
{

Question questionFor (std::uint32_t seed) { return { seed, {}, {}, RecipeGenerator::generate (seed) }; }

/** What the shuffle takes when nothing is prepared and nothing runs in parallel to it. */
NextShuffle::Answer directly (const Question& question)
{
    quality::Pool pool;
    NextShuffle::Answer answer { 0, question.history };
    answer.seed = quality::pickShuffle (question.seed, answer.history, question.kept, question.standing, pool);
    return answer;
}

std::optional<NextShuffle::Answer> waitFor (NextShuffle& next, const Question& question)
{
    for (int i = 0; i < 6000; ++i)
    {
        if (auto answer = next.take (question))
            return answer;

        juce::Thread::sleep (5);
    }

    return {};
}

void prepare (NextShuffle& next, const Question& question, double from)
{
    for (int i = 0; i < 6000 && ! next.follow (question, from + i * 5.0); ++i)
        juce::Thread::sleep (5);
}

} // namespace

TEST_CASE ("The prepared shuffle is the one the check would have taken, walk and history", "[nextshuffle]")
{
    NextShuffle next;
    auto quiet = questionFor (0x5EED0001u), urgent = quiet;

    // A few in a row, so the list of what was heard fills up on the way.
    for (int i = 0; i < 4; ++i)
    {
        INFO ("shuffle " << i);
        const auto expected = directly (quiet);

        prepare (next, quiet, i * 100000.0);
        const auto prepared = next.take (quiet);
        REQUIRE (prepared.has_value());
        CHECK (prepared->seed == expected.seed);
        CHECK (prepared->history == expected.history);

        // Once: the answer is used up.
        CHECK (! next.take (quiet).has_value());

        next.ask (urgent);
        const auto asked = waitFor (next, urgent);
        REQUIRE (asked.has_value());
        CHECK (asked->seed == expected.seed);
        CHECK (asked->history == expected.history);

        quiet = { expected.seed, expected.history, {}, RecipeGenerator::generate (expected.seed) };
        urgent = quiet;
    }
}

TEST_CASE ("A held module goes into the prepared shuffle", "[nextshuffle]")
{
    auto question = questionFor (0x5EED1234u);
    const auto module = static_cast<ModuleId> (question.standing.order[0]);
    overrides::toggleLock (question.kept, question.standing, question.standing, module);
    question.kept = overrides::afterShuffle (question.kept);

    NextShuffle next;
    prepare (next, question, 0.0);
    const auto prepared = next.take (question);
    REQUIRE (prepared.has_value());
    CHECK (prepared->seed == directly (question).seed);
}

TEST_CASE ("What was prepared counts for nothing once something has changed", "[nextshuffle]")
{
    NextShuffle next;
    const auto before = questionFor (0x5EED0001u);
    prepare (next, before, 0.0);

    auto style = before;
    style.seed = seed::withMode (style.seed, seed::modeOf (style.seed) == Mode::dirty ? Mode::subtle : Mode::dirty);
    CHECK (! next.take (style).has_value());

    auto held = before;
    held.kept.modules["gate"].locked = true;
    CHECK (! next.take (held).has_value());

    auto heard = before;
    heard.history.add (variety::of (before.standing));
    CHECK (! next.take (heard).has_value());

    auto standing = before;
    standing.standing.orderLength--;
    CHECK (! next.take (standing).has_value());

    CHECK (next.take (before).has_value());
}

TEST_CASE ("It waits until things are quiet, and gives up a job nobody wants", "[nextshuffle]")
{
    NextShuffle next;

    // A question that changes all the time - somebody turns a knob - starts nothing.
    for (int i = 0; i < 40; ++i)
    {
        next.follow (questionFor (0x5EED0000u + static_cast<std::uint32_t> (i)), i * 33.0);
        next.follow (questionFor (0x5EED0000u + static_cast<std::uint32_t> (i)), i * 33.0 + 20.0);
    }

    juce::Thread::sleep (30);
    CHECK (next.getNumJobs() == 0);

    // Changed while it is being prepared: the answer is to the later question.
    const auto first = questionFor (0x5EED0100u), second = questionFor (0x5EED0200u);
    next.follow (first, 10000.0);
    next.follow (first, 10000.0 + NextShuffle::quietMs);

    while (next.getNumJobs() == 0)
        juce::Thread::sleep (1);

    next.follow (second, 10500.0);
    prepare (next, second, 11000.0);
    CHECK (! next.take (first).has_value());
    const auto answer = next.take (second);
    REQUIRE (answer.has_value());
    CHECK (answer->seed == directly (second).seed);
    CHECK (next.getNumJobs() == 2);
}

TEST_CASE ("A click into the preparation gets the real answer, not what the broken off job had", "[nextshuffle]")
{
    // The common case of a second quick click: the same question, already on its way, and now urgent.
    const auto question = questionFor (0x5EED0400u);
    const auto expected = directly (question);

    for (const auto wait : { 0, 10, 40 })
    {
        INFO ("after " << wait << " ms");
        NextShuffle next;
        next.follow (question, 0.0);
        next.follow (question, NextShuffle::quietMs);

        while (next.getNumJobs() == 0)
            juce::Thread::sleep (1);

        juce::Thread::sleep (wait);
        next.ask (question);
        const auto answer = waitFor (next, question);
        REQUIRE (answer.has_value());
        CHECK (answer->seed == expected.seed);
        CHECK (answer->history == expected.history);
        CHECK (next.getNumJobs() == 2);
    }
}

TEST_CASE ("Asking again and again is one job, and it can be stopped at any time", "[nextshuffle]")
{
    const auto question = questionFor (0x5EED0300u);

    {
        NextShuffle next;

        for (int i = 0; i < 20; ++i)
        {
            next.ask (question);
            juce::Thread::sleep (2);
        }

        CHECK (waitFor (next, question).has_value());
        CHECK (next.getNumJobs() == 1);

        // Stopped, and started again.
        next.stop();
        next.ask (question);
        CHECK (waitFor (next, question).has_value());
    }

    // Gone at every stage of a job, quiet or urgent, without waiting for its end.
    for (const auto wait : { 0, 1, 5, 20, 60, 120 })
        for (const auto urgent : { false, true })
        {
            NextShuffle next;

            if (urgent)
                next.ask (question);
            else
                for (const auto t : { 0.0, 1000.0 })
                    next.follow (question, t);

            juce::Thread::sleep (wait);
            next.stop();
            CHECK (! next.take (question).has_value());
        }
}
