#include "ir_engine/IrGenerator.hpp"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <juce_dsp/juce_dsp.h>
#include <numbers>

using namespace ir_engine;

TEST(IrGeneratorTest, OutputSizeMatchesIrSize)
{
    IrGenerator gen(2048, 44100.0);
    std::array<float, 31> gains{};

    auto ir = gen.generate(gains);

    EXPECT_EQ(static_cast<int>(ir.size()), 2048);
}

TEST(IrGeneratorTest, FlatGainsProduceCenteredImpulse)
{
    IrGenerator gen(2048, 44100.0);
    std::array<float, 31> gains{};

    auto ir = gen.generate(gains);

    // Peak should be at center (N/2 = 1024)
    int peakIdx = 0;
    float peakVal = 0.0f;
    for (int i = 0; i < 2048; ++i)
    {
        if (std::abs(ir[i]) > peakVal)
        {
            peakVal = std::abs(ir[i]);
            peakIdx = i;
        }
    }
    EXPECT_EQ(peakIdx, 1024);
}

TEST(IrGeneratorTest, IrIsSymmetricAroundCenter)
{
    IrGenerator gen(2048, 44100.0);
    std::array<float, 31> gains{};
    gains[17] = 6.0f; // 1 kHz boost

    auto ir = gen.generate(gains);

    for (int i = 1; i < 1024; ++i)
    {
        EXPECT_NEAR(ir[1024 - i], ir[1024 + i], 0.001f) << "Symmetry failed at offset " << i;
    }
}

TEST(IrGeneratorTest, BoostAt1kHzRelativeToFlat)
{
    IrGenerator gen(4096, 44100.0);

    std::array<float, 31> flatGains{};
    auto flatIr = gen.generate(flatGains);

    std::array<float, 31> boostGains{};
    boostGains[17] = 6.0f; // 1 kHz = +6 dB
    auto boostIr = gen.generate(boostGains);

    // FFT both IRs and compare magnitude at 1 kHz bin
    juce::dsp::FFT fft(12); // 4096
    std::vector<float> flatFft(8192, 0.0f), boostFft(8192, 0.0f);
    std::copy(flatIr.begin(), flatIr.end(), flatFft.begin());
    std::copy(boostIr.begin(), boostIr.end(), boostFft.begin());
    fft.performRealOnlyForwardTransform(flatFft.data());
    fft.performRealOnlyForwardTransform(boostFft.data());

    float binWidth = 44100.0f / 4096.0f;
    int bin1k = static_cast<int>(std::round(1000.0f / binWidth));

    auto mag = [](float re, float im) { return std::sqrt(re * re + im * im); };

    float flatMag = mag(flatFft[2 * bin1k], flatFft[2 * bin1k + 1]);
    float boostMag = mag(boostFft[2 * bin1k], boostFft[2 * bin1k + 1]);

    float diffDb = 20.0f * std::log10(boostMag / flatMag);
    EXPECT_NEAR(diffDb, 6.0f, 1.5f); // tolerance for windowing effects
}

TEST(IrGeneratorTest, SetIrSizeChangesOutput)
{
    IrGenerator gen(2048, 44100.0);
    std::array<float, 31> gains{};

    auto ir1 = gen.generate(gains);
    gen.setIrSize(4096);
    auto ir2 = gen.generate(gains);

    EXPECT_EQ(static_cast<int>(ir1.size()), 2048);
    EXPECT_EQ(static_cast<int>(ir2.size()), 4096);
}
