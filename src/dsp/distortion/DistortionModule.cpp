#include "dsp/distortion/DistortionModule.h"

#include <cmath>

namespace shufflefx
{

namespace
{
constexpr double smoothingSeconds = 0.020;

/** Folds anything beyond the boundary back inside, repeatedly. Symmetric, so it produces no DC - but it is
    deliberately **not** monotonic, and that is the whole character of it (D-89). */
double fold (double x) noexcept
{
    for (int guard = 0; guard < 8 && std::abs (x) > 1.0; ++guard)
        x = (x > 0.0 ? 2.0 : -2.0) - x;

    return juce::jlimit (-1.0, 1.0, x);
}
}

double DistortionModule::shape (Type type, double x, double driveGain) noexcept
{
    const auto g = juce::jmax (1.0, driveGain);
    const auto driven = g * x;

    switch (type)
    {
        case Type::foldback:
            return fold (driven);

        case Type::waveshaper:
        {
            // A sine shaper with the argument held at a quarter period. Without the clamp it would fold,
            // and then it would be Foldback under another name.
            const auto angle = juce::jlimit (-juce::MathConstants<double>::halfPi,
                                             juce::MathConstants<double>::halfPi,
                                             driven * juce::MathConstants<double>::halfPi);
            return std::sin (angle);
        }

        case Type::hardClip:
        case Type::bitcrush:
        case Type::ringMod:
        default:
            return juce::jlimit (-1.0, 1.0, driven);
    }
}

void DistortionModule::prepare (double newSampleRate, int maxBlockSize, int numChannels)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    preparedChannels = juce::jlimit (1, 2, numChannels);

    // Two stages of 2x, FIR equiripple: linear phase, so the latency is a delay rather than a smear.
    // Two stages of 2x with JUCE's default equiripple design. Specifying a sharper one was measured and
    // rejected: a narrower transition with a deeper stopband moves the bypass residue from -81 to -100 dBFS
    // and the latency from 59.5 to 148.5 samples, and tripling the latency again to 472.5 buys **nothing**
    // - it stays at -100. That is the floor of single precision arithmetic, not of the filter design, so
    // the -120 dBFS in D-44 is unreachable this way at any price (D-90).
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        static_cast<size_t> (preparedChannels), 2,
        juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);

    oversampler->initProcessing (static_cast<size_t> (juce::jmax (1, maxBlockSize)));

    // Rounded to whole samples. The remainder is under half a sample, whose first cancellation would sit at
    // the sample rate itself - far above Nyquist - so it tilts the top slightly and cannot comb.
    exactLatency = static_cast<double> (oversampler->getLatencyInSamples());

    // The hinge runs in the oversampled clock, so the coefficient is computed against that rate.
    toneCoefficient = std::exp (-juce::MathConstants<double>::twoPi * toneHingeHz
                                / (sampleRate * oversamplingFactor));
    latencySamples = static_cast<int> (std::lround (exactLatency));

    driveDb.reset (sampleRate, smoothingSeconds);
    ringFrequency.reset (sampleRate, smoothingSeconds);
    toneDb.reset (sampleRate, smoothingSeconds);
    toneDb.setCurrentAndTargetValue (toneDb.getTargetValue());
    driveDb.setCurrentAndTargetValue (driveDb.getTargetValue());
    ringFrequency.setCurrentAndTargetValue (ringFrequency.getTargetValue());

    reset();
}

void DistortionModule::reset()
{
    if (oversampler != nullptr)
        oversampler->reset();

    for (auto& channel : state)
    {
        channel.holdValue = 0.0;
        channel.holdCounter = 0;
        channel.toneLow = 0.0;
    }
}

double DistortionModule::applyTone (double x, ChannelState& s, double toneValue) noexcept
{
    // Exactly the identity at zero, and cheap enough that the branch is worth it: the middle of the range
    // is the value most recipes draw, and a filter that runs there costs everyone for nothing.
    if (juce::approximatelyEqual (toneValue, 0.0))
        return x;

    s.toneLow = x + toneCoefficient * (s.toneLow - x);

    const auto high = x - s.toneLow;
    const auto lowGain = juce::Decibels::decibelsToGain (-toneValue * 0.5);
    const auto highGain = juce::Decibels::decibelsToGain (toneValue * 0.5);

    return s.toneLow * lowGain + high * highGain;
}

void DistortionModule::setParams (const ModuleParams& params)
{
    // Indices follow the distortion table in Recipe.h: 0 Type, 1 Drive, 2 Bits, 3 Rate, 4 Freq, 5 Tone,
    // 6 Filter (pre/post). Five and six were drawn by the generator and read by nobody until D-98.
    type = static_cast<Type> (juce::jlimit (0, 4, static_cast<int> (params.value (0))));
    driveDb.setTargetValue (juce::jlimit (0.0, 24.0, params.value (1)));
    shaper.depth = juce::jlimit (0.0, 1.0,
                                 params.value (shaperParamIndex (ModuleId::distortion, ShaperParam::depth)));

    // Bits and decimation are whole numbers by decision (D-54): the labels are "6".."12" and "2".."8", and
    // the parameter is the index into those lists.
    bits = 6 + juce::jlimit (0, 6, static_cast<int> (params.value (2)));
    decimation = 2 + juce::jlimit (0, 6, static_cast<int> (params.value (3)));

    ringFrequency.setTargetValue (juce::jlimit (10.0, 2000.0, params.value (4)));
    toneDb.setTargetValue (juce::jlimit (-12.0, 12.0, params.value (5)));
    tonePost = params.value (6) >= 0.5;
}

void DistortionModule::process (juce::AudioBuffer<float>& wet, const ClockInfo& clock)
{
    const auto numSamples = wet.getNumSamples();
    const auto numChannels = juce::jmin (wet.getNumChannels(), preparedChannels);

    if (numSamples <= 0 || numChannels <= 0 || oversampler == nullptr)
        return;

    juce::dsp::AudioBlock<float> block (wet.getArrayOfWritePointers(),
                                        static_cast<size_t> (numChannels),
                                        static_cast<size_t> (numSamples));

    // The oversampler runs whatever happens, so the latency is the same for every seed and every bypass
    // state. Only the curve knows about bypass.
    // No headroom here, and the reason is worth keeping: it was tried and it does nothing. Taking a dB off
    // before the filters and putting it back after them scales the overshoot with everything else, so the
    // output peak is unchanged - measured at -0.787761 dB either way, identical to six figures. The 0.8 dB
    // the chain loses is therefore not an overshoot meeting the ceiling, and D-91 names what it is not
    // rather than pretending to have fixed it.
    auto upsampled = oversamplingEnabled ? oversampler->processSamplesUp (block) : block;

    const auto oversampledSamples = static_cast<int> (upsampled.getNumSamples());
    const auto factor = oversamplingEnabled ? oversamplingFactor : 1;
    const auto oversampledRate = sampleRate * factor;

    for (int i = 0; i < oversampledSamples; ++i)
    {
        // The smoothed values advance once per output sample, not once per oversampled sample, or their
        // time constants would be four times shorter than they say.
        const auto advance = (i % factor) == 0;

        // **The curve rides the decibels, not the gain.** Drive is positive decibels, so scaling the dB
        // value towards zero is scaling the drive towards none - the direction the curve is asking for.
        // Noise Level is the opposite case and scales its linear gain instead (DSP_NOTES 17.3).
        //
        // Read once per *output* sample like everything else in this loop, or the curve would run at four
        // times its rate at 4x oversampling. The clock index is the output index, hence `i / factor`.
        const auto shapedDrive = (advance ? driveDb.getNextValue() : driveDb.getCurrentValue())
                               * shaper.multiplierAt (clock, i / factor);
        const auto driveGain = juce::Decibels::decibelsToGain (shapedDrive);
        const auto ringHz = advance ? ringFrequency.getNextValue() : ringFrequency.getCurrentValue();
        const auto toneValue = advance ? toneDb.getNextValue() : toneDb.getCurrentValue();

        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& s = state[static_cast<size_t> (channel)];
            auto* data = upsampled.getChannelPointer (static_cast<size_t> (channel));
            auto value = static_cast<double> (data[i]);

            if (! bypassed)
            {
                // Pre: the tilt decides what gets distorted. The curve then follows the colour, which is
                // the tone control a guitar amp has in front of the tube (docs/DSP_NOTES.md 10.6).
                if (! tonePost)
                    value = applyTone (value, s, toneValue);

                if (type == Type::bitcrush)
                {
                    // Quantise, then hold. The hold runs in the oversampled clock, so the decimation has to
                    // be scaled by the factor or bitcrush at 4x would sound like a quarter of the rate.
                    const auto levels = static_cast<double> (1 << bits);
                    const auto quantised = std::round (juce::jlimit (-1.0, 1.0, value * driveGain) * levels) / levels;

                    if (s.holdCounter == 0)
                        s.holdValue = quantised;

                    value = s.holdValue;

                    if (++s.holdCounter >= decimation * factor)
                        s.holdCounter = 0;
                }
                else if (type == Type::ringMod)
                {
                    // Phase from the song position, so a render repeats (D-41: no relation to tempo).
                    const auto seconds = static_cast<double> (clock.sampleIndexAt (i / factor)) / sampleRate
                                       + static_cast<double> (i % factor) / oversampledRate;
                    value *= std::sin (juce::MathConstants<double>::twoPi * ringHz * seconds);
                }
                else if (type == Type::foldback)
                {
                    // **Not** renormalised, and this is the one place where the renormalisation from D-84
                    // is actively wrong. It divides by the curve's value at full scale, which for a fold is
                    // wherever the fold happens to land: at 12 dB of drive that is -0.019, so the division
                    // multiplied by 53 and inverted the sign. A fold already maps into +-1 by construction,
                    // so there is nothing to normalise.
                    value = shape (type, value, driveGain);
                }
                else
                {
                    // Renormalised so drive changes the sound and not the level (D-84, D-89).
                    value = shape (type, value, driveGain) / juce::jmax (1.0e-9, shape (type, 1.0, driveGain));
                }

                // Post: the harmonics already exist and the tilt weighs them. A blind behind the drive.
                if (tonePost)
                    value = applyTone (value, s, toneValue);
            }

            data[i] = static_cast<float> (value);
        }
    }

    if (oversamplingEnabled)
        oversampler->processSamplesDown (block);
}

} // namespace shufflefx
