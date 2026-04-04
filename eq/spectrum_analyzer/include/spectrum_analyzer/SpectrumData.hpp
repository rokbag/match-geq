#pragma once

#include <vector>

namespace spectrum_analyzer
{

struct SpectrumData
{
    std::vector<float> magnitudeDb; // dB per bin (N/2+1)
    double sampleRate = 0.0;
    int fftSize = 0;
};

} // namespace spectrum_analyzer
