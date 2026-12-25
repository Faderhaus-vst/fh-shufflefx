#include "dsp/NextShuffle.h"

namespace shufflefx
{

NextShuffle::NextShuffle() = default;

NextShuffle::~NextShuffle() { stop(); }

bool NextShuffle::follow (const Question& question, double nowMs)
{
    if (! seen.has_value() || *seen != question)
    {
        seen = question;
        changedMs = nowMs;
    }

    const std::scoped_lock guard (lock);

    if (ready.has_value() && ready->first == question)
        return true;

    const auto isRunning = running.has_value() && ! abandon.load() && running->question == question;

    if (isRunning || (next.has_value() && next->question == question))
        return false;

    // What was prepared or is on its way answers a question nobody asks any more.
    ready.reset();
    next.reset();

    if (running.has_value())
        abandon.store (true);

    if (atOnce || nowMs - changedMs >= quietMs)
    {
        atOnce = false;
        begin (question, false);
    }

    return false;
}

void NextShuffle::ask (const Question& question)
{
    const std::scoped_lock guard (lock);

    if (ready.has_value() && ready->first == question)
        return;

    if (running.has_value() && ! abandon.load() && running->urgent && running->question == question)
        return;

    if (next.has_value() && next->urgent && next->question == question)
        return;

    ready.reset();
    begin (question, true);
}

std::optional<NextShuffle::Answer> NextShuffle::take (const Question& question)
{
    const std::scoped_lock guard (lock);

    if (! ready.has_value() || ! (ready->first == question))
        return {};

    auto answer = std::move (ready->second);
    ready.reset();
    atOnce = true;
    return answer;
}

void NextShuffle::stop()
{
    {
        const std::scoped_lock guard (lock);
        worker.signalThreadShouldExit();
        abandon.store (true);
        next.reset();
    }

    wake.notify_all();
    worker.stopThread (-1);

    running.reset();
    ready.reset();
    seen.reset();
    atOnce = false;
    quietPool.reset();
    urgentPool.reset();
}

void NextShuffle::begin (const Question& question, bool urgent)
{
    next = Job { question, urgent };

    if (running.has_value())
        abandon.store (true);

    if (! worker.isThreadRunning())
        worker.startThread (juce::Thread::Priority::low);

    wake.notify_all();
}

void NextShuffle::work()
{
    for (;;)
    {
        Job job;

        {
            std::unique_lock guard (lock);
            wake.wait (guard, [this] { return next.has_value() || worker.threadShouldExit(); });

            if (worker.threadShouldExit())
                return;

            job = std::move (*next);
            next.reset();
            running = job;
            abandon.store (false);
        }

        ++jobs;
        worker.beAt (job.urgent ? juce::Thread::Priority::normal : juce::Thread::Priority::low);

        // One checker renders on this thread and stops at the first candidate that passes; four render side
        // by side. Which candidate wins is the same.
        auto& pool = job.urgent ? urgentPool : quietPool;

        if (pool == nullptr)
            pool = std::make_unique<quality::Pool> (job.urgent ? quality::Pool::defaultSize() : 1);

        Answer answer;
        answer.history = job.question.history;
        answer.seed = quality::pickShuffle (job.question.seed, answer.history, job.question.kept, job.question.standing,
                                            *pool, nullptr, &abandon);

        const std::scoped_lock guard (lock);
        running.reset();

        if (! abandon.load())
            ready.emplace (std::move (job.question), std::move (answer));
    }
}

} // namespace shufflefx
