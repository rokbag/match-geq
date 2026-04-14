#include "matching_engine/MatchingEngine.hpp"

#include "matching_engine/BarkSmoother.hpp"
#include "matching_engine/CorrectionMapper.hpp"
#include "matching_engine/PerceptualWeighting.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace matching_engine
{

std::array<float, 31> MatchingEngine::computeCorrection(
    const spectrum_analyzer::SpectrumData& reference,
    const spectrum_analyzer::SpectrumData& target,
    const Config& config) const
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

    const float refMed = median(std::vector<float>(reference.magnitudeDb.begin(), reference.magnitudeDb.end()));
    const float tgtMed = median(std::vector<float>(target.magnitudeDb.begin(), target.magnitudeDb.end()));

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
    auto bands = mapper.mapToBands(smoothed, config.maxCorrectionDb, config.strength);

    // Step 7 (disabled): Gaussian smoothing over 31 ISO bands (log-frequency space).
    // BarkSmoother + 1/3-octave band averaging may already be sufficient.
    // Re-enable and tune kSigma (0.8–2.5) if result is too jagged.
    //
    // constexpr float kSigma = 0.8f;
    // constexpr int kRadius = 2;
    // constexpr int kN = 31;
    // std::array<float, 2 * kRadius + 1> kernel{};
    // float kernelSum = 0.0f;
    // for (int i = -kRadius; i <= kRadius; ++i)
    // {
    //     float w = std::exp(-0.5f * static_cast<float>(i * i) / (kSigma * kSigma));
    //     kernel[static_cast<size_t>(i + kRadius)] = w;
    //     kernelSum += w;
    // }
    // for (float& w : kernel)
    //     w /= kernelSum;
    // std::array<float, kN> result{};
    // for (int b = 0; b < kN; ++b)
    // {
    //     float acc = 0.0f;
    //     for (int i = -kRadius; i <= kRadius; ++i)
    //     {
    //         int idx = std::clamp(b + i, 0, kN - 1);
    //         acc += kernel[static_cast<size_t>(i + kRadius)] * bands[static_cast<size_t>(idx)];
    //     }
    //     result[static_cast<size_t>(b)] = acc;
    // }
    // return result;

    return bands;
}

} // namespace matching_engine
