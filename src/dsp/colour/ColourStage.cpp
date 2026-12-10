#include "dsp/colour/ColourStage.h"

#include "core/Hash.h"
#include "core/Recipe.h"

#include <cmath>

namespace shufflefx
{

using namespace colourdsp;

namespace
{

/** 90-degree allpass pair after Olli Niemitalo, as used by the PB Frequency Shifter (DSP_NOTES 18.4). */
constexpr double hilbertReal[4] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
constexpr double hilbertImag[4] = { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };

/** Formants of a tenor voice (frequency, level in dB, bandwidth), A E I O U. The textbook values the PB
    Formant Filter uses. */
struct Formant { double hz, db, bw; };
constexpr Formant vowels[5][5] =
{
    { { 650, 0, 80 }, { 1080, -6, 90 }, { 2650, -7, 120 }, { 2900, -8, 130 }, { 3250, -22, 140 } },
    { { 400, 0, 70 }, { 1700, -14, 80 }, { 2600, -12, 100 }, { 3200, -14, 120 }, { 3580, -20, 120 } },
    { { 290, 0, 40 }, { 1870, -15, 90 }, { 2800, -18, 100 }, { 3250, -20, 120 }, { 3540, -30, 120 } },
    { { 400, 0, 40 }, { 800, -10, 80 }, { 2600, -12, 100 }, { 2800, -12, 120 }, { 3000, -26, 120 } },
    { { 350, 0, 40 }, { 600, -20, 60 }, { 2700, -17, 100 }, { 2900, -14, 120 }, { 3300, -26, 120 } },
};

constexpr int vocoderBands = 14;

double hashUnit (std::uint32_t seed, const char* id, std::uint64_t index, std::uint32_t channel) noexcept
{
    return unitFromHash (hash (seed, id, index, channel));
}

/** Samples per note value at the clock's tempo, whole and at least 64. Switching points are decided on
    integer sample positions, never on a floating phase (CLAUDE.md, D-105). */
std::int64_t samplesPer (double quarters, const ClockInfo& clock, double sampleRate) noexcept
{
    const auto bpm = juce::jlimit (20.0, 400.0, clock.bpm);
    return juce::jmax<std::int64_t> (64, static_cast<std::int64_t> (std::llround (quarters * 60.0 / bpm * sampleRate)));
}

/** One stage of the Niemitalo allpass: y = a (x + y[n-2]) - x[n-2]. */
inline double allpassStage (double x, double a, double& x1, double& x2, double& y1, double& y2) noexcept
{
    const auto y = a * (x + y2) - x2;
    x2 = x1; x1 = x;
    y2 = y1; y1 = y;
    return y;
}

} // namespace

// =========================================================================================================
// Slot
// =========================================================================================================

void ColourSlotProcessor::prepare (double sampleRate, int maxBlockSize)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock = juce::jmax (1, maxBlockSize);

    modA.assign (static_cast<size_t> (maxBlock), 0.0);
    modB.assign (static_cast<size_t> (maxBlock), 0.0);

    ring.prepare (static_cast<int> (3.2 * sr));

    fft = std::make_unique<juce::dsp::FFT> (fftOrder);
    window.resize (static_cast<size_t> (fftSize));

    for (int j = 0; j < fftSize; ++j)
        window[static_cast<size_t> (j)] = static_cast<float> (0.5 - 0.5 * std::cos (twoPi * j / fftSize));

    for (auto& s : spectral)
    {
        s.input.assign (static_cast<size_t> (fftSize), 0.0f);
        s.output.assign (static_cast<size_t> (fftSize), 0.0f);
        s.work.assign (static_cast<size_t> (fftSize * 2), 0.0f);
        s.magnitude.assign (static_cast<size_t> (fftSize / 2 + 1), 0.0f);
        s.held.assign (static_cast<size_t> (fftSize / 2 + 1), 0.0f);
        s.phase.assign (static_cast<size_t> (fftSize / 2 + 1), 0.0f);
    }

    for (auto& line : lines)
        line.prepare (static_cast<int> (0.26 * sr));

    for (auto& shifter : shifters)
        shifter.prepare (sr, 0.09);

    reset();
}

void ColourSlotProcessor::reset()
{
    ring.reset();

    for (auto& s : spectral)
    {
        std::fill (s.input.begin(), s.input.end(), 0.0f);
        std::fill (s.output.begin(), s.output.end(), 0.0f);
        std::fill (s.held.begin(), s.held.end(), 0.0f);
        std::fill (s.phase.begin(), s.phase.end(), 0.0f);
        s.position = 0;
    }

    lastCaptureCycle = -1;
    frameCounter = 0;

    for (auto& g : grains)
        g.active = false;

    for (auto& channel : bank)
        for (auto& f : channel)
            f.reset();

    for (auto& f : analysis) f.reset();
    for (auto& e : bandEnv) e.reset();
    for (auto& f : filters) f.reset();
    for (auto& p : poles) p.reset();
    for (auto& l : lines) l.reset();
    for (auto& s : shifters) s.reset();

    lineState.fill (0.0);
    oscPhase.fill (0.0);
    allpass.fill (0.0);
    follower.reset();
    slowFollower.reset();
    gridPrimed = false;
    vowelGains.fill (0.0);
    hold = gateGain = crushPhase = 0.0;
    crushHold[0] = crushHold[1] = 0.0;
    subState = 1.0;
    subLast = feedbackL = feedbackR = 0.0;

    for (auto& h : hilbert)
        h = Hilbert {};
}

void ColourSlotProcessor::configure (ColourFx effect, std::uint32_t seedValue, int lfoShape, int lfoRate,
                                     int lfoPhaseSteps) noexcept
{
    const auto newFx = static_cast<ColourFx> (juce::jlimit (0, numColourFx - 1, static_cast<int> (effect)));
    const auto changed = newFx != fx || seedValue != seed;

    fx = newFx;
    seed = seedValue;
    hashId = info (fx).id;
    lfoCycle = rateInQuarters (juce::jlimit (0, numRates - 1, lfoRate));
    lfoPhase = 0.25 * (lfoPhaseSteps & 3);
    lfoTable.bake (static_cast<shapes::Shape> (juce::jlimit (0, numShapes - 1, lfoShape)),
                   1.0, shaperDuty, shaperSteps, shaperSmooth);

    if (changed)
        reset();
}

void ColourSlotProcessor::setMacros (double newA, double newB, double newC, double depth, int target) noexcept
{
    a = juce::jlimit (0.0, 1.0, newA);
    b = juce::jlimit (0.0, 1.0, newB);
    c = juce::jlimit (0.0, 1.0, newC);
    lfoDepth = juce::jlimit (0.0, 1.0, depth);
    lfoTarget = target == 1 ? 1 : 0;
}

void ColourSlotProcessor::process (float* left, float* right, int numSamples, const ClockInfo& clock,
                                   double intensity, int root, ColourScale scale) noexcept
{
    const auto n = juce::jmin (numSamples, maxBlock);
    blockStart = clock.sampleIndexAtBlockStart;

    // The modulation, resolved per sample. A follows Colour; the curve takes A down from there (a dip,
    // like every depth in this plugin) and swings B both ways around its drawn value.
    const auto baseA = juce::jlimit (0.0, 1.0, a * intensity);

    for (int i = 0; i < n; ++i)
    {
        const auto lfo = lfoDepth > 0.0
                             ? static_cast<double> (lfoTable.at (clock.cyclePhaseAt (i, lfoCycle, lfoPhase)))
                             : 1.0;

        modA[static_cast<size_t> (i)] = lfoTarget == 0 ? baseA * (1.0 - lfoDepth * (1.0 - lfo)) : baseA;
        modB[static_cast<size_t> (i)] = lfoTarget == 1 ? juce::jlimit (0.0, 1.0, b + lfoDepth * (lfo - 0.5)) : b;
    }

    switch (fx)
    {
        case ColourFx::freeze:    processSpectral (left, right, n, clock, true); break;
        case ColourFx::smear:     processSpectral (left, right, n, clock, false); break;
        case ColourFx::scatter:   processGrid (left, right, n, clock, false); break;
        case ColourFx::chop:      processGrid (left, right, n, clock, true); break;
        case ColourFx::cloud:     processCloud (left, right, n, clock); break;
        case ColourFx::vowel:     processVowel (left, right, n); break;
        case ColourFx::vocoder:   processVocoder (left, right, n, clock, root, scale); break;
        case ColourFx::resonator: processResonator (left, right, n, root, scale); break;
        case ColourFx::ring:      processRing (left, right, n, clock, root); break;
        case ColourFx::shift:     processShift (left, right, n); break;
        case ColourFx::crush:     processCrush (left, right, n); break;
        case ColourFx::radio:     processRadio (left, right, n, clock, false); break;
        case ColourFx::phone:     processRadio (left, right, n, clock, true); break;
        case ColourFx::warble:    processWarble (left, right, n, clock); break;
        case ColourFx::fold:      processFold (left, right, n); break;
        case ColourFx::multiband: processMultiband (left, right, n); break;
        case ColourFx::exciter:   processExciter (left, right, n); break;
        case ColourFx::sub:       processSub (left, right, n); break;
        case ColourFx::octaver:   processOctaver (left, right, n); break;
        case ColourFx::ensemble:  processEnsemble (left, right, n, clock); break;
        case ColourFx::jet:       processJet (left, right, n, clock); break;
        case ColourFx::shimmer:   processReverb (left, right, n, clock, true); break;
        case ColourFx::gated:     processReverb (left, right, n, clock, false); break;
        case ColourFx::pump:      processPump (left, right, n, clock); break;
    }
}

// --- spectral freeze and smear ----------------------------------------------------------------------------

void ColourSlotProcessor::processSpectral (float* l, float* r, int n, const ClockInfo& clock, bool freeze) noexcept
{
    // Freeze holds the spectrum of one moment and lets it sing for a whole span of bars; it re-captures on
    // a bar grid. The grid is counted in whole samples (D-105).
    static constexpr double holdQuarters[] = { 2.0, 4.0, 8.0, 16.0 };
    const auto holdSamples = samplesPer (holdQuarters[juce::jlimit (0, 3, static_cast<int> (c * 3.999))], clock, sr);

    float* io[2] = { l, r };

    for (int i = 0; i < n; ++i)
    {
        const auto index = clock.sampleIndexAt (i);

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& s = spectral[ch];
            s.input[static_cast<size_t> (s.position)] = io[ch][i];
        }

        if (((index % hop) + hop) % hop == 0)
        {
            bool capture = false;

            if (freeze)
            {
                const auto cycle = index / holdSamples;

                if (cycle != lastCaptureCycle)
                {
                    capture = true;
                    lastCaptureCycle = cycle;
                }
            }

            frameCounter = index / hop;

            // Parameters of this frame, read at its boundary.
            const auto amountA = modA[static_cast<size_t> (i)];
            const auto amountB = modB[static_cast<size_t> (i)];

            for (int ch = 0; ch < 2; ++ch)
            {
                auto& s = spectral[ch];
                const auto bins = fftSize / 2 + 1;

                for (int j = 0; j < fftSize; ++j)
                    s.work[static_cast<size_t> (j)] = s.input[static_cast<size_t> ((s.position + 1 + j) % fftSize)]
                                                      * window[static_cast<size_t> (j)];

                std::fill (s.work.begin() + fftSize, s.work.end(), 0.0f);
                fft->performRealOnlyForwardTransform (s.work.data(), true);

                for (int k = 0; k < bins; ++k)
                {
                    const auto re = s.work[static_cast<size_t> (2 * k)], im = s.work[static_cast<size_t> (2 * k + 1)];
                    s.magnitude[static_cast<size_t> (k)] = std::sqrt (re * re + im * im);
                }

                if (freeze)
                {
                    if (capture)
                        std::copy (s.magnitude.begin(), s.magnitude.end(), s.held.begin());
                }
                else
                {
                    // Smear: every bin glides towards the live spectrum with a time constant from A.
                    const auto seconds = 0.08 + amountA * amountA * 3.0;
                    const auto coefficient = static_cast<float> (1.0 - std::exp (-static_cast<double> (hop) / (seconds * sr)));

                    for (int k = 0; k < bins; ++k)
                        s.held[static_cast<size_t> (k)] += coefficient * (s.magnitude[static_cast<size_t> (k)] - s.held[static_cast<size_t> (k)]);
                }

                // Blur across neighbouring bins (Smear's B), written into `magnitude` as the output buffer.
                const auto blur = freeze ? 0.0f : static_cast<float> (amountB * 0.45);
                const auto tilt = freeze ? 0.0 : (c - 0.5) * 1.2;
                const auto liveShare = freeze ? static_cast<float> (1.0 - (0.45 + 0.55 * amountA)) : 0.0f;

                for (int k = 0; k < bins; ++k)
                {
                    const auto centre = s.held[static_cast<size_t> (k)];
                    const auto lower = k > 0 ? s.held[static_cast<size_t> (k - 1)] : centre;
                    const auto upper = k + 1 < bins ? s.held[static_cast<size_t> (k + 1)] : centre;
                    auto value = centre + blur * (0.5f * (lower + upper) - centre);

                    if (freeze)
                        value = value * (1.0f - liveShare) + s.magnitude[static_cast<size_t> (k)] * liveShare;
                    else if (k > 0)
                        value *= static_cast<float> (std::pow (static_cast<double> (k) / 64.0, tilt));

                    s.magnitude[static_cast<size_t> (k)] = value;
                }

                // Phase: the bin's own advance plus a jitter from the run-time hash. Freeze keeps the pitch
                // (small jitter, Drift = B), Smear washes it out.
                const auto jitter = freeze ? 0.05 + 0.6 * amountB : 0.9;

                for (int k = 0; k < bins; ++k)
                {
                    const auto noise = hashUnit (seed, hashId, static_cast<std::uint64_t> (frameCounter) * 4096u
                                                                   + static_cast<std::uint64_t> (k),
                                                 static_cast<std::uint32_t> (ch)) - 0.5;
                    auto ph = static_cast<double> (s.phase[static_cast<size_t> (k)])
                              + twoPi * k * hop / fftSize + jitter * twoPi * noise;
                    ph -= twoPi * std::floor (ph / twoPi);
                    s.phase[static_cast<size_t> (k)] = static_cast<float> (ph);

                    const auto mag = s.magnitude[static_cast<size_t> (k)];
                    s.work[static_cast<size_t> (2 * k)] = mag * static_cast<float> (std::cos (ph));
                    s.work[static_cast<size_t> (2 * k + 1)] = (k == 0 || k == bins - 1) ? 0.0f : mag * static_cast<float> (std::sin (ph));
                }

                fft->performRealOnlyInverseTransform (s.work.data());

                // Hann analysis and synthesis at a quarter hop sum to 1.5.
                constexpr float norm = 1.0f / 1.5f;

                for (int j = 0; j < fftSize; ++j)
                    s.output[static_cast<size_t> ((s.position + 1 + j) % fftSize)]
                        += s.work[static_cast<size_t> (j)] * window[static_cast<size_t> (j)] * norm;
            }
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& s = spectral[ch];
            io[ch][i] = s.output[static_cast<size_t> (s.position)];
            s.output[static_cast<size_t> (s.position)] = 0.0f;
            s.position = (s.position + 1) % fftSize;
        }
    }
}

// --- scatter and chop: decisions per grid cell ---------------------------------------------------------

void ColourSlotProcessor::processGrid (float* l, float* r, int n, const ClockInfo& clock, bool chop) noexcept
{
    static constexpr double scatterQuarters[] = { 0.125, 0.25, 0.5 };
    const auto quarters = chop ? (c < 0.55 ? 0.25 : 0.5)
                               : scatterQuarters[juce::jlimit (0, 2, static_cast<int> (c * 2.999))];
    const auto cell = samplesPer (quarters, clock, sr);
    const auto fade = juce::jmax (8.0, 0.003 * sr);
    const auto maxBack = juce::jmax<std::int64_t> (2, (ring.length() - 8) / cell - 2);

    for (int i = 0; i < n; ++i)
    {
        ring.push (l[i], r[i]);

        const auto index = clock.sampleIndexAt (i);
        const auto cellIndex = index >= 0 ? index / cell : -1;
        const auto p = static_cast<double> (index - cellIndex * cell);
        const auto h = hash (seed, hashId, static_cast<std::uint64_t> (cellIndex), 0);
        const auto u = unitFromHash (h);
        const auto h2 = splitmix64 (h);
        const auto chance = modA[static_cast<size_t> (i)];

        if (u >= chance * 0.92)
            continue;    // this cell plays straight through

        const auto len = static_cast<double> (cell);
        auto delay = 0.0;
        auto gain = 1.0;

        if (chop)
        {
            // Mood (B) leans from repeats and half-speed towards reverses and holes.
            const auto mood = modB[static_cast<size_t> (i)];
            const auto pick = unitFromHash (h2);
            const auto reverseShare = 0.25 + 0.25 * mood;
            const auto muteShare = 0.05 + 0.2 * mood;
            const auto repeatShare = 0.35 - 0.15 * mood;

            if (pick < reverseShare)
                delay = 2.0 * p + 1.0;                    // the previous cell, backwards
            else if (pick < reverseShare + repeatShare)
                delay = len;                              // the previous cell again
            else if (pick < reverseShare + repeatShare + muteShare)
                gain = 0.0;                               // a hole
            else
                delay = len + 0.5 * p;                    // the previous cell at half speed
        }
        else
        {
            // A grain from somewhere in the last bars, maybe an octave or a fifth away, maybe reversed.
            static constexpr int intervals[] = { 0, 12, -12, 7, -5, 19 };
            const auto pitchSpread = modB[static_cast<size_t> (i)];
            const auto which = juce::jlimit (0, 5, static_cast<int> (unitFromHash (splitmix64 (h2)) * (1.0 + pitchSpread * 5.0)));
            const auto rate = std::pow (2.0, intervals[which] / 12.0);
            const auto reverse = (h2 >> 40) % 10 < 3;
            const auto back = static_cast<double> (2 + static_cast<std::int64_t> (h2 % static_cast<std::uint64_t> (maxBack)));
            const auto offset = reverse ? len - p * rate : p * rate;
            delay = juce::jmax (1.0, back * len + p - offset);
        }

        const auto edge = juce::jmin (1.0, juce::jmin (p / fade, (len - p) / fade));
        const auto wetL = gain * ring.read (0, delay);
        const auto wetR = gain * ring.read (1, delay);
        l[i] = static_cast<float> (l[i] + edge * (wetL - l[i]));
        r[i] = static_cast<float> (r[i] + edge * (wetR - r[i]));
    }
}

// --- cloud: a free grain scheduler on the run-time hash --------------------------------------------------

void ColourSlotProcessor::processCloud (float* l, float* r, int n, const ClockInfo& clock) noexcept
{
    static constexpr int intervals[] = { 0, 12, -12, 7, -5, 19 };
    const auto grainSeconds = 0.06 + c * 0.24;
    const auto limit = static_cast<double> (ring.length() - 16);

    for (int i = 0; i < n; ++i)
    {
        ring.push (l[i], r[i]);

        const auto index = static_cast<std::uint64_t> (juce::jmax<std::int64_t> (0, clock.sampleIndexAt (i)));
        const auto density = 6.0 + modA[static_cast<size_t> (i)] * 54.0;   // grains per second

        if (hashUnit (seed, hashId, index, 7) < density / sr)
        {
            for (auto& g : grains)
            {
                if (g.active)
                    continue;

                const auto h = hash (seed, hashId, index, 8);
                const auto spread = modB[static_cast<size_t> (i)];
                const auto which = juce::jlimit (0, 5, static_cast<int> (unitFromHash (splitmix64 (h)) * (1.0 + spread * 5.0)));
                const auto reverse = (h >> 50) % 4 == 0;
                const auto rate = std::pow (2.0, intervals[which] / 12.0) * (reverse ? -1.0 : 1.0);
                const auto length = juce::jmax (64.0, grainSeconds * sr * (0.7 + 0.6 * unitFromHash (splitmix64 (h ^ 0x51))));
                const auto needed = length * juce::jmax (0.0, rate - 1.0) + 4.0;
                const auto start = juce::jmax (needed, (0.02 + unitFromHash (splitmix64 (h ^ 0xA3)) * (0.15 + 0.6 * c)) * sr);
                const auto pan = unitFromHash (splitmix64 (h ^ 0x77));

                g.active = true;
                g.rate = rate;
                g.length = static_cast<int> (length);
                g.age = 0;
                g.delay = juce::jmin (start, limit - length * (1.0 + std::abs (rate)));
                g.gainL = static_cast<float> (std::cos (pan * pi * 0.5));
                g.gainR = static_cast<float> (std::sin (pan * pi * 0.5));
                break;
            }
        }

        double sumL = 0.0, sumR = 0.0;

        for (auto& g : grains)
        {
            if (! g.active)
                continue;

            const auto phase = static_cast<double> (g.age) / g.length;
            const auto w = std::sin (pi * phase);
            const auto source = 0.5 * (ring.read (0, g.delay) + ring.read (1, g.delay));
            sumL += w * w * source * g.gainL;
            sumR += w * w * source * g.gainR;

            g.delay = juce::jlimit (0.0, limit, g.delay + 1.0 - g.rate);
            if (++g.age >= g.length)
                g.active = false;
        }

        // Expected overlap is density times grain length; equal-power normalisation for uncorrelated grains.
        const auto overlap = (6.0 + modA[static_cast<size_t> (i)] * 54.0) * grainSeconds;
        const auto norm = 1.8 / std::sqrt (1.0 + overlap);
        l[i] = static_cast<float> (sumL * norm);
        r[i] = static_cast<float> (sumR * norm);
    }
}

// --- vowel / formant --------------------------------------------------------------------------------------

void ColourSlotProcessor::processVowel (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };
    const auto shift = 0.72 + 0.7 * b;     // formant shift, independent of the vowel position
    auto& gains = vowelGains;

    for (int i = 0; i < n; ++i)
    {
        if (onGrid (i))
        {
            // The vowel moves with B's curve; Focus (A) narrows the formants.
            const auto pos = juce::jlimit (0.0, 3.999, 4.0 * c + 4.0 * (modB[static_cast<size_t> (i)] - b));
            const auto v0 = static_cast<int> (pos), v1 = juce::jmin (4, v0 + 1);
            const auto t = pos - v0;
            const auto focus = 0.5 + 2.0 * modA[static_cast<size_t> (i)];

            for (int k = 0; k < 5; ++k)
            {
                const auto& f0 = vowels[v0][k];
                const auto& f1 = vowels[v1][k];
                const auto hz = f0.hz * std::pow (f1.hz / f0.hz, t) * shift;
                const auto bw = f0.bw + t * (f1.bw - f0.bw);
                gains[k] = std::pow (10.0, (f0.db + t * (f1.db - f0.db)) / 20.0);

                for (int ch = 0; ch < 2; ++ch)
                    bank[static_cast<size_t> (ch)][static_cast<size_t> (k)].set (hz, hz / bw * focus * 0.5, sr);
            }
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = static_cast<double> (io[ch][i]);
            double y = 0.0;

            for (int k = 0; k < 5; ++k)
            {
                auto& f = bank[static_cast<size_t> (ch)][static_cast<size_t> (k)];
                f.process (x);
                y += f.bandUnity() * gains[k];
            }

            io[ch][i] = static_cast<float> (y * 1.6);
        }
    }
}

// --- vocoder-ish filter bank ------------------------------------------------------------------------------

void ColourSlotProcessor::processVocoder (float* l, float* r, int n, const ClockInfo& clock, int root, ColourScale scale) noexcept
{
    int notes[4] {};
    const auto count = colour::chordIntervals (scale, static_cast<int> (b * 3.999), notes);
    double freq[4] {};

    for (int k = 0; k < count; ++k)
        freq[k] = colour::noteHz (root, 2) * std::pow (2.0, notes[k] / 12.0);

    const auto releaseMs = 15.0 + c * 220.0;

    for (int k = 0; k < vocoderBands; ++k)
    {
        const auto hz = 120.0 * std::pow (7000.0 / 120.0, static_cast<double> (k) / (vocoderBands - 1));
        analysis[static_cast<size_t> (k)].set (hz, 5.0, sr);
        bandEnv[static_cast<size_t> (k)].set (2.0, releaseMs, sr);

        for (int ch = 0; ch < 2; ++ch)
            bank[static_cast<size_t> (ch)][static_cast<size_t> (k)].set (hz * (ch == 0 ? 1.0 : 1.012), 5.0, sr);
    }

    for (int i = 0; i < n; ++i)
    {
        const auto x = 0.5 * (static_cast<double> (l[i]) + r[i]);

        // The carrier: a chord of saws in the key, and a breath of hash noise for the unvoiced parts.
        double saw = 0.0;

        for (int k = 0; k < count; ++k)
        {
            oscPhase[static_cast<size_t> (k)] += freq[k] / sr;
            oscPhase[static_cast<size_t> (k)] -= std::floor (oscPhase[static_cast<size_t> (k)]);
            saw += 2.0 * oscPhase[static_cast<size_t> (k)] - 1.0;
        }

        const auto index = static_cast<std::uint64_t> (juce::jmax<std::int64_t> (0, clock.sampleIndexAt (i)));
        const auto voice = modA[static_cast<size_t> (i)];
        const auto noise = (hashUnit (seed, hashId, index, 3) - 0.5) * 2.0;
        const auto carrier = saw / count * (0.4 + 0.6 * voice) + noise * 0.35 * (1.0 - voice);

        double outL = 0.0, outR = 0.0;

        for (int k = 0; k < vocoderBands; ++k)
        {
            auto& an = analysis[static_cast<size_t> (k)];
            an.process (x);
            const auto env = bandEnv[static_cast<size_t> (k)].process (an.bandUnity());

            auto& sl = bank[0][static_cast<size_t> (k)];
            auto& srr = bank[1][static_cast<size_t> (k)];
            sl.process (carrier);
            srr.process (carrier);
            // Alternate bands lean left and right, which is where the width of a vocoder comes from.
            const auto lean = (k & 1) ? 0.7 : 1.0;
            outL += env * sl.bandUnity() * lean;
            outR += env * srr.bandUnity() * (1.7 - lean);
        }

        l[i] = static_cast<float> (outL * 6.0);
        r[i] = static_cast<float> (outR * 6.0);
    }
}

// --- key-tuned comb resonator -----------------------------------------------------------------------------

void ColourSlotProcessor::processResonator (float* l, float* r, int n, int root, ColourScale scale) noexcept
{
    int notes[4] {};
    const auto count = colour::chordIntervals (scale, static_cast<int> (c * 3.999), notes);
    double period[4] {};

    for (int k = 0; k < count; ++k)
        period[k] = sr / (colour::noteHz (root, 3) * std::pow (2.0, notes[k] / 12.0));

    float* io[2] = { l, r };

    for (int i = 0; i < n; ++i)
    {
        const auto feedback = 0.80 + 0.185 * modA[static_cast<size_t> (i)];
        const auto damp = 0.15 + 0.8 * (1.0 - modB[static_cast<size_t> (i)]);   // Bright (B) opens the loop

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = static_cast<double> (io[ch][i]);
            double y = 0.0;

            for (int k = 0; k < count; ++k)
            {
                auto& line = lines[static_cast<size_t> (ch * 4 + k)];
                auto& state = lineState[static_cast<size_t> (ch * 4 + k)];
                // A few cents apart left and right, so the ring is wide rather than in the middle.
                const auto delayed = line.read (period[k] * (ch == 0 ? 1.0 : 0.9985));
                state += (1.0 - damp) * (delayed - state);
                const auto v = x + feedback * state;
                line.push (static_cast<float> (std::tanh (v * 0.5) * 2.0));
                y += v;
            }

            io[ch][i] = static_cast<float> (y * (1.0 - feedback) * 1.5 / count);
        }
    }
}

// --- ring modulator on the key ----------------------------------------------------------------------------

void ColourSlotProcessor::processRing (float* l, float* r, int n, const ClockInfo&, int root) noexcept
{
    const auto hz = colour::noteHz (root, 2 + juce::jlimit (0, 2, static_cast<int> (c * 2.999)));

    for (int i = 0; i < n; ++i)
    {
        oscPhase[0] += hz / sr;
        oscPhase[0] -= std::floor (oscPhase[0]);

        const auto shape = modB[static_cast<size_t> (i)];
        const auto depth = 0.35 + 0.65 * modA[static_cast<size_t> (i)];
        double carrier[2];

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto s = std::sin (twoPi * (oscPhase[0] + 0.25 * ch));
            carrier[ch] = (1.0 - shape) * s + shape * std::tanh (4.0 * s) / std::tanh (4.0);
        }

        l[i] = static_cast<float> (l[i] * (1.0 - depth + depth * carrier[0]));
        r[i] = static_cast<float> (r[i] * (1.0 - depth + depth * carrier[1]));
    }
}

// --- frequency shifter ------------------------------------------------------------------------------------

void ColourSlotProcessor::processShift (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };
    const auto sign = c < 0.5 ? -1.0 : 1.0;
    const auto spread = 1.0 + 0.25 * std::abs (c - 0.5);

    for (int i = 0; i < n; ++i)
    {
        const auto hz = sign * 3.0 * std::pow (133.0, modA[static_cast<size_t> (i)]);
        const auto feedback = 0.65 * modB[static_cast<size_t> (i)];

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& hb = hilbert[ch];
            auto& fb = ch == 0 ? feedbackL : feedbackR;
            const auto x = static_cast<double> (io[ch][i]) + feedback * fb;

            double re = x, im = x;

            for (int k = 0; k < 4; ++k)
            {
                re = allpassStage (re, hilbertReal[k] * hilbertReal[k], hb.rx1[k], hb.rx2[k], hb.ry1[k], hb.ry2[k]);
                im = allpassStage (im, hilbertImag[k] * hilbertImag[k], hb.ix1[k], hb.ix2[k], hb.iy1[k], hb.iy2[k]);
            }

            const auto reOut = hb.reDelayed;
            hb.reDelayed = re;
            const auto angle = twoPi * hb.phase;
            const auto y = reOut * std::cos (angle) + im * std::sin (angle);

            hb.phase += (ch == 0 ? hz : hz * spread) / sr;
            hb.phase -= std::floor (hb.phase);

            fb = std::tanh (y);
            io[ch][i] = static_cast<float> (y);
        }
    }
}

// --- crush: sample-and-hold without any anti-aliasing, then fewer bits -----------------------------------

void ColourSlotProcessor::processCrush (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };
    poles[0].set (2500.0 + 14000.0 * c, sr);
    poles[1].set (2500.0 + 14000.0 * c, sr);

    for (int i = 0; i < n; ++i)
    {
        const auto amountA = modA[static_cast<size_t> (i)];
        const auto holdFactor = 1.0 + amountA * amountA * 31.0;
        const auto bits = 12.0 - 9.0 * modB[static_cast<size_t> (i)];
        const auto step = 2.0 / std::pow (2.0, bits);

        crushPhase += 1.0;
        const auto take = crushPhase >= holdFactor;

        if (take)
            crushPhase -= holdFactor;

        for (int ch = 0; ch < 2; ++ch)
        {
            if (take)
                crushHold[ch] = std::round (io[ch][i] / step) * step;

            io[ch][i] = static_cast<float> (poles[static_cast<size_t> (ch)].lowpass (crushHold[ch]));
        }
    }
}

// --- radio and phone ------------------------------------------------------------------------------------

void ColourSlotProcessor::processRadio (float* l, float* r, int n, const ClockInfo& clock, bool phone) noexcept
{
    float* io[2] = { l, r };

    for (int i = 0; i < n; ++i)
    {
        if (onGrid (i))
        {
            const auto narrow = phone ? modB[static_cast<size_t> (i)] : 0.0;
            const auto lowHz = phone ? 350.0 + 350.0 * narrow : 380.0;
            const auto highHz = phone ? 3400.0 - 1200.0 * narrow : 1700.0 + 2600.0 * c;

            for (int ch = 0; ch < 2; ++ch)
            {
                filters[static_cast<size_t> (ch)].set (lowHz, 0.8, sr);
                filters[static_cast<size_t> (2 + ch)].set (highHz, 0.9, sr);
                filters[static_cast<size_t> (4 + ch)].set (highHz * 1.1, 0.7, sr);
            }
        }

        const auto t = static_cast<double> (clock.sampleIndexAt (i)) / sr;
        const auto drive = 1.0 + modA[static_cast<size_t> (i)] * (phone ? 16.0 : 10.0);
        const auto wobble = phone ? 0.0 : modB[static_cast<size_t> (i)];
        const auto am = 1.0 - wobble * 0.35 * (0.5 + 0.5 * std::sin (twoPi * 4.3 * t));

        for (int ch = 0; ch < 2; ++ch)
        {
            auto& hp = filters[static_cast<size_t> (ch)];
            auto& lp = filters[static_cast<size_t> (2 + ch)];
            auto& lp2 = filters[static_cast<size_t> (4 + ch)];

            hp.process (io[ch][i]);
            lp.process (hp.hp);
            auto y = std::tanh (drive * lp.lp) / std::tanh (drive);

            if (phone)
            {
                y = juce::jlimit (-0.7, 0.7, y * 1.2);
                const auto grit = 12.0 - 6.0 * c;
                const auto step = 2.0 / std::pow (2.0, grit);
                y = std::round (y / step) * step;
            }
            else
            {
                const auto crackle = (hashUnit (seed, hashId, static_cast<std::uint64_t> (juce::jmax<std::int64_t> (0, clock.sampleIndexAt (i))),
                                                static_cast<std::uint32_t> (ch)) - 0.5) * 0.01 * wobble;
                y = y * am + crackle;
            }

            lp2.process (y);
            io[ch][i] = static_cast<float> (lp2.lp);
        }
    }
}

// --- tape warble ---------------------------------------------------------------------------------------

void ColourSlotProcessor::processWarble (float* l, float* r, int n, const ClockInfo& clock) noexcept
{
    const auto wowHz = 0.3 + 2.2 * c;
    poles[0].set (9000.0, sr);
    poles[1].set (9000.0, sr);

    for (int i = 0; i < n; ++i)
    {
        ring.push (l[i], r[i]);

        // Time from the song position, so a bounce warbles exactly like the playback (DESIGN.md 4.4).
        const auto t = static_cast<double> (clock.sampleIndexAt (i)) / sr;
        const auto flutter = 0.6 * std::sin (twoPi * 9.1 * t) + 0.4 * std::sin (twoPi * 13.7 * t + 1.3);
        const auto wowDepth = (0.5 + 5.5 * modA[static_cast<size_t> (i)]) * 0.001 * sr;
        const auto flutterDepth = (0.05 + 0.6 * modB[static_cast<size_t> (i)]) * 0.001 * sr;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto wow = std::sin (twoPi * wowHz * t + 0.6 * ch);
            const auto delay = 0.008 * sr + wowDepth * (1.0 + wow) + flutterDepth * (1.0 + flutter);
            const auto y = std::tanh (1.2 * ring.read (ch, delay)) / 1.2;
            (ch == 0 ? l : r)[i] = static_cast<float> (poles[static_cast<size_t> (ch)].lowpass (y));
        }
    }
}

// --- wavefolder ----------------------------------------------------------------------------------------

void ColourSlotProcessor::processFold (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };

    for (int ch = 0; ch < 2; ++ch)
    {
        filters[static_cast<size_t> (ch)].set (2000.0 + 12000.0 * c, 0.7, sr);
        poles[static_cast<size_t> (ch)].set (20.0, sr);
    }

    for (int i = 0; i < n; ++i)
    {
        const auto gain = 1.0 + 9.0 * modA[static_cast<size_t> (i)];
        const auto bias = (modB[static_cast<size_t> (i)] - 0.5) * 0.6;

        for (int ch = 0; ch < 2; ++ch)
        {
            // A sine folder: soft at low drive, folding over and over as it rises.
            const auto folded = std::sin ((io[ch][i] * gain + bias) * pi * 0.5);
            const auto dcFree = poles[static_cast<size_t> (ch)].highpass (folded);
            auto& tone = filters[static_cast<size_t> (ch)];
            tone.process (dcFree);
            io[ch][i] = static_cast<float> (tone.lp);
        }
    }
}

// --- multiband drive -----------------------------------------------------------------------------------

void ColourSlotProcessor::processMultiband (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };
    const auto lowHz = 120.0 + 280.0 * c, highHz = 1500.0 + 2500.0 * c;

    for (int ch = 0; ch < 2; ++ch)
    {
        filters[static_cast<size_t> (ch)].set (lowHz, 0.6, sr);
        filters[static_cast<size_t> (2 + ch)].set (highHz, 0.6, sr);
    }

    for (int i = 0; i < n; ++i)
    {
        const auto drive = 1.0 + 8.0 * modA[static_cast<size_t> (i)];
        const auto tilt = modB[static_cast<size_t> (i)];
        const auto gLow = drive * (1.3 - 0.9 * tilt), gHigh = drive * (0.4 + 0.9 * tilt);

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = static_cast<double> (io[ch][i]);
            auto& lo = filters[static_cast<size_t> (ch)];
            auto& hi = filters[static_cast<size_t> (2 + ch)];
            lo.process (x);
            hi.process (x);
            const auto low = lo.lp, high = hi.hp, mid = x - low - high;

            const auto yLow = std::tanh (low * gLow) / std::sqrt (gLow);
            const auto yMid = std::tanh (mid * drive + 0.1) - std::tanh (0.1);     // a little asymmetry
            const auto yHigh = std::tanh (high * gHigh) / std::sqrt (gHigh);
            io[ch][i] = static_cast<float> (yLow + yMid / std::sqrt (drive) + yHigh);
        }
    }
}

// --- exciter -------------------------------------------------------------------------------------------

void ColourSlotProcessor::processExciter (float* l, float* r, int n) noexcept
{
    float* io[2] = { l, r };

    for (int i = 0; i < n; ++i)
    {
        if (onGrid (i))
        {
            const auto hz = 2000.0 + 6000.0 * modB[static_cast<size_t> (i)];

            for (int ch = 0; ch < 2; ++ch)
            {
                filters[static_cast<size_t> (ch)].set (hz, 0.7, sr);
                filters[static_cast<size_t> (2 + ch)].set (hz * 0.5, 0.7, sr);
            }
        }

        const auto amount = 0.2 + 1.8 * modA[static_cast<size_t> (i)];

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto x = static_cast<double> (io[ch][i]);
            auto& band = filters[static_cast<size_t> (ch)];
            band.process (x);
            const auto h = band.hp;
            // Odd harmonics from the tanh, even ones from the square, which the second high-pass rids of
            // their DC.
            const auto harmonics = std::tanh (4.0 * h) * 0.25 + c * 2.0 * h * h;
            auto& clean = filters[static_cast<size_t> (2 + ch)];
            clean.process (harmonics);
            io[ch][i] = static_cast<float> (x + amount * clean.hp);
        }
    }
}

// --- sub octave: the classic flip-flop divider ----------------------------------------------------------

void ColourSlotProcessor::processSub (float* l, float* r, int n) noexcept
{
    filters[0].set (120.0 + 180.0 * c, 0.7, sr);
    follower.set (5.0, 80.0, sr);

    for (int i = 0; i < n; ++i)
    {
        const auto x = 0.5 * (static_cast<double> (l[i]) + r[i]);
        auto& track = filters[0];
        track.process (x);
        const auto tracked = track.lp;
        const auto env = follower.process (tracked);

        // One octave down: toggle on every rising zero crossing, with a little hysteresis so noise does
        // not toggle it.
        if (subLast <= 0.0 && tracked > 1.0e-4)
            subState = -subState;

        if (std::abs (tracked) > 1.0e-4)
            subLast = tracked;

        if (onGrid (i))
        {
            const auto hz = 60.0 + 100.0 * modB[static_cast<size_t> (i)];
            filters[2].set (hz, 0.7, sr);
            filters[3].set (hz, 0.7, sr);
        }

        filters[2].process (subState * env);
        filters[3].process (filters[2].lp);
        const auto sub = filters[3].lp * (0.5 + 2.5 * modA[static_cast<size_t> (i)]);

        l[i] = static_cast<float> (l[i] + sub);
        r[i] = static_cast<float> (r[i] + sub);
    }
}

// --- octaver ------------------------------------------------------------------------------------------

void ColourSlotProcessor::processOctaver (float* l, float* r, int n) noexcept
{
    const auto grain = (0.025 + 0.05 * c) * sr;

    for (auto& s : shifters)
        s.grain = grain;

    for (int i = 0; i < n; ++i)
    {
        const auto up = 0.2 + 0.8 * modA[static_cast<size_t> (i)];
        const auto down = 0.2 + 0.8 * modB[static_cast<size_t> (i)];

        const auto xl = l[i], xr = r[i];
        const auto ul = shifters[0].process (xl, 2.0), ur = shifters[1].process (xr, 2.0);
        const auto dl = shifters[2].process (xl, 0.5), dr = shifters[3].process (xr, 0.5);

        l[i] = static_cast<float> (xl + up * ul + down * dl);
        r[i] = static_cast<float> (xr + up * ur + down * dr);
    }
}

// --- ensemble ------------------------------------------------------------------------------------------

void ColourSlotProcessor::processEnsemble (float* l, float* r, int n, const ClockInfo& clock) noexcept
{
    static constexpr double baseMs[3] = { 9.0, 13.0, 17.5 };
    const auto rate = 0.12 + 0.9 * c;

    for (int i = 0; i < n; ++i)
    {
        ring.push (l[i], r[i]);

        const auto t = static_cast<double> (clock.sampleIndexAt (i)) / sr;
        const auto depth = (0.4 + 3.6 * modA[static_cast<size_t> (i)]) * 0.001 * sr;
        double voices[2] {};

        for (int ch = 0; ch < 2; ++ch)
            for (int v = 0; v < 3; ++v)
            {
                const auto phase = twoPi * (t * rate * (1.0 + 0.13 * v) + v / 3.0 + ch / 6.0);
                const auto delay = baseMs[v] * 0.001 * sr + depth * (1.0 + std::sin (phase));
                voices[ch] += ring.read (ch, delay) / 3.0;
            }

        const auto mid = 0.5 * (voices[0] + voices[1]);
        const auto side = 0.5 * (voices[0] - voices[1]) * (0.5 + 1.5 * modB[static_cast<size_t> (i)]);
        l[i] = static_cast<float> (mid + side);
        r[i] = static_cast<float> (mid - side);
    }
}

// --- jet: flanger or phaser with a lot of feedback ------------------------------------------------------

void ColourSlotProcessor::processJet (float* l, float* r, int n, const ClockInfo& clock) noexcept
{
    static constexpr double sweepQuarters[] = { 2.0, 4.0, 8.0 };
    const auto cycle = sweepQuarters[juce::jlimit (0, 2, static_cast<int> (c * 2.999))];
    float* io[2] = { l, r };

    for (int i = 0; i < n; ++i)
    {
        const auto feedbackAmount = modA[static_cast<size_t> (i)];
        const auto kind = modB[static_cast<size_t> (i)];
        const auto phaser = b >= 0.5;   // the kind is drawn; B's curve only leans within it

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto sweep = 0.5 + 0.5 * std::sin (twoPi * clock.cyclePhaseAt (i, cycle, 0.25 * ch));
            const auto x = static_cast<double> (io[ch][i]);
            double y;

            if (! phaser)
            {
                const auto sign = kind < 0.25 ? -1.0 : 1.0;
                const auto feedback = sign * (0.5 + 0.45 * feedbackAmount);
                const auto delay = (0.3 + 5.7 * sweep * sweep) * 0.001 * sr;
                const auto d = static_cast<double> (ring.read (ch, delay));
                y = 0.5 * (x + d);
                const auto v = std::tanh (x + feedback * d);
                (ch == 0 ? feedbackL : feedbackR) = v;
            }
            else
            {
                const auto hz = 200.0 * std::pow (15.0, sweep);
                const auto tn = std::tan (pi * juce::jmin (hz, 0.45 * sr) / sr);
                const auto coefficient = (tn - 1.0) / (tn + 1.0);
                auto v = x + 0.85 * feedbackAmount * (ch == 0 ? feedbackL : feedbackR);

                for (int s = 0; s < 8; ++s)
                {
                    auto& state = allpass[static_cast<size_t> (ch * 8 + s)];
                    const auto out = coefficient * v + state;
                    state = v - coefficient * out;
                    v = out;
                }

                (ch == 0 ? feedbackL : feedbackR) = std::tanh (v);
                y = 0.5 * (x + v);
            }

            io[ch][i] = static_cast<float> (y);
        }

        if (! phaser)
            ring.push (static_cast<float> (feedbackL), static_cast<float> (feedbackR));
    }
}

// --- shimmer and gated reverb: one small feedback delay network -----------------------------------------

void ColourSlotProcessor::processReverb (float* l, float* r, int n, const ClockInfo& clock, bool shimmer) noexcept
{
    static constexpr double lengthsMs[4] = { 29.7, 37.1, 41.1, 43.7 };
    const auto size = shimmer ? 1.0 + 1.0 * c : 0.55 + 0.7 * c;
    double lengths[4];

    for (int k = 0; k < 4; ++k)
        lengths[k] = lengthsMs[k] * size * 0.001 * sr;

    poles[0].set (150.0, sr);
    shifters[0].grain = 0.06 * sr;
    follower.set (1.0, 30.0, sr);
    slowFollower.set (40.0, 300.0, sr);

    static constexpr double gateQuarters[] = { 0.25, 0.5, 0.75, 1.0 };
    const auto gateLength = static_cast<double> (samplesPer (gateQuarters[juce::jlimit (0, 3, static_cast<int> (b * 3.999))], clock, sr));

    for (int i = 0; i < n; ++i)
    {
        const auto rt60 = shimmer ? 2.0 + 8.0 * modA[static_cast<size_t> (i)] : 0.8 + 1.6 * modA[static_cast<size_t> (i)];
        const auto input = poles[0].highpass (0.5 * (static_cast<double> (l[i]) + r[i]));

        double taps[4];

        for (int k = 0; k < 4; ++k)
            taps[k] = lines[static_cast<size_t> (k)].read (lengths[k]);

        // Damping inside the loop: a one-pole per line, brighter for the shimmer.
        const auto damp = shimmer ? 0.55 : 0.35;

        for (int k = 0; k < 4; ++k)
        {
            lineState[static_cast<size_t> (k)] += damp * (taps[k] - lineState[static_cast<size_t> (k)]);
            taps[k] = lineState[static_cast<size_t> (k)];
        }

        const auto mono = 0.5 * (taps[0] + taps[1] + taps[2] + taps[3]) * 0.5;
        auto feed = input;

        if (shimmer)
            // The octave goes back into the loop, so its gain multiplies with the decay: kept well under the
            // point where the network rings up on its own (measured: 0.6 rose 7.6 dB over the input).
            feed += 0.3 * modB[static_cast<size_t> (i)] * shifters[0].process (static_cast<float> (mono), 2.0);

        // Hadamard mixing, then per-line gain from the decay time.
        const double h[4] = { 0.5 * (taps[0] + taps[1] + taps[2] + taps[3]),
                              0.5 * (taps[0] - taps[1] + taps[2] - taps[3]),
                              0.5 * (taps[0] + taps[1] - taps[2] - taps[3]),
                              0.5 * (taps[0] - taps[1] - taps[2] + taps[3]) };

        for (int k = 0; k < 4; ++k)
        {
            const auto g = std::pow (10.0, -3.0 * lengths[k] / (rt60 * sr));
            lines[static_cast<size_t> (k)].push (static_cast<float> (std::tanh (feed * 0.5 + g * h[k])));
        }

        auto outL = 0.7 * (taps[0] + taps[2]);
        auto outR = 0.7 * (taps[1] + taps[3]);

        if (! shimmer)
        {
            // The gate opens on a transient and holds for B's note value, then shuts in a few ms.
            const auto fast = follower.process (input);
            const auto slow = slowFollower.process (input);

            if (fast > 1.6 * slow + 1.0e-4)
                hold = gateLength;

            const auto target = hold > 0.0 ? 1.0 : 0.0;
            hold = juce::jmax (0.0, hold - 1.0);
            gateGain += (target > gateGain ? 0.02 : 0.004) * (target - gateGain) * 48000.0 / sr;
            outL *= gateGain;
            outR *= gateGain;
        }

        l[i] = static_cast<float> (outL);
        r[i] = static_cast<float> (outR);
    }
}

// --- pump: sidechain-style ducking on the beat ---------------------------------------------------------

void ColourSlotProcessor::processPump (float* l, float* r, int n, const ClockInfo& clock) noexcept
{
    const auto cycle = c < 0.6 ? 1.0 : (c < 0.8 ? 0.5 : 2.0);
    const auto cycleSamples = static_cast<double> (samplesPer (cycle, clock, sr));
    const auto attack = juce::jlimit (0.001, 0.2, 0.004 * sr / cycleSamples);

    for (int i = 0; i < n; ++i)
    {
        const auto p = clock.cyclePhaseAt (i, cycle, 0.0);
        const auto depth = 0.35 + 0.6 * modA[static_cast<size_t> (i)];
        const auto curve = 0.5 + 2.5 * modB[static_cast<size_t> (i)];
        // A 4 ms dip on the beat, then the release curve back up: the duck never jumps.
        const auto amount = p < attack ? p / attack : std::pow (1.0 - (p - attack) / (1.0 - attack), curve);
        const auto gain = static_cast<float> (1.0 - depth * amount);
        l[i] *= gain;
        r[i] *= gain;
    }
}

} // namespace shufflefx
