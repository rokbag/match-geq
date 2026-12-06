#include "spectrum_analyzer/SpectrumAnalyzer.hpp"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

using namespace spectrum_analyzer;

TEST(SpectrumAnalyzerTest, IncompleteWindowHasNoSpectrum)
{
    constexpr int fftSize = 65536;
    SpectrumAnalyzer analyzer(fftSize);
    for (const double sampleRate : {44100.0, 48000.0, 96000.0})
    {
        for (const int length : {0, 1, fftSize - 1, static_cast<int>(sampleRate)})
        {
            if (length >= fftSize)
            {
                continue;
            }
            const auto result = analyzer.analyze(std::vector<float>(length, 0.5f), sampleRate);
            EXPECT_TRUE(result.magnitudeDb.empty()) << length << " samples at " << sampleRate;
        }
    }
}

TEST(SpectrumAnalyzerTest, CompleteSilentWindowHasNoiseFloor)
{
    SpectrumAnalyzer analyzer(65536);
    for (const int length : {65536, 65537})
    {
        const auto result = analyzer.analyze(std::vector<float>(length, 0.0f), 48000.0);
        ASSERT_EQ(result.magnitudeDb.size(), 32769);
        for (const auto db : result.magnitudeDb)
        {
            EXPECT_FLOAT_EQ(db, -200.0f);
        }
    }
}

TEST(SpectrumAnalyzerTest, IncompleteTrailingWindowIsExcluded)
{
    SpectrumAnalyzer analyzer(65536);
    std::vector<float> audio(65536, 0.25f);
    const auto complete = analyzer.analyze(audio, 96000.0);
    audio.push_back(1.0f);
    EXPECT_EQ(analyzer.analyze(audio, 96000.0).magnitudeDb, complete.magnitudeDb);
}

TEST(SpectrumAnalyzerTest, AverageRejectsMissingSpectrum)
{
    const std::array<SpectrumData, 1> spectra{};
    EXPECT_TRUE(SpectrumAnalyzer::average(spectra).magnitudeDb.empty());
}

TEST(SpectrumAnalyzerTest, OutputHasCorrectBinCount)
{
    SpectrumAnalyzer analyzer(4096);
    std::vector<float> silence(44100, 0.0f);

    auto result = analyzer.analyze(silence, 44100.0);

    EXPECT_EQ(static_cast<int>(result.magnitudeDb.size()), 4096 / 2 + 1);
    EXPECT_EQ(result.fftSize, 4096);
    EXPECT_DOUBLE_EQ(result.sampleRate, 44100.0);
}

TEST(SpectrumAnalyzerTest, SineWavePeaksAtCorrectBin)
{
    constexpr double sampleRate = 44100.0;
    constexpr int numSamples = 44100;
    constexpr float freq = 1000.0f;

    std::vector<float> sine(numSamples);
    for (int i = 0; i < numSamples; ++i)
    {
        sine[i] =
            std::sin(2.0f * std::numbers::pi_v<float> * freq * static_cast<float>(i) / static_cast<float>(sampleRate));
    }

    SpectrumAnalyzer analyzer(4096);
    auto result = analyzer.analyze(sine, sampleRate);

    // Find peak bin (skip DC)
    int peakBin = 1;
    float peakDb = result.magnitudeDb[1];
    for (size_t i = 2; i < result.magnitudeDb.size(); ++i)
    {
        if (result.magnitudeDb[i] > peakDb)
        {
            peakDb = result.magnitudeDb[i];
            peakBin = static_cast<int>(i);
        }
    }

    float expectedBin = static_cast<float>(freq) / (static_cast<float>(sampleRate) / 4096.0f);
    EXPECT_NEAR(static_cast<float>(peakBin), expectedBin, 2.0f);
}

TEST(SpectrumAnalyzerTest, AverageOfIdenticalSpectra)
{
    SpectrumData s1;
    s1.magnitudeDb = {-10.0f, -20.0f, -30.0f};
    s1.sampleRate = 44100.0;
    s1.fftSize = 4;

    SpectrumData s2 = s1;

    std::array<SpectrumData, 2> spectra = {s1, s2};
    auto result = SpectrumAnalyzer::average(spectra);

    // After median normalization: median={-20}, normalized={10,0,-10} for both → average={10,0,-10}
    EXPECT_FLOAT_EQ(result.magnitudeDb[0], 10.0f);
    EXPECT_FLOAT_EQ(result.magnitudeDb[1], 0.0f);
    EXPECT_FLOAT_EQ(result.magnitudeDb[2], -10.0f);
}

TEST(SpectrumAnalyzerTest, AverageOfDifferentSpectra)
{
    // s1 and s2 have the same shape but different levels — average should reflect the common shape
    SpectrumData s1;
    s1.magnitudeDb = {0.0f, -10.0f};
    s1.sampleRate = 44100.0;
    s1.fftSize = 2;

    SpectrumData s2;
    s2.magnitudeDb = {-20.0f, -30.0f};
    s2.sampleRate = 44100.0;
    s2.fftSize = 2;

    std::array<SpectrumData, 2> spectra = {s1, s2};
    auto result = SpectrumAnalyzer::average(spectra);

    // s1 median=0 → {0,-10}; s2 median=-20 → {0,-10}; average={0,-10}
    EXPECT_FLOAT_EQ(result.magnitudeDb[0], 0.0f);
    EXPECT_FLOAT_EQ(result.magnitudeDb[1], -10.0f);
}
