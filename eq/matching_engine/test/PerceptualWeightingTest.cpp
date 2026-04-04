#include "matching_engine/PerceptualWeighting.hpp"

#include <gtest/gtest.h>
#include <vector>

using namespace matching_engine;

TEST(PerceptualWeightingTest, MidrangeIsUnattenuated)
{
    PerceptualWeighting pw(4096, 44100.0);
    int numBins = 4096 / 2 + 1;
    std::vector<float> input(numBins, 10.0f);
    pw.apply(input);

    // Bin at ~1 kHz should be unchanged
    float binWidth = 44100.0f / 4096.0f;
    int bin1k = static_cast<int>(1000.0f / binWidth);
    EXPECT_FLOAT_EQ(input[bin1k], 10.0f);
}

TEST(PerceptualWeightingTest, SubBassIsAttenuated)
{
    PerceptualWeighting pw(4096, 44100.0);
    int numBins = 4096 / 2 + 1;
    std::vector<float> input(numBins, 10.0f);
    pw.apply(input);

    // Bin at ~30 Hz should be attenuated (< 10.0)
    float binWidth = 44100.0f / 4096.0f;
    int bin30 = static_cast<int>(30.0f / binWidth);
    if (bin30 > 0)
    {
        EXPECT_LT(input[bin30], 10.0f);
    }
}

TEST(PerceptualWeightingTest, AirFreqIsAttenuated)
{
    PerceptualWeighting pw(4096, 44100.0);
    int numBins = 4096 / 2 + 1;
    std::vector<float> input(numBins, 10.0f);
    pw.apply(input);

    // Bin at ~18 kHz should be attenuated
    float binWidth = 44100.0f / 4096.0f;
    int bin18k = static_cast<int>(18000.0f / binWidth);
    if (bin18k < numBins)
    {
        EXPECT_LT(input[bin18k], 10.0f);
    }
}
