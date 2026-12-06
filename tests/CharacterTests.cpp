// Light saturation (docs/DSP_NOTES.md 8, D-84). Curves all look alike on a plot; their spectra do not, so
// the test that actually separates the four types is the harmonic one.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "dsp/character/CharacterModule.h"

#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;
using namespace shufflefx;
using Type = CharacterModule::Type;

namespace
{

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

ModuleParams makeCharacterParams (Type type, double driveDb, double toneDb, double age)
{
    ModuleParams p;
    p.numValues = 5;
    p.values[0] = static_cast<double> (type);
    p.values[1] = driveDb;
    p.values[2] = toneDb;
    p.values[3] = age;
    return p;
}

/** Amplitude of one harmonic of `carrierHz`, measured by correlating against a sine and a cosine. */
double harmonicAmplitude (const std::vector<float>& signal, double carrierHz, int harmonic)
{
    double re = 0.0, im = 0.0;
    const auto frequency = carrierHz * harmonic;

    for (size_t i = 0; i < signal.size(); ++i)
    {
        const auto angle = juce::MathConstants<double>::twoPi * frequency * static_cast<double> (i) / sampleRate;
        re += signal[i] * std::cos (angle);
        im += signal[i] * std::sin (angle);
    }

    return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (signal.size());
}

std::vector<float> renderSine (CharacterModule& character, double carrierHz, int cycles)
{
    // A whole number of cycles in the measured window, so the correlation above has no leakage - and a
    // run-up in front of it, because the tape line delays by three milliseconds and its fill time would
    // otherwise be measured as attenuation. At 8 kHz sixty cycles are 360 samples and the delay is 144 of
    // them; without the run-up the test read 4.4 dB of loss that was not there.
    const auto measured = static_cast<int> (std::round (cycles * sampleRate / carrierHz));
    const auto cycleSamples = juce::jmax (1, static_cast<int> (std::round (sampleRate / carrierHz)));
    const auto runUpCycles = (character.getLatencySamples() + 1024) / cycleSamples + 1;
    const auto runUp = runUpCycles * cycleSamples;

    juce::AudioBuffer<float> buffer (1, runUp + measured);

    for (int i = 0; i < runUp + measured; ++i)
        buffer.getWritePointer (0)[i] = static_cast<float> (
            0.7 * std::sin (juce::MathConstants<double>::twoPi * carrierHz * i / sampleRate));

    ClockInfo clock;
    character.process (buffer, clock);

    return { buffer.getReadPointer (0) + runUp, buffer.getReadPointer (0) + runUp + measured };
}

} // namespace

TEST_CASE ("Every curve maps zero to zero and full scale to full scale", "[character]")
{
    // The renormalisation is what makes the second half true. Without it drive quietly becomes a second
    // volume control, doing the same job as mix.
    for (auto type : { Type::tape, Type::tube, Type::softClip, Type::downsample })
        for (double driveDb : { 1.0, 4.0, 8.0 })
        {
            const auto gain = juce::Decibels::decibelsToGain (driveDb);

            const auto atOne = CharacterModule::shape (type, 1.0, gain);
            const auto atMinusOne = CharacterModule::shape (type, -1.0, gain);

            INFO ("type " << static_cast<int> (type) << " drive " << driveDb << " dB: f(1) = " << atOne
                  << ", f(-1) = " << atMinusOne);

            CHECK_THAT (CharacterModule::shape (type, 0.0, gain), WithinAbs (0.0, 1.0e-12));

            // Full scale in maps to full scale out on the side that travels furthest, and neither side
            // goes past it. For the symmetric curves both ends reach one; for the valve only one does,
            // and that is the asymmetry rather than an error.
            CHECK (std::abs (atOne) <= 1.0 + 1.0e-9);
            CHECK (std::abs (atMinusOne) <= 1.0 + 1.0e-9);
            CHECK_THAT (juce::jmax (std::abs (atOne), std::abs (atMinusOne)), WithinAbs (1.0, 1.0e-9));
        }
}

TEST_CASE ("Every curve rises monotonically", "[character]")
{
    // A curve that turns back is foldback, which is the Distortion module's job, not this one's.
    for (auto type : { Type::tape, Type::tube, Type::softClip, Type::downsample })
    {
        const auto gain = juce::Decibels::decibelsToGain (8.0);
        auto previous = CharacterModule::shape (type, -1.0, gain);

        for (double x = -1.0 + 0.002; x <= 1.0; x += 0.002)
        {
            const auto value = CharacterModule::shape (type, x, gain);
            INFO ("type " << static_cast<int> (type) << " at " << x);
            REQUIRE (value >= previous - 1.0e-12);
            previous = value;
        }
    }
}

TEST_CASE ("Tape gives odd harmonics and tube gives an even one", "[character][harmonics]")
{
    // This is the test that says the four types are actually different. A symmetric curve cannot produce
    // a second harmonic at all; an asymmetric one must.
    const auto measure = [] (Type type)
    {
        CharacterModule character;
        character.setParams (makeCharacterParams (type, 8.0, 0.0, 0.0));
        character.prepare (sampleRate, blockSize, 1);

        const auto rendered = renderSine (character, 1000.0, 40);

        const auto first = harmonicAmplitude (rendered, 1000.0, 1);
        return std::pair { harmonicAmplitude (rendered, 1000.0, 2) / first,
                           harmonicAmplitude (rendered, 1000.0, 3) / first };
    };

    const auto [tapeSecond, tapeThird] = measure (Type::tape);
    const auto [tubeSecond, tubeThird] = measure (Type::tube);
    const auto [clipSecond, clipThird] = measure (Type::softClip);

    INFO ("tape: 2nd " << tapeSecond << ", 3rd " << tapeThird);
    INFO ("tube: 2nd " << tubeSecond << ", 3rd " << tubeThird);
    INFO ("soft clip: 2nd " << clipSecond << ", 3rd " << clipThird);

    // Symmetric curves: the second harmonic must be absent, not merely small.
    CHECK (tapeSecond < 1.0e-6);
    CHECK (clipSecond < 1.0e-6);

    // And they must actually be saturating, or the test above passes for a straight wire.
    CHECK (tapeThird > 0.01);
    CHECK (clipThird > 0.01);

    // The valve must have a real second harmonic - that is the whole point of the asymmetry.
    CHECK (tubeSecond > 0.01);
}

TEST_CASE ("The tilt is flat at zero and tilts by the documented amount", "[character][tone]")
{
    // Note that the module as a whole is *not* the identity at tone zero: the curve still saturates, and
    // it does not have to be neutral, because Amount zero takes the module's mix to zero and the chain
    // blends it out entirely (DESIGN 9.1). What tone zero has to be is *flat* - the same treatment at the
    // bottom and the top - and that is what is checked here.
    const auto balanceDb = [] (double toneDb)
    {
        const auto levelAt = [toneDb] (double frequency)
        {
            CharacterModule character;
            character.setParams (makeCharacterParams (Type::tape, 1.0, toneDb, 0.0));
            character.prepare (sampleRate, blockSize, 1);

            const auto rendered = renderSine (character, frequency, 60);
            return harmonicAmplitude (rendered, frequency, 1);
        };

        return juce::Decibels::gainToDecibels (levelAt (8000.0) / levelAt (100.0));
    };

    const auto flat = balanceDb (0.0);
    const auto tilted = balanceDb (3.0);

    INFO ("balance at tone 0: " << flat << " dB, at tone +3: " << tilted << " dB");

    // Flat means flat: the same curve treats 100 Hz and 8 kHz alike, so the ratio is what it was going in.
    CHECK_THAT (flat, WithinAbs (0.0, 0.2));

    // And a tilt of +3 lifts the top and drops the bottom, so the difference between them is about 6 dB.
    CHECK_THAT (tilted - flat, WithinAbs (6.0, 1.0));
}

TEST_CASE ("Age takes the top off", "[character][age]")
{
    const auto highFrequencyLevel = [] (double age)
    {
        CharacterModule character;
        character.setParams (makeCharacterParams (Type::tape, 0.0, 0.0, age));
        character.prepare (sampleRate, blockSize, 1);

        const auto rendered = renderSine (character, 8000.0, 40);
        return harmonicAmplitude (rendered, 8000.0, 1);
    };

    const auto fresh = highFrequencyLevel (0.0);
    const auto aged = highFrequencyLevel (0.4);

    INFO ("8 kHz at age 0: " << fresh << ", at age 0.4: " << aged);
    CHECK (aged < fresh * 0.9);
}

TEST_CASE ("The mild downsample does not alias", "[character][downsample]")
{
    // D-46. Holding every fourth sample puts the effective Nyquist at 6 kHz; the filter in front is what
    // keeps anything above it from folding down. Swept rather than checked at one frequency: at 5 kHz the
    // 9 kHz case alone looked nearly acceptable while 11 kHz was three times worse, so a single tone would
    // have signed off on a filter that does not do the job.
    for (double frequency : { 7000.0, 9000.0, 11000.0 })
    {
        CharacterModule character;
        character.setParams (makeCharacterParams (Type::downsample, 0.0, 0.0, 0.0));
        character.prepare (sampleRate, blockSize, 1);

        const auto rendered = renderSine (character, frequency, 300);

        // The second half only, so the filter's start-up transient is not counted as aliasing.
        const std::vector<float> settled (rendered.begin() + static_cast<long> (rendered.size() / 2),
                                          rendered.end());

        const auto aliasHz = std::abs (12000.0 - frequency);
        const auto alias = harmonicAmplitude (settled, aliasHz, 1);

        constexpr double inputAmplitude = 0.7;

        INFO (frequency << " Hz folds to " << aliasHz << " Hz at " << alias
              << ", input was " << inputAmplitude);
        CHECK (alias < inputAmplitude * 0.05);
    }
}

TEST_CASE ("Mutation probe: without renormalisation drive becomes a volume control", "[character][mutation]")
{
    // Soft clip, not tape. On a tanh at the drives this module uses, the normalisation is nearly a no-op:
    // tanh(2.51) is 0.987, so dropping it costs 0.11 dB and the probe would have shown nothing. On the
    // cubic curve the same drive saturates to two thirds, and there it is worth 3.5 dB. Measuring the
    // wrong one of the four would have declared the renormalisation untested-and-fine.
    const auto level = [] (bool renormalise)
    {
        CharacterModule character;
        character.setParams (makeCharacterParams (Type::softClip, 8.0, 0.0, 0.0));
        character.prepare (sampleRate, blockSize, 1);
        character.setRenormalise (renormalise);

        const auto rendered = renderSine (character, 1000.0, 40);
        return harmonicAmplitude (rendered, 1000.0, 1);
    };

    const auto normalised = level (true);
    const auto raw = level (false);

    INFO ("fundamental with renormalisation " << normalised << ", without " << raw);

    // Threshold before the measurement: without it the level has to move by at least 2 dB, or the
    // renormalisation is not doing anything and the endpoint test above is the only thing holding it.
    CHECK (std::abs (juce::Decibels::gainToDecibels (raw / normalised)) > 2.0);
}
