#include "matching_engine/MatchingEngine.hpp"

#include "spectrum_analyzer/SpectrumData.hpp"

#include <gtest/gtest.h>

using namespace matching_engine;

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

TEST(MatchingEngineTest, LouderReferenceThanTargetProducesPositiveCorrection)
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

    // Most bands should have positive correction (boost to match louder ref)
    int positiveCount = 0;
    for (int i = 0; i < 31; ++i)
    {
        if (correction[i] > 0.0f)
            ++positiveCount;
    }
    EXPECT_GT(positiveCount, 20);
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
