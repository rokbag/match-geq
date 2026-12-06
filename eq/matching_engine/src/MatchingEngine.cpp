#include "matching_engine/ReferenceMatching.hpp"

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
    if (values.size() % 2 == 0)
    {
        return 0.5f * (*std::max_element(values.begin(), middle) + *middle);
    }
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
        if (centre < kAnchorMinHz || centre > kAnchorMaxHz)
        {
            continue;
        }
        const auto start = static_cast<size_t>(std::min(bins, std::ceil(centre / ratio / binWidth)));
        const auto end = static_cast<size_t>(std::min(bins, std::floor(centre * ratio / binWidth) + 1.0));
        if (start >= end)
        {
            continue;
        }
        const auto band = difference.subspan(start, end - start);
        const auto sum = std::accumulate(band.begin(), band.end(), 0.0);
        bandDifferences[count++] = static_cast<float>(sum / static_cast<double>(band.size()));
    }
    if (count > 0)
    {
        return median(std::span{bandDifferences}.first(count));
    }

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

using Spectrum = spectrum_analyzer::SpectrumData;
constexpr std::array bassEdges{30.0, 60.0, 120.0, 240.0};
constexpr std::array bassControlsHz{28.0, 42.4, 84.9, 169.7, 250.0};
constexpr float bassBlendEndHz = 250.0f;
constexpr double thirdOctaveEdge = 1.122462048309373;

double powerFromDb(double db)
{
    return std::pow(10.0, db / 10.0);
}

double powerDb(double power)
{
    return 10.0 * std::log10(std::max(power, 1e-30));
}

std::span<const float> spectrumRange(const Spectrum& spectrum, double low, double high)
{
    const double binWidth = spectrum.sampleRate / spectrum.fftSize;
    const double count = static_cast<double>(spectrum.magnitudeDb.size());
    const auto start = static_cast<size_t>(std::min(count, std::ceil(low / binWidth)));
    const auto end = static_cast<size_t>(std::min(count, std::ceil(high / binWidth)));
    return std::span{spectrum.magnitudeDb}.subspan(start, end - start);
}

double totalPower(std::span<const float> bins)
{
    return std::accumulate(bins.begin(), bins.end(), 0.0, [](double sum, float db) { return sum + powerFromDb(db); });
}

BassProfile measureProfile(const Spectrum& spectrum, const std::array<double, 4>& edges, double anchorDb)
{
    BassProfile result{};
    for (size_t band = 0; band < result.size(); ++band)
    {
        result[band] = powerDb(totalPower(spectrumRange(spectrum, edges[band], edges[band + 1]))) - anchorDb;
    }
    return result;
}

double percentile(std::span<double> values, double fraction)
{
    std::ranges::sort(values);
    const double index = fraction * static_cast<double>(values.size() - 1);
    return std::lerp(
        values[static_cast<size_t>(index)], values[static_cast<size_t>(std::ceil(index))], index - std::floor(index));
}

double interpolateLog(double hz, std::span<const double> frequencies, std::span<const double> values)
{
    if (hz <= frequencies.front())
    {
        return values.front();
    }
    if (hz >= frequencies.back())
    {
        return values.back();
    }
    const auto upper = static_cast<size_t>(std::ranges::upper_bound(frequencies, hz) - frequencies.begin());
    const auto lower = upper - 1;
    return std::lerp(
        values[lower],
        values[upper],
        std::log(hz / frequencies[lower]) / std::log(frequencies[upper] / frequencies[lower]));
}

double broadGain(double hz, const std::array<double, 5>& frequencies, const BassProfile& controls)
{
    const std::array values{0.0, controls[0], controls[1], controls[2], 0.0};
    return interpolateLog(hz, frequencies, values);
}

using EqGains = std::array<float, eq_core::kNumBands>;

void applyProfileBass(EqGains& gains, const BassProfile& controls, float limit)
{
    constexpr double lastBassControlHz = 169.7;
    for (size_t band = 0; band < gains.size(); ++band)
    {
        const double hz = eq_core::kIsoFrequencies[band];
        if (hz >= bassBlendEndHz)
        {
            break;
        }
        const double existingWeight =
            std::clamp(std::log(hz / lastBassControlHz) / std::log(bassBlendEndHz / lastBassControlHz), 0.0, 1.0);
        gains[band] = static_cast<float>(std::clamp(
            broadGain(hz, bassControlsHz, controls) + existingWeight * gains[band],
            -static_cast<double>(limit),
            static_cast<double>(limit)));
    }
}

BassProfile closestProfileChange(const BassProfile& target, std::span<const BassProfile> references)
{
    BassProfile distancesScale{};
    std::vector<double> values(references.size());
    for (size_t band = 0; band < target.size(); ++band)
    {
        std::ranges::transform(references, values.begin(), [band](const auto& reference) { return reference[band]; });
        const double lower = percentile(values, .25);
        const double upper = percentile(values, .75);
        distancesScale[band] = std::max(upper - lower, 1.5);
    }

    std::vector<std::pair<double, size_t>> ranked(references.size());
    for (size_t index = 0; index < references.size(); ++index)
    {
        double distance = 0.0;
        for (size_t band = 0; band < target.size(); ++band)
        {
            const double delta = (references[index][band] - target[band]) / distancesScale[band];
            distance += delta * delta;
        }
        ranked[index] = {distance, index};
    }
    std::ranges::sort(ranked);
    const auto& first = references[ranked[0].second];
    const auto& second = references[ranked[references.size() > 1 ? 1 : 0].second];
    constexpr double closestProfileStrength = .55;
    BassProfile change{};
    for (size_t band = 0; band < target.size(); ++band)
    {
        change[band] = closestProfileStrength * (std::midpoint(first[band], second[band]) - target[band]);
    }
    return change;
}

BassProfile fitBassGains(const Spectrum& target, const BassProfile& desired)
{
    // Fit three broad controls to the energy of the target itself, including overlap between controls.
    struct Bin
    {
        double power;
        BassProfile weights;
    };
    std::array<std::vector<Bin>, 3> bands;
    BassProfile originalPower{};
    const double binWidth = target.sampleRate / target.fftSize;
    for (size_t i = 0; i < target.magnitudeDb.size(); ++i)
    {
        const double hz = i * binWidth;
        if (hz < bassEdges.front())
        {
            continue;
        }
        if (hz >= bassEdges.back())
        {
            break;
        }
        const auto band = static_cast<size_t>(std::ranges::upper_bound(bassEdges, hz) - bassEdges.begin() - 1);
        const double power = powerFromDb(target.magnitudeDb[i]);
        originalPower[band] += power;
        bands[band].push_back(
            {power,
             {broadGain(hz, bassControlsHz, {1, 0, 0}),
              broadGain(hz, bassControlsHz, {0, 1, 0}),
              broadGain(hz, bassControlsHz, {0, 0, 1})}});
    }

    BassProfile gains{};
    const auto cost = [&]
    {
        double error = .04 * std::inner_product(gains.begin(), gains.end(), gains.begin(), 0.0);
        for (size_t band = 0; band < bands.size(); ++band)
        {
            double correctedPower = 0.0;
            for (const auto& bin : bands[band])
            {
                correctedPower +=
                    bin.power * powerFromDb(std::inner_product(gains.begin(), gains.end(), bin.weights.begin(), 0.0));
            }
            const double delta = powerDb(correctedPower) - powerDb(originalPower[band]) - desired[band];
            error += delta * delta;
        }
        return error;
    };
    constexpr int fitPasses = 8;
    constexpr int searchSteps = 12;
    for (int pass = 0; pass < fitPasses; ++pass)
    {
        for (auto& gain : gains)
        {
            double lower = -4.0;
            double upper = 3.0;
            for (int step = 0; step < searchSteps; ++step)
            {
                gain = std::lerp(lower, upper, 1.0 / 3.0);
                const double left = gain;
                const double leftCost = cost();
                gain = std::lerp(lower, upper, 2.0 / 3.0);
                if (leftCost <= cost())
                {
                    upper = gain;
                }
                else
                {
                    lower = left;
                }
            }
            gain = std::midpoint(lower, upper);
        }
    }
    return gains;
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
    {
        return {};
    }

    // Step 1: Remove the overall level difference before smoothing, weighting, or clipping.
    std::vector<float> diff(reference.magnitudeDb.size());
    for (size_t i = 0; i < diff.size(); ++i)
    {
        diff[i] = reference.magnitudeDb[i] - target.magnitudeDb[i];
    }
    const float anchorDb = config.useSpectralRms ? spectralRmsDifference(reference.magnitudeDb, target.magnitudeDb)
                                                 : bandMedian(diff, reference.sampleRate / reference.fftSize);
    for (float& value : diff)
    {
        value -= anchorDb;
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

bool isUsableSpectrum(const spectrum_analyzer::SpectrumData& spectrum)
{
    // Silence retains the analyzer's -200 dB floor; incomplete data has no bins.
    constexpr float noiseFloorDb = -200.0f;
    return !spectrum.magnitudeDb.empty() &&
        std::all_of(
            spectrum.magnitudeDb.begin(),
            spectrum.magnitudeDb.end(),
            [](float value) { return std::isfinite(value); }) &&
        *std::max_element(spectrum.magnitudeDb.begin(), spectrum.magnitudeDb.end()) > noiseFloorDb;
}

BassProfile measureBassProfile(const Spectrum& spectrum)
{
    double middleDb = 0.0;
    int middleBands = 0;
    for (double hz : eq_core::kIsoFrequencies)
    {
        if (hz < 315.0 || hz > 3150.0)
        {
            continue;
        }
        const auto band = spectrumRange(spectrum, hz / thirdOctaveEdge, hz * thirdOctaveEdge);
        if (band.empty())
        {
            continue;
        }
        middleDb += powerDb(totalPower(band));
        ++middleBands;
    }

    return measureProfile(spectrum, bassEdges, middleDb / std::max(middleBands, 1));
}

std::array<float, eq_core::kNumBands> computeReferenceCorrection(
    const spectrum_analyzer::StereoSpectrum& reference,
    const spectrum_analyzer::StereoSpectrum& target,
    std::span<const BassProfile> referenceBassProfiles,
    eq_core::MatchMode mode,
    const MatchingEngine::Config& config)
{
    const auto usableChannels = [](const spectrum_analyzer::StereoSpectrum& spectrum)
    { return std::all_of(spectrum.channels.begin(), spectrum.channels.end(), isUsableSpectrum); };
    // A silent channel has no spectral shape to match; use combined power for that case.
    const MatchingEngine engine;
    EqGains gains;
    if (mode == eq_core::MatchMode::AverageLR && usableChannels(reference) && usableChannels(target))
    {
        gains = engine.computeCorrection(reference.channels[0], target.channels[0], config);
        const auto right = engine.computeCorrection(reference.channels[1], target.channels[1], config);
        for (size_t band = 0; band < gains.size(); ++band)
        {
            gains[band] = 0.5f * (gains[band] + right[band]);
        }
    }
    else
    {
        gains = engine.computeCorrection(reference.power, target.power, config);
    }

    // Older projects may have only the averaged spectrum when the original files are unavailable.
    BassProfile desired;
    const auto targetProfile = measureBassProfile(target.power);
    if (referenceBassProfiles.empty())
    {
        const std::array<BassProfile, 1> fallback{measureBassProfile(reference.power)};
        desired = closestProfileChange(targetProfile, fallback);
    }
    else
    {
        desired = closestProfileChange(targetProfile, referenceBassProfiles);
    }
    applyProfileBass(gains, fitBassGains(target.power, desired), config.maxCorrectionDb);
    return gains;
}

} // namespace matching_engine
