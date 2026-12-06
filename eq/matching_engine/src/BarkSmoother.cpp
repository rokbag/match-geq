#include "matching_engine/BarkSmoother.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace matching_engine
{

BarkSmoother::BarkSmoother(int fftSize, double sampleRate) : numBins_(fftSize / 2 + 1)
{
    // Zwicker & Terhardt critical band edges (Hz)
    constexpr std::array<float, 25> barkEdges = {0,    100,  200,  300,  400,  510,   630,  770,  920,
                                                 1080, 1270, 1480, 1720, 2000, 2320,  2700, 3150, 3700,
                                                 4400, 5300, 6400, 7700, 9500, 12000, 15500};

    float binWidth = static_cast<float>(sampleRate) / static_cast<float>(fftSize);
    const float nyquist = static_cast<float>(sampleRate) * 0.5f;

    std::vector<float> edges;
    edges.reserve(barkEdges.size() + eq_core::kIsoFrequencies.size() + 2);
    edges.push_back(0.0f);
    edges.insert(edges.end(), barkEdges.begin(), barkEdges.end());
    edges.push_back(nyquist);

    for (size_t i = 0; i + 1 < eq_core::kIsoFrequencies.size(); ++i)
    {
        edges.push_back(std::sqrt(eq_core::kIsoFrequencies[i] * eq_core::kIsoFrequencies[i + 1]));
    }

    std::sort(edges.begin(), edges.end());
    edges.erase(
        std::unique(edges.begin(), edges.end(), [](float lhs, float rhs) { return std::abs(lhs - rhs) < 0.01f; }),
        edges.end());

    auto addBand = [this, binWidth](float lowerHz, float upperHz)
    {
        BarkBand band;
        band.startBin = std::max(0, static_cast<int>(lowerHz / binWidth));
        band.endBin = std::min(numBins_, static_cast<int>(upperHz / binWidth));
        if (band.startBin < band.endBin)
        {
            bands_.push_back(band);
        }
    };

    for (size_t i = 0; i + 1 < edges.size(); ++i)
    {
        addBand(edges[i], edges[i + 1]);
    }
}

std::vector<float> BarkSmoother::smooth(std::span<const float> dBPerBin) const
{
    std::vector<float> result(dBPerBin.begin(), dBPerBin.end());

    for (const auto& band : bands_)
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
