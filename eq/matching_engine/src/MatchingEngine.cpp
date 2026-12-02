#include "matching_engine/MatchingEngine.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "matching_engine/BarkSmoother.hpp"
#include "matching_engine/CorrectionMapper.hpp"
#include "matching_engine/PerceptualWeighting.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <span>
#include <vector>

namespace matching_engine
{

namespace
{

constexpr double kAnchorMinHz = 80.0;
constexpr double kAnchorMaxHz = 12000.0;

float median(std::span<float> values)
{
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    if (values.size() % 2 == 0) return 0.5f * (*std::max_element(values.begin(), middle) + *middle);
    return *middle;
}

float bandMedian(std::span<const float> difference, double binWidth)
{
    const double ratio = std::pow(2.0, 1.0 / 6.0);
    const double bins = static_cast<double>(difference.size());
    std::array<float, eq_core::kIsoFrequencies.size()> bandDifferences{};
    size_t count = 0;
    // Let each third-octave band contribute once, independent of how many FFT bins it contains.
    for (const float centre : eq_core::kIsoFrequencies)
    {
        if (centre < kAnchorMinHz || centre > kAnchorMaxHz) continue;
        const auto start = static_cast<size_t>(std::min(bins, std::ceil(centre / ratio / binWidth)));
        const auto end = static_cast<size_t>(std::min(bins, std::floor(centre * ratio / binWidth) + 1.0));
        if (start >= end) continue;
        const auto band = difference.subspan(start, end - start);
        const auto sum = std::accumulate(band.begin(), band.end(), 0.0);
        bandDifferences[count++] = static_cast<float>(sum / static_cast<double>(band.size()));
    }
    if (count > 0) return median(std::span{bandDifferences}.first(count));

    auto binsForMedian = std::vector<float>(difference.begin(), difference.end());
    return median(binsForMedian);
}

float spectralRmsDifference(std::span<const float> reference, std::span<const float> target)
{
    const auto energyDb = [](std::span<const float> spectrum)
    {
        const double peak = *std::max_element(spectrum.begin(), spectrum.end());
        const double relativePower = std::accumulate(
            spectrum.begin(),
            spectrum.end(),
            0.0,
            [peak](double sum, float db) { return sum + std::pow(10.0, (db - peak) / 10.0); });
        return peak + 10.0 * std::log10(relativePower);
    };
    return static_cast<float>(energyDb(reference) - energyDb(target));
}

} // namespace

std::array<float, 31> MatchingEngine::computeCorrection(
    const spectrum_analyzer::SpectrumData& reference,
    const spectrum_analyzer::SpectrumData& target,
    const Config& config) const
{
    if (reference.fftSize <= 0 || !std::isfinite(reference.sampleRate) || reference.sampleRate <= 0.0 ||
        reference.magnitudeDb.size() != static_cast<size_t>(reference.fftSize / 2 + 1) ||
        target.magnitudeDb.size() != reference.magnitudeDb.size())
        return {};

    // Step 1: Remove the overall level difference before smoothing, weighting, or clipping.
    std::vector<float> diff(reference.magnitudeDb.size());
    for (size_t i = 0; i < diff.size(); ++i)
        diff[i] = reference.magnitudeDb[i] - target.magnitudeDb[i];
    const float anchorDb = config.useSpectralRms ? spectralRmsDifference(reference.magnitudeDb, target.magnitudeDb)
                                                 : bandMedian(diff, reference.sampleRate / reference.fftSize);
    for (float& value : diff)
        value -= anchorDb;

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
