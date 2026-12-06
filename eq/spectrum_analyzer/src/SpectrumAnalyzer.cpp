#include "spectrum_analyzer/SpectrumAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <juce_dsp/juce_dsp.h>
#include <numbers>

namespace spectrum_analyzer
{

SpectrumAnalyzer::SpectrumAnalyzer(int fftSize) : fftSize_(fftSize) {}

void SpectrumAnalyzer::setFftSize(int fftSize)
{
    fftSize_ = fftSize;
}

SpectrumData SpectrumAnalyzer::analyze(std::span<const float> audioData, double sampleRate) const
{
    // Only complete Hann windows are analyzed, including at the end of the recording.
    // An empty spectrum denotes insufficient data, not a flat 0 dB measurement.
    if (audioData.size() < static_cast<size_t>(fftSize_))
    {
        return {{}, sampleRate, fftSize_};
    }

    const int hopSize = fftSize_ / 2; // 50% overlap
    const int numBins = fftSize_ / 2 + 1;
    const int fftOrder = static_cast<int>(std::log2(fftSize_));
    juce::dsp::FFT fft(fftOrder);

    std::vector<double> accumulated(numBins, 0.0);
    std::vector<float> frame(static_cast<size_t>(fftSize_) * 2, 0.0f);
    int numFrames = 0;
    constexpr float pi = std::numbers::pi_v<float>;

    for (int start = 0; start + fftSize_ <= static_cast<int>(audioData.size()); start += hopSize)
    {
        // Apply Hann window
        for (int i = 0; i < fftSize_; ++i)
        {
            float window =
                0.5f * (1.0f - std::cos(2.0f * pi * static_cast<float>(i) / static_cast<float>(fftSize_ - 1)));
            frame[i] = audioData[start + i] * window;
        }
        std::fill(frame.begin() + fftSize_, frame.end(), 0.0f);

        fft.performRealOnlyForwardTransform(frame.data());

        // Accumulate magnitude squared (for RMS)
        for (int k = 0; k < numBins; ++k)
        {
            float re = frame[2 * k];
            float im = frame[2 * k + 1];
            accumulated[k] += static_cast<double>(re * re + im * im);
        }
        ++numFrames;
    }

    // RMS average → dB
    SpectrumData result;
    result.sampleRate = sampleRate;
    result.fftSize = fftSize_;
    result.magnitudeDb.resize(numBins);

    if (numFrames > 0)
    {
        for (int k = 0; k < numBins; ++k)
        {
            double rms = std::sqrt(accumulated[k] / numFrames);
            result.magnitudeDb[k] = static_cast<float>(20.0 * std::log10(std::max(rms, 1e-10)));
        }
    }

    return result;
}

StereoSpectrum SpectrumAnalyzer::analyzeStereo(
    std::span<const float> left,
    std::span<const float> right,
    double sampleRate) const
{
    if (left.size() != right.size() || left.size() < static_cast<size_t>(fftSize_))
    {
        return {};
    }

    StereoSpectrum result;
    result.channels = {analyze(left, sampleRate), analyze(right, sampleRate)};
    result.power = result.channels[0];
    for (size_t bin = 0; bin < result.power.magnitudeDb.size(); ++bin)
    {
        const double leftPower = std::pow(10.0, result.channels[0].magnitudeDb[bin] / 10.0);
        const double rightPower = std::pow(10.0, result.channels[1].magnitudeDb[bin] / 10.0);
        result.power.magnitudeDb[bin] = static_cast<float>(10.0 * std::log10(0.5 * (leftPower + rightPower)));
    }
    return result;
}

SpectrumData SpectrumAnalyzer::average(std::span<const SpectrumData> spectra)
{
    if (spectra.empty())
    {
        return {};
    }
    for (const auto& spectrum : spectra)
    {
        if (spectrum.magnitudeDb.empty() || spectrum.magnitudeDb.size() != spectra.front().magnitudeDb.size() ||
            spectrum.fftSize != spectra.front().fftSize || spectrum.sampleRate != spectra.front().sampleRate)
        {
            return {};
        }
    }

    auto computeMedian = [](const std::vector<float>& v) -> float
    {
        std::vector<float> sorted(v);
        auto mid = sorted.begin() + static_cast<ptrdiff_t>(sorted.size() / 2);
        std::nth_element(sorted.begin(), mid, sorted.end());
        return *mid;
    };

    SpectrumData result;
    result.sampleRate = spectra[0].sampleRate;
    result.fftSize = spectra[0].fftSize;
    result.magnitudeDb.resize(spectra[0].magnitudeDb.size(), 0.0f);

    for (const auto& s : spectra)
    {
        const float med = computeMedian(s.magnitudeDb);
        for (size_t i = 0; i < result.magnitudeDb.size() && i < s.magnitudeDb.size(); ++i)
        {
            result.magnitudeDb[i] += s.magnitudeDb[i] - med;
        }
    }

    auto n = static_cast<float>(spectra.size());
    for (auto& db : result.magnitudeDb)
    {
        db /= n;
    }

    return result;
}

StereoSpectrum SpectrumAnalyzer::averageStereo(std::vector<StereoSpectrum> spectra)
{
    constexpr float noiseFloorDb = -200.0f;
    std::vector<SpectrumData> powerSpectra;
    std::array<std::vector<SpectrumData>, 2> channelSpectra;
    for (auto& spectrum : spectra)
    {
        if (!spectrum.hasChannels())
        {
            return {};
        }
        powerSpectra.push_back(std::move(spectrum.power));
        for (size_t channel = 0; channel < channelSpectra.size(); ++channel)
        {
            auto& channelSpectrum = spectrum.channels[channel];
            if (*std::max_element(channelSpectrum.magnitudeDb.begin(), channelSpectrum.magnitudeDb.end()) >
                noiseFloorDb)
            {
                channelSpectra[channel].push_back(std::move(channelSpectrum));
            }
        }
    }

    StereoSpectrum result;
    result.power = average(powerSpectra);
    for (size_t channel = 0; channel < channelSpectra.size(); ++channel)
    {
        if (channelSpectra[channel].empty())
        {
            result.channels[channel] = {
                std::vector<float>(result.power.magnitudeDb.size(), noiseFloorDb),
                result.power.sampleRate,
                result.power.fftSize};
        }
        else
        {
            result.channels[channel] = average(channelSpectra[channel]);
        }
    }
    return result;
}

} // namespace spectrum_analyzer
