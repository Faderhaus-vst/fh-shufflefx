#include "dsp/QualityCheck.h"

#include "core/OverrideRules.h"
#include "core/RecipeGenerator.h"
#include "core/Seed.h"
#include "dsp/ShuffleEngine.h"

#include <algorithm>
#include <cmath>
#include <future>

namespace shufflefx::quality
{

namespace
{

constexpr int blockSize = 4096;
constexpr double twoPi = 6.283185307179586;

double secondsPerBeat() noexcept { return 60.0 / probeBpm; }
int signalSamples() noexcept { return static_cast<int> (std::lround (probeBars * 4 * secondsPerBeat() * probeSampleRate)); }
int totalSamples() noexcept { return signalSamples() + static_cast<int> (std::lround (probeTailSeconds * probeSampleRate)); }
int at (double seconds) noexcept { return static_cast<int> (std::lround (seconds * probeSampleRate)); }

/** A fixed transport: playing from bar 1 at 120 BPM in 4/4. */
class ProbePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void moveTo (std::int64_t sample)
    {
        const auto seconds = static_cast<double> (sample) / probeSampleRate;

        position.setBpm (probeBpm);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * probeBpm / 60.0);
        position.setPpqPositionOfLastBarStart (std::floor (seconds * probeBpm / 60.0 / 4.0) * 4.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

private:
    PositionInfo position;
};

/** RBJ biquad, double precision, one channel. */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    static Biquad make (int kind, double hz, double q)
    {
        const auto w = twoPi * hz / probeSampleRate;
        const auto cw = std::cos (w), sw = std::sin (w);
        const auto alpha = sw / (2.0 * q);
        Biquad f;
        double a0 = 1.0 + alpha;

        if (kind == 0)          // low-pass
        {
            f.b0 = (1.0 - cw) / 2.0; f.b1 = 1.0 - cw; f.b2 = (1.0 - cw) / 2.0;
        }
        else if (kind == 1)     // high-pass
        {
            f.b0 = (1.0 + cw) / 2.0; f.b1 = -(1.0 + cw); f.b2 = (1.0 + cw) / 2.0;
        }
        else                    // band-pass, 0 dB peak
        {
            f.b0 = alpha; f.b1 = 0.0; f.b2 = -alpha;
        }

        f.a1 = -2.0 * cw;
        f.a2 = 1.0 - alpha;
        f.b0 /= a0; f.b1 /= a0; f.b2 /= a0; f.a1 /= a0; f.a2 /= a0;
        return f;
    }

    double process (double x) noexcept
    {
        const auto y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

/** Energy shares of the three bands over [from, to), as dB of the band relative to the whole. */
struct Balance
{
    double total = 0.0, low = 0.0, high = 0.0, harsh = 0.0;
};

Balance balanceOf (const float* mono, int from, int to)
{
    auto lowA = Biquad::make (0, 150.0, 0.7071), lowB = Biquad::make (0, 150.0, 0.7071);
    auto highA = Biquad::make (1, 5000.0, 0.7071), highB = Biquad::make (1, 5000.0, 0.7071);
    auto harsh = Biquad::make (2, 3500.0, 0.8);

    double sumAll = 0.0, sumLow = 0.0, sumHigh = 0.0, sumHarsh = 0.0;

    // The filters run from the start so their state is settled by the time the window opens.
    for (int i = 0; i < to; ++i)
    {
        const auto x = static_cast<double> (mono[i]);
        const auto l = lowB.process (lowA.process (x));
        const auto h = highB.process (highA.process (x));
        const auto m = harsh.process (x);

        if (i < from)
            continue;

        sumAll += x * x;
        sumLow += l * l;
        sumHigh += h * h;
        sumHarsh += m * m;
    }

    const auto db = [] (double v) { return 10.0 * std::log10 (v + 1.0e-20); };

    Balance b;
    b.total = db (sumAll / std::max (1, to - from));
    b.low = db (sumLow) - db (sumAll);
    b.high = db (sumHigh) - db (sumAll);
    b.harsh = db (sumHarsh) - db (sumAll);
    return b;
}

/** RBJ high shelf, for the K weighting below. */
Biquad highShelf (double hz, double q, double gainDb)
{
    const auto a = std::pow (10.0, gainDb / 40.0);
    const auto w = twoPi * hz / probeSampleRate;
    const auto cw = std::cos (w), sw = std::sin (w);
    const auto alpha = sw / (2.0 * q);
    const auto root = 2.0 * std::sqrt (a) * alpha;

    Biquad f;
    const auto a0 = (a + 1.0) - (a - 1.0) * cw + root;
    f.b0 = a * ((a + 1.0) + (a - 1.0) * cw + root) / a0;
    f.b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cw) / a0;
    f.b2 = a * ((a + 1.0) + (a - 1.0) * cw - root) / a0;
    f.a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cw) / a0;
    f.a2 = ((a + 1.0) - (a - 1.0) * cw - root) / a0;
    return f;
}

/** The signal as the autogain hears it: K weighted, ITU-R BS.1770 (the same stages as in Glue). A level
    compared any other way would fault chains the autogain matched correctly - a lo-fi band-pass loses the
    kick's energy and keeps its loudness. */
std::vector<float> kWeighted (const std::vector<float>& mono)
{
    auto shelf = highShelf (1681.97, 0.7071752, 3.99984);
    auto highPass = Biquad::make (1, 38.13547, 0.5003271);
    std::vector<float> out (mono.size());

    for (size_t i = 0; i < mono.size(); ++i)
        out[i] = static_cast<float> (highPass.process (shelf.process (mono[i])));

    return out;
}

double rmsDb (const float* mono, int from, int to)
{
    double sum = 0.0;

    for (int i = from; i < to; ++i)
        sum += static_cast<double> (mono[i]) * mono[i];

    return 10.0 * std::log10 (sum / std::max (1, to - from) + 1.0e-20);
}

/** Deterministic white noise in -1..1. */
struct Lcg
{
    std::uint32_t state = 0x2545F491u;

    double next() noexcept
    {
        state = state * 1664525u + 1013904223u;
        return static_cast<double> (state >> 8) / 8388607.5 - 1.0;
    }
};

std::vector<float> buildProbe()
{
    const auto n = totalSamples();
    const auto signalEnd = signalSamples();
    std::vector<float> out (static_cast<size_t> (n), 0.0f);

    Lcg noise;
    auto hatFilter = Biquad::make (1, 7000.0, 0.7071);
    auto snareFilter = Biquad::make (2, 1800.0, 0.6);

    // A minor 7 for the first bar, F major 7 for the second; each voice a soft saw with eight partials.
    const double chords[2][4] = { { 220.0, 261.63, 329.63, 392.0 }, { 174.61, 220.0, 261.63, 329.63 } };

    const auto spb = secondsPerBeat();
    double kickPhase = 0.0;

    for (int i = 0; i < n; ++i)
    {
        const auto t = i / probeSampleRate;
        const auto white = noise.next();
        const auto hatNoise = hatFilter.process (white);
        const auto snareNoise = snareFilter.process (white);

        if (i >= signalEnd)
            continue;    // the noise generators keep running so the probe does not depend on its length

        const auto beatPos = t / spb;
        const auto beat = static_cast<int> (beatPos);
        const auto inBeat = (beatPos - beat) * spb;           // seconds since the beat
        const auto eighth = std::fmod (beatPos * 2.0, 1.0) * spb * 0.5;

        double x = 0.0;

        // Kick on 1 and 3, plus the "and" of 3 in the second bar.
        const auto beatInBar = beat % 4;
        double kickAge = -1.0;

        if (beatInBar == 0 || beatInBar == 2)
            kickAge = inBeat;
        else if (beat == 6 && inBeat >= spb * 0.5)
            kickAge = inBeat - spb * 0.5;

        if (kickAge >= 0.0 && kickAge < 0.4)
        {
            const auto freq = 50.0 + 90.0 * std::exp (-kickAge * 30.0);
            kickPhase += twoPi * freq / probeSampleRate;
            x += std::sin (kickPhase) * std::exp (-kickAge * 9.0) * 0.55;
        }
        else
        {
            kickPhase = 0.0;
        }

        // Snare on 2 and 4.
        if (beatInBar == 1 || beatInBar == 3)
            x += (snareNoise * 0.9 + std::sin (twoPi * 190.0 * inBeat) * 0.25) * std::exp (-inBeat * 22.0) * 0.5;

        // Hats on every eighth, quieter off the beat.
        x += hatNoise * std::exp (-eighth * 60.0) * (std::fmod (beatPos, 1.0) < 0.5 ? 0.22 : 0.13);

        // The pad, with a short fade at the bar line and at the very end.
        const auto bar = std::min (beat / 4, 1);
        const auto barT = t - bar * 4 * spb;
        auto env = std::min (1.0, barT / 0.02) * std::min (1.0, (4 * spb - barT) / 0.02);

        double pad = 0.0;

        for (auto f : chords[bar])
            for (int k = 1; k <= 8; ++k)
                pad += std::sin (twoPi * f * k * t + k) / (k * 1.6);

        x += pad * env * 0.035;

        out[static_cast<size_t> (i)] = static_cast<float> (x);
    }

    return out;
}

struct DryReference
{
    double levelDb = 0.0;
    Balance balance;
};

const DryReference& dryReference()
{
    static const DryReference reference = []
    {
        const auto& p = probe();
        DryReference r;
        const auto weighted = kWeighted (p);
        r.levelDb = rmsDb (weighted.data(), at (1.0), signalSamples());
        r.balance = balanceOf (p.data(), at (1.0), signalSamples());
        return r;
    }();

    return reference;
}

} // namespace

const char* nameOf (Problem p) noexcept
{
    switch (p)
    {
        case Problem::none:      return "ok";
        case Problem::notFinite: return "not finite";
        case Problem::clipping:  return "clipping";
        case Problem::tooQuiet:  return "too quiet";
        case Problem::levelJump: return "level jump";
        case Problem::runaway:   return "runaway";
        case Problem::ringing:   return "ringing";
        case Problem::bassLoss:  return "bass loss";
        case Problem::dull:      return "dull";
        case Problem::harsh:     return "harsh";
        case Problem::boomy:     return "boomy";
    }

    return "?";
}

const std::vector<float>& probe()
{
    static const std::vector<float> signal = buildProbe();
    return signal;
}

Checker::Checker() : engine (std::make_unique<ShuffleEngine>()) {}
Checker::~Checker() = default;

Report Checker::check (const Recipe& recipe)
{
    const auto& input = probe();
    const auto n = static_cast<int> (input.size());

    // A new engine every time: nothing from the previous candidate may leak into this one. `prepare` on the
    // old one was not enough - something survived it, and the same recipe measured 0.0 once and 0.1 the
    // next time, which let a shuffle pick a chain that then failed the same check.
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    engine = std::make_unique<ShuffleEngine>();
    engine->prepare (probeSampleRate, blockSize, 2);
    engine->setRecipe (recipe);
    lastPrepareMs = juce::Time::getMillisecondCounterHiRes() - t0;

    // The autogain rises over two seconds on purpose (D-18), longer than the probe gives it. What the check
    // has to judge is the level it settles at, so it follows at once here.
    engine->getGlue().setAutogainSmoothingEnabled (false);

    left.assign (static_cast<size_t> (n), 0.0f);
    right.assign (static_cast<size_t> (n), 0.0f);

    ProbePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, blockSize);
    double demandSum = 0.0, gainSum = 0.0;
    int gainBlocks = 0;

    for (int position = 0; position < n; position += blockSize)
    {
        const auto count = std::min (blockSize, n - position);
        buffer.setSize (2, count, false, false, true);

        for (int i = 0; i < count; ++i)
            buffer.getWritePointer (0)[i] = buffer.getWritePointer (1)[i] = input[static_cast<size_t> (position + i)];

        playHead.moveTo (position);
        engine->process (buffer, &playHead, {});

        if (position >= at (1.0) && position + count <= signalSamples())
        {
            demandSum += engine->getGlue().getRequiredGainDb();
            gainSum += engine->getGlue().getAutogainDb();
            ++gainBlocks;
        }

        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + count, left.begin() + position);
        std::copy (buffer.getReadPointer (1), buffer.getReadPointer (1) + count, right.begin() + position);
    }

    Report report;
    report.demandDb = gainBlocks > 0 ? demandSum / gainBlocks : 0.0;
    report.gainDb = gainBlocks > 0 ? gainSum / gainBlocks : 0.0;
    std::vector<float> mono (static_cast<size_t> (n));
    bool finite = true;

    for (int i = 0; i < n; ++i)
    {
        const auto l = left[static_cast<size_t> (i)], r = right[static_cast<size_t> (i)];

        if (! std::isfinite (l) || ! std::isfinite (r))
        {
            finite = false;
            break;
        }

        report.peak = std::max (report.peak, static_cast<double> (std::max (std::abs (l), std::abs (r))));
        mono[static_cast<size_t> (i)] = 0.5f * (l + r);
    }

    if (! finite)
    {
        report.problem = Problem::notFinite;
        report.score = 1000.0;
        return report;
    }

    const auto& dry = dryReference();
    const auto end = signalSamples();
    const auto bar = at (4 * secondsPerBeat());

    const auto weighted = kWeighted (mono);
    report.levelDb = rmsDb (weighted.data(), at (1.0), end) - dry.levelDb;
    report.growthDb = rmsDb (mono.data(), bar + at (1.0), bar + at (2.0)) - rmsDb (mono.data(), at (1.0), at (2.0));
    report.tailDb = rmsDb (weighted.data(), end + at (1.0), std::min (n, end + at (1.5))) - dry.levelDb;
    report.tailDecayDb = rmsDb (weighted.data(), end + at (0.25), end + at (0.5)) - dry.levelDb - report.tailDb;

    const auto wet = balanceOf (mono.data(), at (1.0), end);
    report.lowDb = wet.low - dry.balance.low;
    report.highDb = wet.high - dry.balance.high;
    report.harshDb = wet.harsh - dry.balance.harsh;

    // Every threshold adds how far it was missed; the first one in this order names the problem.
    const auto& L = limits;
    const auto over = [&report] (bool failed, double by, Problem p)
    {
        if (! failed)
            return;

        report.score += std::max (0.1, by);

        if (report.problem == Problem::none)
            report.problem = p;
    };

    over (report.peak > L.maxPeak, (report.peak - L.maxPeak) * 100.0, Problem::clipping);
    over (report.levelDb < L.minLevelDb, L.minLevelDb - report.levelDb, Problem::tooQuiet);
    over (std::abs (report.levelDb) > L.maxLevelJumpDb, std::abs (report.levelDb) - L.maxLevelJumpDb, Problem::levelJump);
    over (report.growthDb > L.maxGrowthDb, report.growthDb - L.maxGrowthDb, Problem::runaway);
    // A room or an echo that dies away is the point of having one. What fails is a tail that is still loud
    // a second on, or one that barely decays at all - a resonance or a feedback holding a note.
    const auto holding = report.tailDb > L.quietTailDb && report.tailDecayDb < L.minTailDecayDb;
    over (report.tailDb > L.maxTailDb || holding,
          std::max (report.tailDb - L.maxTailDb, holding ? L.minTailDecayDb - report.tailDecayDb : 0.0),
          Problem::ringing);
    over (-report.lowDb > L.maxBassLossDb, -report.lowDb - L.maxBassLossDb, Problem::bassLoss);
    over (-report.highDb > L.maxHighLossDb, -report.highDb - L.maxHighLossDb, Problem::dull);
    over (report.harshDb > L.maxHarshGainDb, report.harshDb - L.maxHarshGainDb, Problem::harsh);
    over (report.lowDb > L.maxBoomGainDb, report.lowDb - L.maxBoomGainDb, Problem::boomy);

    return report;
}

Recipe effectiveFor (std::uint32_t candidate, const Overrides& kept, const Recipe& standing)
{
    auto stored = kept;
    const auto locks = overrides::locksFor (stored, standing);

    auto recipe = RecipeGenerator::generate (candidate, locks);
    overrides::applyOrder (recipe, stored);

    auto effective = overrides::applyTo (recipe, stored);

    if (overrides::holdLocks (stored, recipe, effective))
        effective = overrides::applyTo (recipe, stored);

    return effective;
}

Pool::Pool()
{
    const auto threads = juce::jlimit (1, 4, juce::SystemStats::getNumCpus());

    for (int i = 0; i < threads; ++i)
        checkers.push_back (std::make_unique<Checker>());
}

Pool::~Pool() = default;

std::uint32_t pickShuffle (std::uint32_t current, variety::History& history, const Overrides& kept,
                           const Recipe& standing, Pool& pool, int* checks)
{
    const auto fingerprintFor = [] (std::uint32_t candidate) { return variety::of (RecipeGenerator::generate (candidate)); };

    if (history.getSize() == 0)
        history.add (fingerprintFor (current));

    // The walk first, which is cheap: every candidate new enough to be worth a render, in walk order.
    struct Candidate
    {
        std::uint32_t value;
        variety::Fingerprint print;
        double score;
    };

    // In walk order: first every candidate new enough, then - only if none of those sounds right - the
    // others, most distant first. A good chain a little like one heard before beats a new one that is not
    // good; that is the order the user asked for (D-143).
    std::vector<Candidate> fresh, stale;
    std::vector<double> staleDistance;
    auto candidate = current;

    for (int attempt = 0; attempt < variety::maxCandidates * 2
                          && static_cast<int> (fresh.size()) < maxChecksPerShuffle; ++attempt)
    {
        candidate = seed::nextForShuffle (candidate);
        const auto print = fingerprintFor (candidate);
        const auto d = history.nearest (print);

        if (d >= variety::minimumDistance)
        {
            fresh.push_back ({ candidate, print, -1.0 });
        }
        else
        {
            // Insertion keeps the most distant first and, among equals, walk order.
            auto at = stale.size();

            while (at > 0 && staleDistance[at - 1] < d)
                --at;

            stale.insert (stale.begin() + static_cast<std::ptrdiff_t> (at), { candidate, print, -1.0 });
            staleDistance.insert (staleDistance.begin() + static_cast<std::ptrdiff_t> (at), d);
        }
    }

    auto queue = fresh;

    for (const auto& c : stale)
        if (static_cast<int> (queue.size()) < maxChecksPerShuffle)
            queue.push_back (c);

    // The renders, a batch at a time. The first passing candidate in queue order wins, so the result is the
    // same with one thread or four.
    int used = 0;

    for (size_t start = 0; start < queue.size(); start += static_cast<size_t> (pool.size()))
    {
        const auto end = std::min (queue.size(), start + static_cast<size_t> (pool.size()));
        std::vector<std::future<double>> running;

        for (auto i = start; i < end; ++i)
        {
            auto& checker = pool[static_cast<int> (i - start)];
            const auto value = queue[i].value;

            running.push_back (std::async (std::launch::async, [&checker, value, &kept, &standing]
            {
                return checker.check (effectiveFor (value, kept, standing)).score;
            }));
        }

        for (auto i = start; i < end; ++i)
            queue[i].score = running[i - start].get();

        used += static_cast<int> (end - start);

        for (auto i = start; i < end; ++i)
        {
            if (queue[i].score <= 0.0)
            {
                if (checks != nullptr)
                    *checks = used;

                history.add (queue[i].print);
                return queue[i].value;
            }
        }
    }

    if (checks != nullptr)
        *checks = used;

    // Nothing passed: the least bad of everything rendered.
    const auto best = std::min_element (queue.begin(), queue.end(),
                                        [] (const Candidate& a, const Candidate& b) { return a.score < b.score; });
    history.add (best->print);
    return best->value;
}

} // namespace shufflefx::quality
