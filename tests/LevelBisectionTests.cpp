#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include <cmath>
#include <vector>
using namespace shufflefx;
namespace {
constexpr double rate = 48000.0; constexpr int block = 512;
}
// Where the 0.8 dB goes, bisected by stage (D-91). Kept as a test because the answer is a pair of numbers
// that must not drift: the oversampler overshoots by a fixed amount on this signal, and the limiter takes
// exactly that much back.
TEST_CASE ("The level loss is the oversampler overshoot meeting the limiter", "[glue][statistics]")
{
    constexpr int total = 20 * static_cast<int> (rate);
    constexpr int from = 15 * static_cast<int> (rate);

    struct Result { double rmsDb, peakDb; };

    const auto run = [&] (const char* name, bool limiter, bool oversampling, bool headroom = false)
    {
        auto empty = RecipeGenerator::generate (0x12345678u);
        for (int i = 0; i < numModules; ++i) empty.modules[i].active = false;
        empty.orderLength = 0;

        ShuffleEngine engine;
        engine.prepare (rate, block, 2);
        engine.setRecipe (empty);
        engine.getGlue().setLimiterEnabled (limiter);
        engine.getDistortion().setOversamplingEnabled (oversampling);

        juce::AudioBuffer<float> buffer (2, block);
        double wet = 0.0, dry = 0.0, wetPeak = 0.0, dryPeak = 0.0;

        for (int p = 0; p < total; p += block)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto v = headroom ? testsignal::drumLoopWithHeadroom (p + i, rate)
                                        : testsignal::drumLoop (p + i, rate);
                buffer.getWritePointer (0)[i] = v; buffer.getWritePointer (1)[i] = v;
            }

            engine.process (buffer, nullptr, {});

            for (int i = 0; i < block; ++i)
            {
                const auto d = static_cast<double> (headroom ? testsignal::drumLoopWithHeadroom (p + i, rate)
                                                             : testsignal::drumLoop (p + i, rate));
                const auto w = static_cast<double> (buffer.getReadPointer (0)[i]);

                if (p + i >= from)
                {
                    wet += w * w; dry += d * d;
                    wetPeak = juce::jmax (wetPeak, std::abs (w));
                    dryPeak = juce::jmax (dryPeak, std::abs (d));
                }
            }
        }

        const Result result { 10.0 * std::log10 (wet / dry), 20.0 * std::log10 (wetPeak / dryPeak) };

        UNSCOPED_INFO (name << ": RMS " << juce::String (result.rmsDb, 3)
                       << " dB, Peak " << juce::String (result.peakDb, 3)
                       << " dB, autogain " << juce::String (engine.getGlue().getAutogainDb(), 3));
        return result;
    };

    const auto baseline = run ("baseline            ", true,  true);
    const auto noLimiter = run ("limiter bypassed    ", false, true);
    const auto noOversampler = run ("oversampler bypassed", true,  false);
    const auto neither = run ("both bypassed       ", false, false);

    // With neither, the chain is the identity: nothing else in it touches the signal.
    CHECK_THAT (neither.rmsDb, Catch::Matchers::WithinAbs (0.0, 0.02));
    CHECK_THAT (neither.peakDb, Catch::Matchers::WithinAbs (0.0, 0.02));

    // The oversampler alone costs nothing in RMS and overshoots hard in peak. The frozen signal is clipped
    // at full scale, so its corners are the worst case a linear phase FIR can be given.
    CHECK_THAT (noLimiter.rmsDb, Catch::Matchers::WithinAbs (0.0, 0.05));
    CHECK (noLimiter.peakDb > 2.0);

    // The limiter alone costs almost nothing, because without the overshoot there is nothing to limit.
    CHECK_THAT (noOversampler.rmsDb, Catch::Matchers::WithinAbs (-0.1, 0.05));

    // Together: the limiter holds the ceiling and the RMS pays for it. That is the 0.8 dB, and it is the
    // limiter doing its job rather than anything being broken.
    CHECK_THAT (baseline.rmsDb, Catch::Matchers::WithinAbs (-0.79, 0.1));
    CHECK (baseline.peakDb < 0.0);

    // And the same four with three decibels of headroom and no clip, which is what a mixer channel looks
    // like. The clipped signal is the stress case; this says how much of the finding hangs on the clip
    // (D-95).
    const auto headroomBase = run ("headroom, baseline  ", true,  true,  true);
    const auto headroomNoLim = run ("headroom, no limiter", false, true,  true);

    UNSCOPED_INFO ("overshoot clipped " << noLimiter.peakDb << " dB, with headroom "
                   << headroomNoLim.peakDb << " dB");
    UNSCOPED_INFO ("loss clipped " << baseline.rmsDb << " dB, with headroom " << headroomBase.rmsDb << " dB");

    // The answer, pinned: with three decibels of headroom the limiter does **nothing at all**. The
    // overshoot is still there - the filter rings either way, 1.98 dB against 2.35 - but it no longer
    // reaches the ceiling, so nothing is taken back. The whole 0.8 dB hangs on the clip (D-95).
    CHECK_THAT (headroomNoLim.rmsDb, Catch::Matchers::WithinAbs (0.0, 0.05));
    CHECK_THAT (headroomBase.rmsDb, Catch::Matchers::WithinAbs (0.0, 0.05));
    CHECK_THAT (headroomBase.peakDb, Catch::Matchers::WithinAbs (headroomNoLim.peakDb, 0.01));
}
