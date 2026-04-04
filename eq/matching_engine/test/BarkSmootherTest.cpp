#include "matching_engine/BarkSmoother.hpp"

#include <gtest/gtest.h>
#include <vector>

using namespace matching_engine;

TEST(BarkSmootherTest, OutputSizeMatchesInput)
{
    BarkSmoother smoother(4096, 44100.0);
    std::vector<float> input(4096 / 2 + 1, 0.0f);

    auto result = smoother.smooth(input);

    EXPECT_EQ(result.size(), input.size());
}

TEST(BarkSmootherTest, FlatInputProducesFlatOutput)
{
    BarkSmoother smoother(4096, 44100.0);
    std::vector<float> input(4096 / 2 + 1, -20.0f);

    auto result = smoother.smooth(input);

    for (size_t i = 0; i < result.size(); ++i)
    {
        EXPECT_NEAR(result[i], -20.0f, 0.01f) << "at bin " << i;
    }
}

TEST(BarkSmootherTest, SpikeIsSmoothedWithinBand)
{
    BarkSmoother smoother(4096, 44100.0);
    int numBins = 4096 / 2 + 1;
    std::vector<float> input(numBins, 0.0f);

    // Set a spike at bin corresponding to ~1 kHz
    float binWidth = 44100.0f / 4096.0f;
    int bin1k = static_cast<int>(1000.0f / binWidth);
    input[bin1k] = 10.0f;

    auto result = smoother.smooth(input);

    // The spike should be averaged within its Bark band
    // so the value at bin1k should be less than 10.0f
    EXPECT_LT(result[bin1k], 10.0f);
    // Neighboring bins in the same Bark band should have the same value
    if (bin1k + 1 < numBins)
    {
        EXPECT_FLOAT_EQ(result[bin1k], result[bin1k + 1]);
    }
}
