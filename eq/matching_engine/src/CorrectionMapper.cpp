#include "matching_engine/CorrectionMapper.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace matching_engine
{

CorrectionMapper::CorrectionMapper(int fftSize, double sampleRate)
{
    float binWidth = static_cast<float>(sampleRate) / static_cast<float>(fftSize);
    int numBins = fftSize / 2 + 1;
    // 1/3 octave: lower = fc / 2^(1/6), upper = fc * 2^(1/6)
    float ratio = std::pow(2.0f, 1.0f / 6.0f);

    for (int b = 0; b < 31; ++b)
    {
        float fc = eq_core::kIsoFrequencies[b];
        float lowerEdge = fc / ratio;
        float upperEdge = fc * ratio;

        bandMappings_[b].startBin = std::max(0, static_cast<int>(std::ceil(lowerEdge / binWidth)));
        bandMappings_[b].endBin =
            std::min(numBins, static_cast<int>(std::floor(upperEdge / binWidth)) + 1);
    }
}

std::array<float, 31> CorrectionMapper::mapToBands(std::span<const float> dBPerBin,
                                                   float maxCorrectionDb, float strength) const
{
    std::array<float, 31> result{};

    for (int b = 0; b < 31; ++b)
    {
        const auto &mapping = bandMappings_[b];
        if (mapping.startBin >= mapping.endBin)
        {
            result[b] = 0.0f;
            continue;
        }

        float sum = 0.0f;
        int count = 0;
        for (int i = mapping.startBin; i < mapping.endBin && i < static_cast<int>(dBPerBin.size());
             ++i)
        {
            sum += dBPerBin[i];
            ++count;
        }

        float avg = (count > 0) ? sum / static_cast<float>(count) : 0.0f;
        float clipped = std::clamp(avg, -maxCorrectionDb, maxCorrectionDb);
        result[b] = clipped * strength;
    }

    return result;
}

} // namespace matching_engine
