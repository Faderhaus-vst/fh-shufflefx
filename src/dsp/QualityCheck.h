#pragma once

#include "core/Overrides.h"
#include "core/Recipe.h"
#include "core/Variety.h"

#include <memory>
#include <vector>

namespace shufflefx
{

class ShuffleEngine;

/** The listening check after SHUFFLE (D-143).

    A shuffle draws inside rules, and rules alone still let through chains that sound broken: a feedback that
    builds up, a ring that keeps singing after the music stopped, highs ground to a hiss, the bass gone.
    So every candidate is rendered offline over a short internal probe - two bars of drums and a chord at
    120 BPM, then silence - and measured against the dry probe. A candidate that fails is skipped and the
    next one along the same deterministic walk is tried; locked modules are part of every candidate, so
    they are never what changes.

    Pure function of the recipe: the probe is generated, not loaded, the engine is prepared fresh for every
    check, and the render uses its own fixed play head. The same recipe gives the same report on every
    machine. Message thread only - it allocates. */
namespace quality
{

/** Why a candidate failed. The first that applies is reported; the score counts all of them. */
enum class Problem : std::uint8_t
{
    none,
    notFinite,     ///< NaN or infinity anywhere
    clipping,      ///< samples at full scale after the limiter
    tooQuiet,      ///< the level dropped more than the autogain could bring back
    levelJump,     ///< more than 3 dB louder or quieter than the dry probe
    runaway,       ///< the second bar is much louder than the first: feedback building up
    ringing,       ///< a tail that stays loud or does not decay: a held resonance or feedback
    bassLoss,      ///< the low end is gone
    dull,          ///< the highs are gone
    harsh,         ///< the upper mids are pushed far above the dry balance
    boomy          ///< the low end is pushed far above the dry balance
};

const char* nameOf (Problem p) noexcept;

struct Report
{
    Problem problem = Problem::none;

    /** 0 for a pass; otherwise the summed distance past every threshold, in dB. Lower is better: when no
        candidate passes, the one with the lowest score is taken. */
    double score = 0.0;

    double levelDb = 0.0;       ///< wet minus dry, settled part of the probe
    double peak = 0.0;          ///< largest absolute sample
    double growthDb = 0.0;      ///< second bar minus first bar
    double tailDb = -120.0;     ///< a second after the probe stopped, relative to the dry level
    double tailDecayDb = 0.0;   ///< how much the tail fell from 0.25 s to 1 s after the stop
    double lowDb = 0.0;         ///< share of the low band, wet minus dry
    double highDb = 0.0;        ///< share of the high band, wet minus dry
    double harshDb = 0.0;       ///< share of the 2-6 kHz band, wet minus dry
    double demandDb = 0.0;      ///< what the autogain asked for, averaged over the settled part
    double gainDb = 0.0;        ///< what it applied, the same way

    bool passed() const noexcept { return problem == Problem::none; }
};

/** The thresholds, in one place so a test can name them. */
struct Limits
{
    double maxLevelJumpDb = 3.0;
    double minLevelDb = -12.0;
    double maxPeak = 0.995;
    double maxGrowthDb = 6.0;
    double maxTailDb = -15.0;        ///< a second after the probe stopped, relative to the dry level
    double quietTailDb = -32.0;      ///< below this a tail counts as gone, however slowly it fades
    double minTailDecayDb = 6.0;     ///< over the 0.75 s from 0.25 s to 1 s after the stop
    double maxBassLossDb = 12.0;
    double maxHighLossDb = 15.0;
    double maxHarshGainDb = 9.0;
    double maxBoomGainDb = 9.0;
};

inline constexpr double probeSampleRate = 22050.0;
inline constexpr double probeBpm = 120.0;
inline constexpr int probeBars = 2;
inline constexpr double probeTailSeconds = 1.5;

/** The probe, mono, at `probeSampleRate`: kick, snare and hats with a two-chord pad, two bars, then
    silence. Deterministic; a checksum test pins it. */
const std::vector<float>& probe();

class Checker
{
public:
    Checker();
    ~Checker();

    /** Renders `recipe` exactly as the engine would play it at Amount 1 and full mix. */
    Report check (const Recipe& recipe);

    /** The rendered output of the last check, left channel. For the example files and for tests. */
    const std::vector<float>& lastLeft() const noexcept { return left; }
    const std::vector<float>& lastRight() const noexcept { return right; }

    Limits limits;
    double lastPrepareMs = 0.0;

private:
    std::unique_ptr<ShuffleEngine> engine;
    std::vector<float> left, right;
};

/** How many candidates SHUFFLE renders at most before it takes the least bad one. */
inline constexpr int maxChecksPerShuffle = 12;    // three batches of four at most

/** What a candidate seed would play once the shuffle has run: the overrides a shuffle keeps (`kept`, from
    `overrides::forShuffle`), the locks read against the recipe standing now, the hand-dragged order and the
    held locks - the same steps as `refreshRecipe` in the processor. Locked modules are in every candidate
    unchanged, so the check never rolls them again. */
Recipe effectiveFor (std::uint32_t candidate, const Overrides& kept, const Recipe& standing);

/** One checker per thread, so the candidates of a shuffle are rendered side by side. */
class Pool
{
public:
    Pool();
    ~Pool();

    int size() const noexcept { return static_cast<int> (checkers.size()); }
    Checker& operator[] (int i) noexcept { return *checkers[static_cast<size_t> (i)]; }

private:
    std::vector<std::unique_ptr<Checker>> checkers;
};

/** The next seed for SHUFFLE (D-141, D-143): the variety walk, and every candidate that is new enough is
    rendered and checked. The first candidate along the walk that is new and passes is taken; candidates are
    rendered in batches on the pool's threads, but which one wins depends only on the walk, never on timing.
    After `maxChecksPerShuffle` renders the new candidate with the lowest score wins; if nothing was new, the
    most distant one, as without the check. `checks` reports how many renders it took. */
std::uint32_t pickShuffle (std::uint32_t current, variety::History& history, const Overrides& kept,
                           const Recipe& standing, Pool& pool, int* checks = nullptr);

} // namespace quality
} // namespace shufflefx
