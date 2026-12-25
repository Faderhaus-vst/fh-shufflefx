#pragma once

#include "core/Overrides.h"
#include "core/Recipe.h"
#include "core/Variety.h"

#include <atomic>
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
    machine. It allocates, so never on the audio thread; one thread at a time per object. */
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
    boomy,         ///< the low end is pushed far above the dry balance
    tooMild        ///< the chain leaves the sound about as it was (D-147)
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

    /** How far the chain moved the sound from the dry probe (D-147): the mean distance in dB between the two
        spectrograms, 20 bands by 46 ms, each with its own level taken out. A louder or quieter copy of the
        input is 0; what counts is a different spectrum or a different rhythm. */
    double changeDb = 0.0;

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

    /** The least a shuffle may change the sound, per mode: Subtle, Rhythmic, Dirty, Chaos. The untouched
        probe through Glue measures 0.65. */
    double minChangeDb[4] = { 3.0, 7.0, 7.0, 8.0 };
    double oneEffectShare = 0.75;    ///< one effect alone need not do as much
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

    /** Renders `recipe` exactly as the engine would play it at Amount 1 and full mix. Once `abandon` is set it
        gives up within a block, and the report means nothing. */
    Report check (const Recipe& recipe, const std::atomic<bool>* abandon = nullptr);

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
inline constexpr int maxChecksPerShuffle = 20;    // five groups of four at most; only long chains need them

/** Rendered together, and the winner is taken from them. A constant, never the number of threads: the same
    shuffle must give the same chain on every machine. */
inline constexpr std::size_t candidatesPerGroup = 4;

/** What a candidate seed would play once the shuffle has run: the overrides a shuffle keeps (`kept`, from
    `overrides::afterShuffle`), the locks read against the recipe standing now, the hand-dragged order and the
    held locks - the same steps as `refreshRecipe` in the processor. Locked modules are in every candidate
    unchanged, so the check never rolls them again. */
Recipe effectiveFor (std::uint32_t candidate, const Overrides& kept, const Recipe& standing);

/** One checker per thread, so the candidates of a shuffle are rendered side by side. A pool of one renders on
    the thread that asks. */
class Pool
{
public:
    explicit Pool (int threads = defaultSize());
    ~Pool();

    /** Four, or as many as the machine has. */
    static int defaultSize();

    int size() const noexcept { return static_cast<int> (checkers.size()); }
    Checker& operator[] (int i) noexcept { return *checkers[static_cast<size_t> (i)]; }

private:
    std::vector<std::unique_ptr<Checker>> checkers;
};

/** The next seed for SHUFFLE (D-141, D-143): the variety walk, and every candidate that is new enough is
    rendered and checked, in groups of `candidatesPerGroup`. The first group with a passing candidate decides:
    in Subtle its first one, in the other modes the one that changes the sound most (D-147). Which one wins
    depends only on the walk, never on timing or on the number of threads.
    After `maxChecksPerShuffle` renders the new candidate with the lowest score wins; if nothing was new, the
    most distant one, as without the check. `checks` reports how many renders it took. Once `abandon` is set
    it returns soon, and what it returns means nothing. */
std::uint32_t pickShuffle (std::uint32_t current, variety::History& history, const Overrides& kept,
                           const Recipe& standing, Pool& pool, int* checks = nullptr,
                           const std::atomic<bool>* abandon = nullptr);

} // namespace quality
} // namespace shufflefx
