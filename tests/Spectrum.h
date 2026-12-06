#pragma once

#include <juce_dsp/juce_dsp.h>

#include <cmath>
#include <vector>

/** Sideband energy, shared by the measurements that ask the same question of different modules.

    It lived inside FilterTests.cpp until the chain needed it too (D-80). Copying it would have been the
    faster move and the wrong one: two copies drift, and then two tests measure two slightly different
    things while appearing to measure one. */
namespace shufflefx::spectrum
{

/** The frequency with the most energy, in Hz.

    Interpolated over the three bins around the peak - a 16384 point FFT at 48 kHz has bins 2.9 Hz apart,
    and a pitch shift is checked to within a percent, which at 293 Hz is 2.9 Hz. Without the interpolation
    the measurement's own grid would be the whole tolerance. */
inline double peakFrequency (const std::vector<float>& signal, double sampleRate)
{
    constexpr int order = 14;
    constexpr int size = 1 << order;

    if (signal.size() < static_cast<size_t> (size))
        return 0.0;

    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size) * 2, 0.0f);

    for (int i = 0; i < size; ++i)
    {
        const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                    * static_cast<float> (i) / static_cast<float> (size - 1));
        data[static_cast<size_t> (i)] = signal[signal.size() - size + static_cast<size_t> (i)] * window;
    }

    fft.performFrequencyOnlyForwardTransform (data.data());

    auto peak = 0;

    for (int bin = 1; bin < size / 2; ++bin)
        if (data[static_cast<size_t> (bin)] > data[static_cast<size_t> (peak)])
            peak = bin;

    if (peak <= 0 || peak + 1 >= size / 2)
        return 0.0;

    // Quadratic interpolation over the log magnitudes, the standard correction for a windowed peak.
    const auto left = std::log (juce::jmax (1.0e-20f, data[static_cast<size_t> (peak - 1)]));
    const auto centre = std::log (juce::jmax (1.0e-20f, data[static_cast<size_t> (peak)]));
    const auto right = std::log (juce::jmax (1.0e-20f, data[static_cast<size_t> (peak + 1)]));

    const auto denominator = left - 2.0 * centre + right;
    const auto offset = denominator != 0.0 ? 0.5 * (left - right) / denominator : 0.0;

    return (peak + offset) * sampleRate / size;
}

/** Energy that is not part of the carrier or its harmonics, in dB relative to the carrier.

    Anything stepped - a coefficient held across a segment, a gain read once per block - shows up here as
    sidebands, because a staircase on a gain is amplitude modulation. */
inline double sidebandEnergyDb (const std::vector<float>& signal, double carrierHz, double sampleRate)
{
    constexpr int order = 14;                    // 16384 point FFT
    constexpr int size = 1 << order;

    if (signal.size() < static_cast<size_t> (size))
        return 0.0;

    juce::dsp::FFT fft (order);
    std::vector<float> data (static_cast<size_t> (size) * 2, 0.0f);

    // Hann window, so the carrier does not smear across the whole spectrum.
    for (int i = 0; i < size; ++i)
    {
        const auto window = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi
                                                    * static_cast<float> (i) / static_cast<float> (size - 1));
        data[static_cast<size_t> (i)] = signal[signal.size() - size + static_cast<size_t> (i)] * window;
    }

    fft.performFrequencyOnlyForwardTransform (data.data());

    const auto binWidth = sampleRate / size;
    double carrierEnergy = 0.0, otherEnergy = 0.0;

    for (int bin = 1; bin < size / 2; ++bin)
    {
        const auto frequency = bin * binWidth;
        const auto energy = static_cast<double> (data[static_cast<size_t> (bin)])
                          * static_cast<double> (data[static_cast<size_t> (bin)]);

        // Everything within 40 Hz of the carrier or a harmonic counts as signal. That window drops the
        // intended modulation, which sits a few Hz out, while keeping the step artefacts, which sit at the
        // update rate. A three bin window would have swallowed the very thing being measured.
        bool isSignal = false;

        for (int harmonic = 1; harmonic * carrierHz < sampleRate * 0.5; ++harmonic)
            if (std::abs (frequency - harmonic * carrierHz) < 40.0)
            {
                isSignal = true;
                break;
            }

        if (isSignal)
            carrierEnergy += energy;
        else
            otherEnergy += energy;
    }

    return 10.0 * std::log10 (juce::jmax (1.0e-30, otherEnergy / juce::jmax (1.0e-30, carrierEnergy)));
}

} // namespace shufflefx::spectrum
