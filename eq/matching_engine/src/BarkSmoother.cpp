#include "matching_engine/BarkSmoother.hpp"

#include <algorithm>
#include <array>

namespace matching_engine
{

BarkSmoother::BarkSmoother(int fftSize, double sampleRate) : numBins_(fftSize / 2 + 1)
{
    // Zwicker & Terhardt critical band edges (Hz)
    constexpr std::array<float, 25> barkEdges = {
        0,    100,  200,  300,  400,  510,  630,  770,  920,  1080, 1270,  1480, 1720,
        2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500};

    float binWidth = static_cast<float>(sampleRate) / static_cast<float>(fftSize);

    for (int b = 0; b < 24; ++b)
    {
        BarkBand band;
        band.startBin = std::max(0, static_cast<int>(barkEdges[b] / binWidth));
        band.endBin = std::min(numBins_, static_cast<int>(barkEdges[b + 1] / binWidth));
        if (band.startBin < band.endBin)
        {
            bands_.push_back(band);
        }
    }
}

std::vector<float> BarkSmoother::smooth(std::span<const float> dBPerBin) const
{
    std::vector<float> result(dBPerBin.begin(), dBPerBin.end());

    for (const auto &band : bands_)
    {
        float sum = 0.0f;
        for (int i = band.startBin; i < band.endBin; ++i)
        {
            sum += dBPerBin[i];
        }
        float avg = sum / static_cast<float>(band.endBin - band.startBin);
        for (int i = band.startBin; i < band.endBin; ++i)
        {
            result[i] = avg;
        }
    }

    return result;
}

} // namespace matching_engine
