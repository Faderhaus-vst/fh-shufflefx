// The pan and width shaper (docs/DSP_NOTES.md 7). The two properties that matter are algebraic - width at
// 100 percent is the identity, and the pan law keeps the power constant - so both are checked against the
// algebra rather than against a rendered reference.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/space/SpaceModule.h"

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

ClockInfo clockAt (double ppq = 0.0)
{
    ClockInfo info;
    info.bpm = 120.0;
    info.isPlaying = true;
    info.ppqAtBlockStart = ppq;
    info.ppqPerSample = 120.0 / 60.0 / sampleRate;
    return info;
}

ModuleParams makeSpaceParams (double width, double panAmount)
{
    ModuleParams p;
    p.numValues = 9;
    p.values[2] = width;
    p.values[3] = panAmount;
    return p;
}

/** A deterministic, decorrelated stereo signal: two different tones, so there is a real side component. */
juce::AudioBuffer<float> makeStereo (int numSamples)
{
    juce::AudioBuffer<float> buffer (2, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (i * 0.031) * 0.6);
        buffer.getWritePointer (1)[i] = static_cast<float> (std::sin (i * 0.047 + 1.1) * 0.5);
    }

    return buffer;
}

juce::AudioBuffer<float> makeMono (int numSamples)
{
    juce::AudioBuffer<float> buffer (2, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const auto value = static_cast<float> (std::sin (i * 0.031) * 0.6 + std::sin (i * 0.011) * 0.3);
        buffer.getWritePointer (0)[i] = value;
        buffer.getWritePointer (1)[i] = value;
    }

    return buffer;
}

/** An effect module is referenced, never copied, so it is set up in place. */
void setUp (SpaceModule& space, double width, double panAmount)
{
    space.setParams (makeSpaceParams (width, panAmount));
    space.prepare (sampleRate, blockSize, 2);
    space.setShape (shapes::Shape::sine, 1.0, 0.5, 3);
    space.setTiming (1.0, 0.0);
}

} // namespace

TEST_CASE ("Width at one hundred percent is the identity, bit for bit", "[space]")
{
    // The mid/side matrix is its own inverse: M + S == L and M - S == R exactly. Doubles hold the sum and
    // difference of two floats without loss, so anything other than an exact match is a wrong matrix.
    SpaceModule space;
    setUp (space, 1.0, 0.0);

    const auto input = makeStereo (blockSize);
    auto buffer = input;

    space.process (buffer, clockAt());

    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < blockSize; ++i)
        {
            INFO ("channel " << channel << " sample " << i);
            REQUIRE (juce::exactlyEqual (buffer.getReadPointer (channel)[i],
                                         input.getReadPointer (channel)[i]));
        }
}

TEST_CASE ("A mono input has no side signal, so width alone changes nothing", "[space][mono]")
{
    // D-83. Mono in is the usual case in FL, and with L == R there is no side component for width to
    // stretch. Multiplying zero by 1.4 is harmless, and this test says so rather than assuming it.
    SpaceModule space;
    setUp (space, 1.4, 0.0);

    const auto input = makeMono (blockSize);
    auto buffer = input;

    space.process (buffer, clockAt());

    for (int channel = 0; channel < 2; ++channel)
        for (int i = 0; i < blockSize; ++i)
        {
            INFO ("channel " << channel << " sample " << i);
            REQUIRE_THAT (buffer.getReadPointer (channel)[i],
                          WithinAbs (input.getReadPointer (channel)[i], 1.0e-6f));
        }
}

TEST_CASE ("A mono input still becomes stereo through the pan", "[space][mono]")
{
    // The other half of D-83: width has nothing to do, but the movement does, and that is what turns a
    // mono signal into a stereo one. If this ever passed while the channels stayed identical, the pan
    // would not be running at all.
    SpaceModule space;
    setUp (space, 1.0, 0.45);

    auto buffer = makeMono (blockSize);
    space.process (buffer, clockAt());

    double difference = 0.0;

    for (int i = 0; i < blockSize; ++i)
        difference += std::abs (static_cast<double> (buffer.getReadPointer (0)[i])
                                - static_cast<double> (buffer.getReadPointer (1)[i]));

    INFO ("summed channel difference " << difference);
    CHECK (difference > 1.0);
}

TEST_CASE ("One channel alone is left untouched", "[space][mono]")
{
    // Neither a side signal nor a stereo image exists, and the module must not write where there is no
    // second buffer.
    SpaceModule space;
    setUp (space, 1.4, 0.45);

    juce::AudioBuffer<float> buffer (1, blockSize);

    for (int i = 0; i < blockSize; ++i)
        buffer.getWritePointer (0)[i] = static_cast<float> (std::sin (i * 0.03));

    const auto input = buffer;
    space.process (buffer, clockAt());

    for (int i = 0; i < blockSize; ++i)
        REQUIRE (juce::exactlyEqual (buffer.getReadPointer (0)[i], input.getReadPointer (0)[i]));
}

TEST_CASE ("The pan law keeps the power constant across the movement", "[space][pan]")
{
    // Equal power: cos and sin of the same angle, so the squares sum to one wherever the shape stands.
    // Linear does not, and the 3 dB dip in the middle is audible as pumping in time with the shape.
    for (double position = -1.0; position <= 1.0; position += 0.05)
    {
        const auto equal = SpaceModule::gainsFor (position);
        const auto power = equal.left * equal.left + equal.right * equal.right;

        INFO ("position " << position << ", power " << power);
        CHECK_THAT (power, WithinAbs (1.0, 1.0e-12));
    }

    // The linear law dips by exactly 3 dB in the middle, which is what makes it the wrong one here.
    const auto linearCentre = SpaceModule::gainsFor (0.0, SpaceModule::PanLaw::linear);
    const auto linearEdge = SpaceModule::gainsFor (1.0, SpaceModule::PanLaw::linear);

    const auto centrePower = linearCentre.left * linearCentre.left + linearCentre.right * linearCentre.right;
    const auto edgePower = linearEdge.left * linearEdge.left + linearEdge.right * linearEdge.right;

    CHECK_THAT (10.0 * std::log10 (edgePower / centrePower), WithinAbs (3.01, 0.02));
}

TEST_CASE ("Mutation probe: the linear pan law pumps over the bar", "[space][mutation]")
{
    // Rendered rather than computed: the point is that the dip reaches the output. A mono tone panned over
    // a full cycle must hold its level with the equal power law and dip with the linear one.
    const auto levelSpread = [] (SpaceModule::PanLaw law)
    {
        SpaceModule space;
    setUp (space, 1.0, 1.0);      // full swing, so the law is at its most visible
        space.setPanLaw (law);

        auto clock = clockAt();
        juce::AudioBuffer<float> buffer (2, blockSize);

        double lowest = 1.0e9, highest = 0.0;

        // One full cycle of a quarter note at 120 BPM is half a second.
        const auto blocks = static_cast<int> (0.5 * sampleRate / blockSize);

        for (int block = 0; block < blocks; ++block)
        {
            const auto start = block * blockSize;

            for (int i = 0; i < blockSize; ++i)
            {
                const auto value = static_cast<float> (std::sin ((start + i) * 0.4));
                buffer.getWritePointer (0)[i] = value;
                buffer.getWritePointer (1)[i] = value;
            }

            clock.ppqAtBlockStart = start * clock.ppqPerSample;
            space.process (buffer, clock);

            double power = 0.0;

            for (int channel = 0; channel < 2; ++channel)
                for (int i = 0; i < blockSize; ++i)
                    power += static_cast<double> (buffer.getReadPointer (channel)[i])
                           * static_cast<double> (buffer.getReadPointer (channel)[i]);

            lowest = juce::jmin (lowest, power);
            highest = juce::jmax (highest, power);
        }

        return 10.0 * std::log10 (highest / juce::jmax (1.0e-20, lowest));
    };

    const auto equalPower = levelSpread (SpaceModule::PanLaw::equalPower);
    const auto linear = levelSpread (SpaceModule::PanLaw::linear);

    INFO ("level spread over one cycle: equal power " << equalPower << " dB, linear " << linear << " dB");

    // Threshold set before the measurement: the linear law has to cost at least 2 dB more spread, or
    // choosing the law makes no audible difference and the choice is decoration.
    CHECK (linear > equalPower + 2.0);
}
