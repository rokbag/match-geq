#pragma once

#include <array>
#include <vector>

namespace spectrum_analyzer
{

struct SpectrumData
{
    std::vector<float> magnitudeDb; // dB per bin (N/2+1)
    double sampleRate = 0.0;
    int fftSize = 0;
};

struct StereoSpectrum
{
    SpectrumData power;
    std::array<SpectrumData, 2> channels;

    bool hasChannels() const { return !channels[0].magnitudeDb.empty() && !channels[1].magnitudeDb.empty(); }
};

} // namespace spectrum_analyzer
