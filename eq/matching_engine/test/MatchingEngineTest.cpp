#include "matching_engine/MatchingEngine.hpp"

#include "spectrum_analyzer/SpectrumData.hpp"

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

using namespace matching_engine;

namespace
{

void setRange(
    spectrum_analyzer::SpectrumData& spectrum, float lowerHz, float upperHz, float magnitudeDb)
{
    const float binWidth = static_cast<float>(spectrum.sampleRate) / static_cast<float>(spectrum.fftSize);
    const int startBin = std::max(0, static_cast<int>(std::ceil(lowerHz / binWidth)));
    const int endBin = std::min(
        static_cast<int>(spectrum.magnitudeDb.size()), static_cast<int>(std::floor(upperHz / binWidth)) + 1);

    for (int bin = startBin; bin < endBin; ++bin)
    {
        spectrum.magnitudeDb[static_cast<size_t>(bin)] = magnitudeDb;
    }
}

} // namespace

TEST(MatchingEngineTest, IdenticalSpectraProduceZeroCorrection)
{
    spectrum_analyzer::SpectrumData ref;
    ref.magnitudeDb.assign(2049, -20.0f); // 4096/2+1
    ref.sampleRate = 44100.0;
    ref.fftSize = 4096;

    spectrum_analyzer::SpectrumData target = ref;

    MatchingEngine engine;
    MatchingEngine::Config config;
    auto correction = engine.computeCorrection(ref, target, config);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_NEAR(correction[i], 0.0f, 0.01f) << "band " << i;
    }
}

TEST(MatchingEngineTest, GlobalLevelDifferenceProducesZeroCorrection)
{
    int numBins = 4096 / 2 + 1;

    spectrum_analyzer::SpectrumData ref;
    ref.magnitudeDb.assign(numBins, -10.0f); // louder
    ref.sampleRate = 44100.0;
    ref.fftSize = 4096;

    spectrum_analyzer::SpectrumData target;
    target.magnitudeDb.assign(numBins, -20.0f); // quieter
    target.sampleRate = 44100.0;
    target.fftSize = 4096;

    MatchingEngine engine;
    MatchingEngine::Config config;
    config.maxCorrectionDb = 12.0f;
    auto correction = engine.computeCorrection(ref, target, config);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_NEAR(correction[i], 0.0f, 0.01f) << "band " << i;
    }
}

TEST(MatchingEngineTest, CorrectionRespectsSoftClip)
{
    int numBins = 4096 / 2 + 1;

    spectrum_analyzer::SpectrumData ref;
    ref.magnitudeDb.assign(numBins, 0.0f);
    ref.sampleRate = 44100.0;
    ref.fftSize = 4096;

    spectrum_analyzer::SpectrumData target;
    target.magnitudeDb.assign(numBins, -30.0f); // huge difference
    target.sampleRate = 44100.0;
    target.fftSize = 4096;

    MatchingEngine engine;
    MatchingEngine::Config config;
    config.maxCorrectionDb = 6.0f;
    auto correction = engine.computeCorrection(ref, target, config);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_LE(correction[i], 6.0f);
        EXPECT_GE(correction[i], -6.0f);
    }
}

TEST(MatchingEngineTest, LowFrequencyCorrectionsDoNotCancelAcrossFirstBarkBand)
{
    constexpr int fftSize = 65536;
    constexpr double sampleRate = 44100.0;
    const int numBins = fftSize / 2 + 1;

    spectrum_analyzer::SpectrumData ref;
    ref.magnitudeDb.assign(numBins, 0.0f);
    ref.sampleRate = sampleRate;
    ref.fftSize = fftSize;

    spectrum_analyzer::SpectrumData target = ref;

    setRange(ref, 35.0f, 55.0f, 8.0f);
    setRange(ref, 75.0f, 95.0f, -8.0f);

    MatchingEngine engine;
    MatchingEngine::Config config;
    config.maxCorrectionDb = 12.0f;

    const auto correction = engine.computeCorrection(ref, target, config);

    EXPECT_GT(correction[3], 3.0f); // 40 Hz
    EXPECT_LT(correction[6], -3.0f); // 80 Hz
}

TEST(MatchingEngineTest, AdjacentIsoBandsDoNotCancelInsideOneBarkBand)
{
    constexpr int fftSize = 65536;
    constexpr double sampleRate = 44100.0;
    const int numBins = fftSize / 2 + 1;

    spectrum_analyzer::SpectrumData ref;
    ref.magnitudeDb.assign(numBins, 0.0f);
    ref.sampleRate = sampleRate;
    ref.fftSize = fftSize;

    spectrum_analyzer::SpectrumData target = ref;

    setRange(ref, 112.0f, 140.0f, 8.0f);
    setRange(ref, 145.0f, 180.0f, -8.0f);

    MatchingEngine engine;
    MatchingEngine::Config config;
    config.maxCorrectionDb = 12.0f;

    const auto correction = engine.computeCorrection(ref, target, config);

    EXPECT_GT(correction[8], 3.0f); // 125 Hz
    EXPECT_LT(correction[9], -3.0f); // 160 Hz
}
