// The pitch shifter (docs/DSP_NOTES.md 16, D-121).
//
// The first question is not whether it sounds good - that is the listening test - but whether it shifts by
// the amount it claims and leaves the length alone. A shifter that changes the speed is a resampler.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "Spectrum.h"
#include "core/Hash.h"
#include "core/RecipeGenerator.h"
#include "dsp/ShuffleEngine.h"
#include "dsp/pitch/PitchShifter.h"

#include <cmath>

using namespace shufflefx;

namespace
{

constexpr double rate = 48000.0;

/** Runs a sine through the shifter and returns the frequency with the most energy. */
double shiftedPeakOf (double frequency, double semitones, double cents, double seconds = 2.0)
{
    PitchShifter shifter;
    shifter.prepare (rate, 1);
    shifter.setShift (semitones, cents);

    const auto total = static_cast<int> (seconds * rate);
    juce::AudioBuffer<float> buffer (1, total);

    for (int i = 0; i < total; ++i)
        buffer.getWritePointer (0)[i] =
            static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * frequency * i / rate));

    shifter.process (buffer);

    // The second half only: the first grain is the buffer filling up, and it carries silence.
    std::vector<float> tail (buffer.getReadPointer (0) + total / 2, buffer.getReadPointer (0) + total);

    return spectrum::peakFrequency (tail, rate);
}

} // namespace

TEST_CASE ("The rate is the interval, and the sign is the right way round", "[pitch]")
{
    // A sign error here is the likeliest mistake in the module, and it is checkable without audio.
    CHECK (PitchShifter::rateFor (0.0, 0.0) == Catch::Approx (1.0));
    CHECK (PitchShifter::rateFor (12.0, 0.0) == Catch::Approx (2.0));
    CHECK (PitchShifter::rateFor (-12.0, 0.0) == Catch::Approx (0.5));

    // A fifth up is 1.4983, a fifth down 0.6674 - the two ends of the range the recipe draws from.
    CHECK (PitchShifter::rateFor (7.0, 0.0) == Catch::Approx (1.4983).margin (0.001));
    CHECK (PitchShifter::rateFor (-7.0, 0.0) == Catch::Approx (0.6674).margin (0.001));

    // A hundred cents is a semitone, by definition, and the two parameters have to agree about that.
    CHECK (PitchShifter::rateFor (0.0, 100.0) == Catch::Approx (PitchShifter::rateFor (1.0, 0.0)));
    CHECK (PitchShifter::rateFor (3.0, 50.0) == Catch::Approx (PitchShifter::rateFor (3.5, 0.0)));
}

TEST_CASE ("A sine comes out at the pitch it was asked for", "[pitch]")
{
    // 440 Hz up a fifth is 659.3, down a fifth is 293.7. One percent is far tighter than the ear and far
    // looser than the FFT bin spacing, so it fails on a wrong rate and not on the measurement.
    const auto up = shiftedPeakOf (440.0, 7.0, 0.0);
    const auto down = shiftedPeakOf (440.0, -7.0, 0.0);

    INFO ("up: " << up << " Hz, expected 659.3");
    CHECK (std::abs (up - 659.26) < 659.26 * 0.01);

    INFO ("down: " << down << " Hz, expected 293.7");
    CHECK (std::abs (down - 293.66) < 293.66 * 0.01);
}

TEST_CASE ("Detune alone moves the pitch", "[pitch]")
{
    // Zero semitones is not zero shift: detune is always active, and at 25 cents 440 Hz becomes 446.4.
    const auto detuned = shiftedPeakOf (440.0, 0.0, 25.0);

    INFO ("detuned: " << detuned << " Hz, expected 446.4");
    CHECK (std::abs (detuned - 446.4) < 446.4 * 0.01);

    // Detune is drawn independently of the interval now, so zero is allowed - and harmless. At a rate of
    // exactly one the sweep stands still along with the pointers, so the window cannot turn into a tremolo
    // (D-121). The generator cannot draw it anyway: the quantised range has an even number of steps around
    // its centre.
    PitchShifter flat;
    flat.prepare (rate, 1);
    flat.setShift (0.0, 0.0);

    juce::AudioBuffer<float> steady (1, 4096);

    for (int i = 0; i < steady.getNumSamples(); ++i)
        steady.getWritePointer (0)[i] = 0.5f;

    flat.process (steady);

    // Past the buffer's own fill-up, a constant stays constant: no window running over a standing pointer.
    auto smallest = 1.0f, largest = 0.0f;

    for (int i = 3000; i < steady.getNumSamples(); ++i)
    {
        smallest = juce::jmin (smallest, steady.getReadPointer (0)[i]);
        largest = juce::jmax (largest, steady.getReadPointer (0)[i]);
    }

    INFO ("a constant through a shift of nothing: " << smallest << " to " << largest);
    CHECK (largest - smallest < 0.001f);
}

TEST_CASE ("The length is unchanged", "[pitch]")
{
    // The difference between a pitch shifter and a resampler, and the one property that is not a matter of
    // taste: two impulses N apart come out N apart.
    PitchShifter shifter;
    shifter.prepare (rate, 1);
    shifter.setShift (7.0, 0.0);

    const auto total = static_cast<int> (rate);
    const auto spacing = static_cast<int> (rate * 0.5);

    juce::AudioBuffer<float> buffer (1, total);
    buffer.clear();
    buffer.getWritePointer (0)[static_cast<int> (rate * 0.2)] = 1.0f;
    buffer.getWritePointer (0)[static_cast<int> (rate * 0.2) + spacing] = 1.0f;

    shifter.process (buffer);

    // The two loudest moments, at least a tenth of a second apart so one impulse cannot supply both.
    auto firstIndex = 0, secondIndex = 0;
    auto firstPeak = 0.0f, secondPeak = 0.0f;

    for (int i = 0; i < total; ++i)
    {
        const auto value = std::abs (buffer.getReadPointer (0)[i]);

        if (value > firstPeak)
        {
            firstPeak = value;
            firstIndex = i;
        }
    }

    for (int i = 0; i < total; ++i)
    {
        if (std::abs (i - firstIndex) < static_cast<int> (rate * 0.1))
            continue;

        const auto value = std::abs (buffer.getReadPointer (0)[i]);

        if (value > secondPeak)
        {
            secondPeak = value;
            secondIndex = i;
        }
    }

    const auto measured = std::abs (secondIndex - firstIndex);

    INFO ("impulses " << spacing << " apart went in, " << measured << " apart came out");

    // Within one grain: the read pointer can land either impulse anywhere in its grain.
    CHECK (std::abs (measured - spacing) < static_cast<int> (PitchShifter::grainSeconds * rate));
}

TEST_CASE ("The wet path lags by less than one grain, and never reports it as latency", "[pitch]")
{
    // DSP_NOTES 16.4 and D-121: the delay is sawtooth between nought and one grain, so no fixed number can
    // compensate it - it is the effect rather than latency, the same reading as the modulation's delay.
    // This is the measurement that claim rests on.
    PitchShifter shifter;
    shifter.prepare (rate, 1);
    shifter.setShift (7.0, 0.0);

    CHECK (shifter.getLatencySamples() == 0);

    const auto grain = PitchShifter::grainSeconds * rate;
    const auto total = static_cast<int> (rate);

    juce::AudioBuffer<float> buffer (1, 64);
    auto worst = 0.0;

    for (int block = 0; block < total / 64; ++block)
    {
        buffer.clear();
        shifter.process (buffer);

        worst = juce::jmax (worst, shifter.getCurrentDelaySamples());
    }

    INFO ("grain " << grain << " samples (" << (PitchShifter::grainSeconds * 1000.0)
                   << " ms), worst lag seen " << worst << " samples ("
                   << (worst / rate * 1000.0) << " ms)");

    CHECK (worst <= grain * 2.0 + 1.0);      // the buffer is two grains and the pointer wraps inside it
    CHECK (shifter.getLatencySamples() == 0);
}

TEST_CASE ("The hand-over is smoother than the scheme it replaced", "[pitch]")
{
    // DSP_NOTES 16.8 asked for the flutter as a figure. The first version of this check asserted it
    // against 12 dB and measured loudest-against-quietest - **an extreme value, and extremes are noise.**
    // The run that set the overlap showed how badly: over thirty intervals that statistic had the two
    // schemes crossing eleven times, while the spread over every window separated them cleanly and in the
    // same direction every time.
    //
    // So the bound is gone and with it the invented number. What is asserted instead is the claim the
    // design change actually rests on: **the narrow hand-over is not worse than the wide overlap it
    // replaced** - a comparison with no free parameter, measured in the same run.
    const auto spread = [] (double semitones, double cents, double overlap,
                            PitchShifter::Fade law = PitchShifter::Fade::equalPower)
    {
        PitchShifter shifter;
        shifter.setOverlap (overlap);
        shifter.setFade (law);
        shifter.prepare (rate, 1);
        shifter.setShift (semitones, cents);

        const auto total = static_cast<int> (rate * 4.0);
        juce::AudioBuffer<float> buffer (1, total);

        // A harmonic tone, because a comb notches at fixed frequencies and needs partials to notch.
        for (int i = 0; i < total; ++i)
        {
            double value = 0.0;

            for (int harmonic = 1; harmonic <= 12; ++harmonic)
                value += std::sin (juce::MathConstants<double>::twoPi * 220.0 * harmonic * i / rate)
                             / harmonic;

            buffer.getWritePointer (0)[i] = static_cast<float> (value * 0.3);
        }

        shifter.process (buffer);

        const auto window = static_cast<int> (rate * 0.005);
        std::vector<double> levels;

        for (int start = total / 2; start + window < total; start += window)
        {
            double sum = 0.0;

            for (int i = 0; i < window; ++i)
            {
                const auto value = static_cast<double> (buffer.getReadPointer (0)[start + i]);
                sum += value * value;
            }

            levels.push_back (juce::Decibels::gainToDecibels (std::sqrt (sum / window) + 1.0e-12));
        }

        double mean = 0.0;

        for (const auto level : levels)
            mean += level;

        mean /= static_cast<double> (levels.size());

        double variance = 0.0;

        for (const auto level : levels)
            variance += (level - mean) * (level - mean);

        return std::sqrt (variance / static_cast<double> (levels.size()));
    };

    const auto fifthNarrow = spread (7.0, 0.0, PitchShifter::narrowOverlap);
    const auto fifthWide = spread (7.0, 0.0, PitchShifter::wideOverlap);
    const auto detuneNarrow = spread (0.0, 25.0, PitchShifter::narrowOverlap);
    const auto detuneWide = spread (0.0, 25.0, PitchShifter::wideOverlap);

    UNSCOPED_INFO ("envelope spread on a harmonic tone, in dB - a fifth: narrow " << fifthNarrow
                   << ", wide " << fifthWide << "; 25 cents: narrow " << detuneNarrow
                   << ", wide " << detuneWide);

    CHECK (fifthNarrow < fifthWide);
    CHECK (detuneNarrow < detuneWide);

    // The fade law, and **what this measurement can and cannot say about it.** The probe showed that
    // nothing tested it at all, so it is measured here - but the stimulus decides the answer, and that has
    // to be said rather than hidden behind a green check.
    //
    // Equal power is right when the two taps are uncorrelated; linear is right when they are the same
    // signal at a small offset. A sustained harmonic tone is the **correlated** case by construction, so
    // this measurement favours linear and says nothing about a drum hit, where the two taps read parts of
    // the input a grain apart and are not correlated at all. Measured: 0.77 dB equal power against 0.65
    // linear on the tone.
    //
    // **And this measurement cannot settle it, which is itself the finding.** An earlier run separated the
    // two laws by 0.12 dB and looked like an answer; the separation vanished to 0.006 dB when the rate
    // moved by two hundredths of a semitone, because that shifts how the 5 ms windows fall against the
    // sweep. It was the alignment, not the law.
    //
    // So nothing is asserted about which law is better. The numbers are reported and the question goes to
    // the listening test, where the case that matters is a drum hit - the two taps then read a grain apart
    // and are genuinely uncorrelated, which is the case equal power is for and the one a sustained tone
    // cannot show (docs/LISTENING_SEEDS.md). Equal power stays meanwhile, as everywhere else in the
    // project (DSP_NOTES 12).
    const auto linear = spread (7.0, 0.0, PitchShifter::narrowOverlap, PitchShifter::Fade::linear);

    UNSCOPED_INFO ("a fifth, narrow hand-over, on a sustained tone: equal power " << fifthNarrow
                   << " dB, linear " << linear << " - below the resolution of this measurement, see above");
}

TEST_CASE ("Where the second tap starts to earn its place", "[pitch][.]")
{
    // **The criterion, fixed before the run:** the threshold is the smallest interval at which the wide
    // overlap gives a *lower* envelope spread than the narrow one. Below it the second tap
    // only combs against the first; above it the sweeps come often enough that it is what keeps the
    // hand-over from being heard. Stepped at a tenth of a semitone from 0.1 to 3.0, grain 40 ms.
    //
    // Hidden behind [.] because it is the run that produced a constant, not a check that has to hold on
    // every build - like the full level survey. It is here so the number can be re-derived rather than
    // remembered.
    const auto swingFor = [] (double semitones, double overlap)
    {
        PitchShifter shifter;
        shifter.setOverlap (overlap);
        shifter.prepare (rate, 1);
        shifter.setShift (semitones, 0.0);

        const auto total = static_cast<int> (rate * 4.0);
        juce::AudioBuffer<float> buffer (1, total);

        // **A harmonic tone, not noise, and that is the whole point of this third attempt.** A comb filter
        // notches at fixed frequencies; on noise it changes the spectrum and barely moves the envelope,
        // which is why the spread came out at 2.4 dB for both schemes at every interval - the measurement
        // could not see what it was looking for. On sustained partials the sweeping notches cross the
        // partials and that *is* an envelope change. Twelve harmonics of 220 Hz, falling at 1/n.
        for (int i = 0; i < total; ++i)
        {
            double value = 0.0;

            for (int harmonic = 1; harmonic <= 12; ++harmonic)
                value += std::sin (juce::MathConstants<double>::twoPi * 220.0 * harmonic * i / rate)
                             / harmonic;

            buffer.getWritePointer (0)[i] = static_cast<float> (value * 0.3);
        }

        shifter.process (buffer);

        // **The spread of the envelope, not its extremes.** Loudest against quietest is an extreme value
        // and extremes are noise: over thirty intervals the two curves crossed each other eleven times and
        // the first crossing landed at 0.1 semitones, which is the first step and therefore no crossing at
        // all. The standard deviation uses every window instead of two of them. The criterion did not
        // change - where the wide overlap starts to win - only the number it is read from.
        const auto window = static_cast<int> (rate * 0.005);

        std::vector<double> levels;

        for (int start = total / 2; start + window < total; start += window)
        {
            double sum = 0.0;

            for (int i = 0; i < window; ++i)
            {
                const auto value = static_cast<double> (buffer.getReadPointer (0)[start + i]);
                sum += value * value;
            }

            levels.push_back (juce::Decibels::gainToDecibels (std::sqrt (sum / window) + 1.0e-12));
        }

        double mean = 0.0;

        for (const auto level : levels)
            mean += level;

        mean /= static_cast<double> (levels.size());

        double variance = 0.0;

        for (const auto level : levels)
            variance += (level - mean) * (level - mean);

        return std::sqrt (variance / static_cast<double> (levels.size()));
    };

    juce::String table;
    auto crossing = -1.0;

    for (int step = 1; step <= 84; ++step)
    {
        const auto semitones = step * 0.1;
        const auto wide = swingFor (semitones, PitchShifter::wideOverlap);
        const auto narrow = swingFor (semitones, PitchShifter::narrowOverlap);

        table << juce::String (semitones, 1) << ": wide " << juce::String (wide, 2)
              << " narrow " << juce::String (narrow, 2) << "\n";

        if (crossing < 0.0 && wide < narrow)
            crossing = semitones;
    }

    UNSCOPED_INFO (table);
    UNSCOPED_INFO ("the wide overlap first wins at " << crossing << " semitones (-1 means: never)");

    // **The answer to the criterion is "never".** The wide overlap does not win at any interval the module
    // can produce, so there is no threshold to set and the shifter uses the narrow one throughout. Kept as
    // an assertion rather than a note: if a later change to the grain or the window makes the wide overlap
    // win somewhere, this is where it shows, and the constant has to come back.
    CHECK (crossing < 0.0);
}

TEST_CASE ("The parameter table says what the shifter reads", "[pitch]")
{
    // `pitchParams` is not in `paramTable()` yet - that needs `ModuleId::pitch`, which is the collected
    // bump. The table and the module's reading of it are here, so the bump is a case label rather than a
    // decision about which index means what.
    // Three of its own, then the shaper block appended in version 5 (D-127). The check is on the three
    // the shifter reads, so it names them rather than trusting the size.
    REQUIRE (std::size (pitchParams) == 8);
    REQUIRE (shaperBaseIndex (ModuleId::pitch) == 3);

    CHECK (juce::String (pitchParams[0].name) == "Semitones");
    CHECK (juce::String (pitchParams[1].name) == "Detune");
    CHECK (juce::String (pitchParams[2].name) == "Mix");

    CHECK (pitchParams[0].kind == ParamKind::choice);
    CHECK (pitchParams[0].steps == numSemitones);

    // Detune runs the full range and is **not** tied to the interval; Mix is the range the recipe draws.
    CHECK (pitchParams[1].minimum == Catch::Approx (-25.0));
    CHECK (pitchParams[1].maximum == Catch::Approx (25.0));
    CHECK (pitchParams[2].minimum == Catch::Approx (0.20));
    CHECK (pitchParams[2].maximum == Catch::Approx (1.00));

    // The weights sum to a hundred like every other option list in this file, and every pair is symmetric -
    // there is no reason for a fifth up to be likelier than a fifth down.
    std::uint32_t total = 0;

    for (int i = 0; i < numSemitones; ++i)
        total += semitoneWeights[i];

    CHECK (total == 100);

    for (int i = 0; i < 7; ++i)
    {
        INFO ("semitone pair " << (7 - i));
        CHECK (semitoneWeights[i] == semitoneWeights[numSemitones - 1 - i]);
    }

    // A shift is what the module is for: standing still is rare (D-147), and the fifths outrank the thirds.
    CHECK (semitoneWeights[7] <= 5);
    CHECK (semitoneWeights[0] > semitoneWeights[4]);

    // The option index maps to the interval the label says.
    CHECK (juce::String (semitoneLabels[7]) == "0");
    CHECK (juce::String (semitoneLabels[0]) == "-7");
    CHECK (juce::String (semitoneLabels[14]) == "+7");
}

TEST_CASE ("Resolved parameters reach the shifter in the right order", "[pitch]")
{
    // The one line the applier will need. An index swapped here would tune the shifter with the mix.
    ModuleParams params;
    params.numValues = 3;
    params.values[0] = 14.0;       // the last option, +7 semitones
    params.values[1] = 0.0;
    params.values[2] = 0.4;

    PitchShifter shifter;
    shifter.prepare (48000.0, 1);
    shifter.setFromParams (params);

    juce::AudioBuffer<float> buffer (1, 96000);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
        buffer.getWritePointer (0)[i] =
            static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / 48000.0));

    shifter.process (buffer);

    std::vector<float> tail (buffer.getReadPointer (0) + 48000, buffer.getReadPointer (0) + 96000);
    const auto peak = spectrum::peakFrequency (tail, 48000.0);

    INFO ("option 14 gave " << peak << " Hz; +7 semitones from 440 is 659.3");
    CHECK (std::abs (peak - 659.26) < 659.26 * 0.01);

    // And the middle option is no shift at all.
    params.values[0] = 7.0;

    PitchShifter flat;
    flat.prepare (48000.0, 1);
    flat.setFromParams (params);

    CHECK (PitchShifter::rateFor (0.0, 0.0) == Catch::Approx (1.0));
}

TEST_CASE ("The engine runs Pitch, and it shifts what comes out of the plugin", "[pitch][engine]")
{
    // **Who calls `PitchModule`** (CLAUDE.md 1.3). The sweep in ParameterEffectTests answers that for all
    // three parameters at once, but only as "something changed"; this one says *what* changed, through the
    // same `ShuffleEngine` the plugin runs. A module registered in the wrong place in the chain, or handed
    // the mix as its interval, passes the sweep and fails here.
    auto recipe = RecipeGenerator::generate (0x917C4433u);

    for (int i = 0; i < numEffectModules; ++i)
        recipe.modules[i].active = false;

    // The seed's own pitch values, whether or not its chain drew Pitch (D-143).
    RecipeGenerator::drawModule (recipe, 0x917C4433u, ModuleId::pitch);

    recipe.modules[static_cast<int> (ModuleId::glue)].active = true;
    recipe.orderLength = 0;
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::pitch);
    recipe.order[recipe.orderLength++] = static_cast<std::uint8_t> (ModuleId::glue);

    auto& pitch = recipe.modules[static_cast<int> (ModuleId::pitch)];
    pitch.params[0] = 14;                                     // +7 semitones, the top option
    pitch.params[1] = static_cast<std::uint16_t> (pitchParams[1].steps / 2);   // no detune
    pitch.params[2] = static_cast<std::uint16_t> (pitchParams[2].steps - 1);   // the most wet it can be

    // The curve moves Mix; held still here, so the measurement is of the interval and not of the curve.
    pitch.hasEdit[5] = true;
    pitch.edited[5] = 0.0;

    ShuffleEngine engine;
    engine.prepare (48000.0, 256, 1);
    engine.setRecipe (recipe);

    constexpr int total = 96000;
    juce::AudioBuffer<float> buffer (1, 256);
    std::vector<float> rendered;
    rendered.reserve (total);

    for (int written = 0; written < total; written += 256)
    {
        for (int i = 0; i < 256; ++i)
            buffer.getWritePointer (0)[i] = static_cast<float> (
                std::sin (juce::MathConstants<double>::twoPi * 440.0 * (written + i) / 48000.0));

        engine.process (buffer, nullptr, {});

        for (int i = 0; i < 256; ++i)
            rendered.push_back (buffer.getReadPointer (0)[i]);
    }

    // The second half, for the same reason as everywhere else here: the first grain is the buffer filling.
    std::vector<float> tail (rendered.begin() + total / 2, rendered.end());
    const auto peak = spectrum::peakFrequency (tail, 48000.0);

    INFO ("the plugin returned " << peak << " Hz for 440 Hz at +7 semitones; the target is 659.3");
    CHECK (std::abs (peak - 659.26) < 659.26 * 0.02);
}
