#include "matching_engine/MatchingEngine.hpp"

#include "matching_engine/BarkSmoother.hpp"
#include "matching_engine/CorrectionMapper.hpp"
#include "matching_engine/PerceptualWeighting.hpp"

#include <algorithm>
#include <vector>

namespace matching_engine
{

std::array<float, 31>
MatchingEngine::computeCorrection(const spectrum_analyzer::SpectrumData &reference,
                                  const spectrum_analyzer::SpectrumData &target,
                                  const Config &config) const
{
    // Step 1: Level-normalize then compute spectral difference (ref - target) per bin.
    // Subtracting each spectrum's median removes global level offset so the correction
    // reflects only timbral differences, not loudness differences.
    auto median = [](std::vector<float> v) -> float
    {
        auto mid = v.begin() + static_cast<ptrdiff_t>(v.size() / 2);
        std::nth_element(v.begin(), mid, v.end());
        return *mid;
    };

    const float refMed = median(std::vector<float>(reference.magnitudeDb.begin(),
                                                   reference.magnitudeDb.end()));
    const float tgtMed = median(std::vector<float>(target.magnitudeDb.begin(),
                                                   target.magnitudeDb.end()));

    std::vector<float> diff(reference.magnitudeDb.size());
    for (size_t i = 0; i < diff.size() && i < target.magnitudeDb.size(); ++i)
    {
        diff[i] = (reference.magnitudeDb[i] - refMed) - (target.magnitudeDb[i] - tgtMed);
    }

    // Step 2: Bark-band smoothing
    BarkSmoother smoother(reference.fftSize, reference.sampleRate);
    auto smoothed = smoother.smooth(diff);

    // Step 3: Fletcher-Munson perceptual weighting
    PerceptualWeighting weighting(reference.fftSize, reference.sampleRate);
    weighting.apply(smoothed);

    // Steps 4-6: Soft-clip + strength + map to 31 ISO bands
    CorrectionMapper mapper(reference.fftSize, reference.sampleRate);
    return mapper.mapToBands(smoothed, config.maxCorrectionDb, config.strength);
}

} // namespace matching_engine
