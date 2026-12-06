// Three band levels for the waveform walls (docs/DSP_NOTES.md 14, DESIGN.md 15a, D-28, D-103).
//
// The Analyzer is the last entry from the D-94 list - specified since phase zero, never built. It is also
// the one module that must be provably invisible: it reads the output and writes six atomics, and if it
// ever touched the signal every golden and determinism result in the project would be standing on it.

#include <catch2/catch_test_macros.hpp>

#include "TestSignal.h"
#include "core/RecipeGenerator.h"
#include "dsp/Analyzer.h"
#include "dsp/ShuffleEngine.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;
constexpr int block = 256;

/** Feeds a sine of `frequency` through the Analyzer alone and returns the three band levels. */
std::array<double, Analyzer::numBands> bandsFor (double frequency, double seconds = 1.0)
{
    Analyzer analyzer;
    analyzer.prepare (rate);

    juce::AudioBuffer<float> buffer (2, block);
    const auto total = static_cast<int> (seconds * rate);

    for (int position = 0; position < total; position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto value = static_cast<float> (
                0.5 * std::sin (juce::MathConstants<double>::twoPi * frequency
                                * static_cast<double> (position + i) / rate));
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        analyzer.process (buffer, block);
    }

    std::array<double, Analyzer::numBands> result {};

    for (int band = 0; band < Analyzer::numBands; ++band)
        result[static_cast<size_t> (band)] = analyzer.getBandLevel (0, band);

    return result;
}

class FakePlayHead final : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override { return position; }

    void setPositionInSamples (std::int64_t sample)
    {
        const auto seconds = static_cast<double> (sample) / rate;
        position.setBpm (120.0);
        position.setIsPlaying (true);
        position.setTimeInSeconds (seconds);
        position.setTimeInSamples (sample);
        position.setPpqPosition (seconds * 2.0);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
    }

    PositionInfo position;
};

/** Hash of a render through the whole engine, with the Analyzer on or off. */
std::uint64_t renderHash (bool analyzerEnabled, std::uint32_t seedValue)
{
    ShuffleEngine engine;
    engine.prepare (rate, block, 2);
    engine.getAnalyzer().setEnabled (analyzerEnabled);
    engine.setRecipe (RecipeGenerator::generate (seedValue));

    FakePlayHead playHead;
    juce::AudioBuffer<float> buffer (2, block);
    std::uint64_t h = 0xcbf29ce484222325ull;

    for (int position = 0; position < 24000; position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto value = testsignal::drumLoopWithHeadroom (position + i, rate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        playHead.setPositionInSamples (position);
        engine.process (buffer, &playHead, {});

        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < block; ++i)
            {
                std::uint32_t bits = 0;
                const auto sample = buffer.getReadPointer (channel)[i];
                std::memcpy (&bits, &sample, sizeof (bits));
                h ^= bits;
                h *= 0x100000001b3ull;
            }
    }

    return h;
}

} // namespace

TEST_CASE ("A sine lands in its own band", "[analyzer]")
{
    // Three tones, one per band centre. Each must raise its own band clearly above the other two, or the
    // walls would move together instead of showing a spectrum.
    for (int band = 0; band < Analyzer::numBands; ++band)
    {
        const auto levels = bandsFor (Analyzer::bandCentresHz[band]);

        INFO ("tone at " << Analyzer::bandCentresHz[band] << " Hz: "
              << levels[0] << " / " << levels[1] << " / " << levels[2]);

        for (int other = 0; other < Analyzer::numBands; ++other)
        {
            if (other == band)
                continue;

            // Four times, not merely more: the filters overlap by design at Q 0.7, and a criterion of
            // "greater than" would pass on a hair.
            CHECK (levels[static_cast<size_t> (band)] > levels[static_cast<size_t> (other)] * 4.0);
        }
    }
}

TEST_CASE ("Silence reads as exactly zero", "[analyzer]")
{
    // Not "small": a wall standing visibly above the floor with the transport stopped looks broken, and a
    // filter trailing off at silence is a denormal source.
    Analyzer analyzer;
    analyzer.prepare (rate);

    juce::AudioBuffer<float> buffer (2, block);

    // A second of signal first, so there is something to decay from.
    for (int position = 0; position < static_cast<int> (rate); position += block)
    {
        for (int i = 0; i < block; ++i)
        {
            const auto value = testsignal::drumLoopWithHeadroom (position + i, rate);
            buffer.getWritePointer (0)[i] = value;
            buffer.getWritePointer (1)[i] = value;
        }

        analyzer.process (buffer, block);
    }

    REQUIRE (analyzer.getBandLevel (0, 1) > 0.0f);

    // Then two seconds of nothing. Not two hundred milliseconds, which is what the specification first
    // claimed and what this test first asked for: with an eighty millisecond release the follower needs
    // about 1.3 seconds to fall from a typical level to the threshold below which it is set to zero. The
    // promise is "exactly zero", not "zero quickly", and the release time is what it is.
    buffer.clear();

    for (int position = 0; position < static_cast<int> (2.0 * rate); position += block)
        analyzer.process (buffer, block);

    for (int channel = 0; channel < 2; ++channel)
        for (int band = 0; band < Analyzer::numBands; ++band)
        {
            INFO ("channel " << channel << " band " << band);
            CHECK (juce::exactlyEqual (analyzer.getBandLevel (channel, band), 0.0f));
        }
}

TEST_CASE ("The Analyzer does not touch the audio", "[analyzer][determinism]")
{
    // The claim the whole project leans on: it reads and writes atomics, nothing else. If it ever fed a
    // value back, every golden and determinism result would be standing on it - so this is checked rather
    // than assumed, over several recipes.
    for (std::uint32_t seedValue : { 0x11111111u, 0x5EED0042u, 0xC0FFEE01u, 0x12345678u })
    {
        INFO ("seed " << seed::toString (seedValue));
        REQUIRE (renderHash (true, seedValue) == renderHash (false, seedValue));
    }
}
