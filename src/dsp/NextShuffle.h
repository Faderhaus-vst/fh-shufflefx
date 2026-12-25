#pragma once

#include "core/Overrides.h"
#include "core/Recipe.h"
#include "core/Variety.h"
#include "dsp/QualityCheck.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>

namespace shufflefx
{

/** Works out what SHUFFLE takes next, on a thread of its own (D-146).

    `quality::pickShuffle` renders every candidate before it takes one, and that is several hundred
    milliseconds nobody should wait for. It is a pure function of the `Question`, so it can run before it is
    asked: the answer is the same one, bit for bit, and it only counts while the question is still the same.

    One worker, one job at a time. A quiet job runs on that thread alone and at low priority; one that a
    click waits for runs at normal priority and renders side by side. A job nobody wants any more is given up
    within a block. Everything here is called from the message thread. */
class NextShuffle
{
public:
    /** Everything `pickShuffle` reads. */
    struct Question
    {
        std::uint32_t seed = 0;
        variety::History history;
        Overrides kept;
        Recipe standing;

        bool operator== (const Question&) const = default;
    };

    struct Answer
    {
        std::uint32_t seed = 0;
        variety::History history;         ///< with the new seed in it
    };

    NextShuffle();
    ~NextShuffle();

    /** Called regularly with what a shuffle would ask right now. Once that has been the same for `quietMs` -
        after a shuffle at once - the answer is prepared. True when it is there. */
    bool follow (const Question& question, double nowMs);

    /** Somebody is waiting for this one. Asking again changes nothing. */
    void ask (const Question& question);

    /** The answer, once, if there is one to exactly this question. */
    std::optional<Answer> take (const Question& question);

    /** Gives up whatever runs, waits for the thread and lets go of the engines. The next call starts again. */
    void stop();

    /** Jobs begun so far. What a drag must not drive up. */
    int getNumJobs() const noexcept { return jobs.load(); }

    static constexpr double quietMs = 300.0;

private:
    struct Job { Question question; bool urgent = false; };

    class Worker final : public juce::Thread
    {
    public:
        explicit Worker (NextShuffle& ownerToUse) : juce::Thread ("ShuffleFX next shuffle"), owner (ownerToUse) {}
        void run() override { owner.work(); }
        void beAt (Priority priority) { setPriority (priority); }

    private:
        NextShuffle& owner;
    };

    void begin (const Question& question, bool urgent);     ///< `lock` is held
    void work();

    Worker worker { *this };
    std::atomic<int> jobs { 0 };

    std::mutex lock;
    std::condition_variable wake;
    std::optional<Job> next, running;                       ///< under `lock`
    std::optional<std::pair<Question, Answer>> ready;       ///< under `lock`
    std::atomic<bool> abandon { false };                    ///< set under `lock`, read by the renders

    // Message thread.
    std::optional<Question> seen;
    double changedMs = 0.0;
    bool atOnce = false;

    // Worker, or `stop` once the worker has gone.
    std::unique_ptr<quality::Pool> quietPool, urgentPool;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NextShuffle)
};

} // namespace shufflefx
