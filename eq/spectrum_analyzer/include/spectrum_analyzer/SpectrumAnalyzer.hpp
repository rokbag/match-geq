#pragma once

#include "SpectrumData.hpp"

#include <span>

namespace spectrum_analyzer
{

class SpectrumAnalyzer
{
  public:
    explicit SpectrumAnalyzer(int fftSize = 4096);

    void setFftSize(int fftSize);

    SpectrumData analyze(std::span<const float> audioData, double sampleRate) const;
    StereoSpectrum analyzeStereo(std::span<const float> left, std::span<const float> right, double sampleRate) const;

    static SpectrumData average(std::span<const SpectrumData> spectra);
    static StereoSpectrum averageStereo(std::vector<StereoSpectrum> spectra);

private:
    int fftSize_;
};

} // namespace spectrum_analyzer
