#include "matching_engine/CorrectionMapper.hpp"

#include <gtest/gtest.h>
#include <vector>

using namespace matching_engine;

TEST(CorrectionMapperTest, ZeroInputProducesZeroOutput)
{
    CorrectionMapper mapper(4096, 44100.0);
    std::vector<float> input(4096 / 2 + 1, 0.0f);

    auto result = mapper.mapToBands(input, 6.0f, 1.0f);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_FLOAT_EQ(result[i], 0.0f);
    }
}

TEST(CorrectionMapperTest, SoftClipLimitsCorrection)
{
    CorrectionMapper mapper(4096, 44100.0);
    std::vector<float> input(4096 / 2 + 1, 20.0f); // way over limit

    auto result = mapper.mapToBands(input, 6.0f, 1.0f);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_LE(result[i], 6.0f);
        EXPECT_GE(result[i], -6.0f);
    }
}

TEST(CorrectionMapperTest, StrengthScalesOutput)
{
    CorrectionMapper mapper(4096, 44100.0);
    std::vector<float> input(4096 / 2 + 1, 3.0f);

    auto full = mapper.mapToBands(input, 6.0f, 1.0f);
    auto half = mapper.mapToBands(input, 6.0f, 0.5f);

    for (int i = 0; i < 31; ++i)
    {
        EXPECT_NEAR(half[i], full[i] * 0.5f, 0.01f);
    }
}
