#include "eq_core/EqModel.hpp"
#include "eq_core/FreqEnvelope.hpp"

#include <gtest/gtest.h>

using namespace eq_core;

class EqModelTest : public ::testing::Test
{
protected:
    EqModel model;
};

// --- Band gains ---

TEST_F(EqModelTest, DefaultGainsAreZero)
{
    for (int i = 0; i < kNumBands; ++i)
    {
        EXPECT_FLOAT_EQ(model.getBandGain(i), 0.0f);
    }
}

TEST_F(EqModelTest, SetBandGainUpdatesValue)
{
    model.setBandGain(15, 3.0f);
    EXPECT_FLOAT_EQ(model.getBandGain(15), 3.0f);
}

TEST_F(EqModelTest, GainIsClampedToRange)
{
    model.setBandGain(0, 15.0f);
    EXPECT_FLOAT_EQ(model.getBandGain(0), kMaxGainDb);

    model.setBandGain(0, -15.0f);
    EXPECT_FLOAT_EQ(model.getBandGain(0), kMinGainDb);
}

TEST_F(EqModelTest, GainIsQuantizedToTenthDb)
{
    model.setBandGain(0, 3.3f);
    EXPECT_FLOAT_EQ(model.getBandGain(0), 3.3f);

    model.setBandGain(0, 3.2f);
    EXPECT_FLOAT_EQ(model.getBandGain(0), 3.2f);
}

TEST_F(EqModelTest, InvalidBandIndexIsIgnored)
{
    model.setBandGain(-1, 5.0f);
    model.setBandGain(31, 5.0f);
    EXPECT_FLOAT_EQ(model.getBandGain(-1), 0.0f);
    EXPECT_FLOAT_EQ(model.getBandGain(31), 0.0f);
}

TEST_F(EqModelTest, SubscriptionLifetimeReleasesCallbackAndStopsDelivery)
{
    int calls = 0;
    auto owner = std::make_shared<int>(1);
    const std::weak_ptr<int> weak = owner;
    {
        auto subscription = model.registerBandChangedCallback([owner, &calls](int, float) { ++calls; });
        owner.reset();
        EXPECT_EQ(model.subscriberCount(), 1u);
        model.setBandGain(0, 1.0f);
        EXPECT_EQ(calls, 1);
        auto moved = std::move(subscription);
        EXPECT_EQ(subscription.id(), IEqModel::NoSubscriber);
        model.setBandGain(0, 2.0f);
        EXPECT_EQ(calls, 2);
    }
    EXPECT_EQ(model.subscriberCount(), 0u);
    EXPECT_TRUE(weak.expired());
    model.setBandGain(0, 3.0f);
    EXPECT_EQ(calls, 2);
}

TEST_F(EqModelTest, CallbackCanDisconnectItselfAndAnotherListener)
{
    Subscription first;
    Subscription second;
    int calls = 0;
    first = model.registerStrengthChangedCallback(
        [&](float)
        {
            ++calls;
            first.disconnect();
            second.disconnect();
        });
    second = model.registerStrengthChangedCallback([&](float) { calls += 100; });
    model.setStrength(0.5f);
    model.setStrength(0.25f);
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(model.subscriberCount(), 0u);
}

TEST_F(EqModelTest, SubscriptionMayOutlivePublisher)
{
    Subscription subscription;
    auto owner = std::make_shared<int>(1);
    const std::weak_ptr<int> weak = owner;
    {
        EqModel publisher;
        subscription = publisher.registerBypassChangedCallback([owner](bool) {});
        owner.reset();
        EXPECT_FALSE(weak.expired());
    }
    EXPECT_TRUE(weak.expired());
    EXPECT_NO_THROW(subscription.disconnect());
}

// --- Callbacks ---

TEST_F(EqModelTest, BandCallbackFiresOnChange)
{
    int cbBand = -1;
    float cbGain = 0.0f;
    const auto subscription0 = model.registerBandChangedCallback(
        [&](int band, float gain)
        {
            cbBand = band;
            cbGain = gain;
        });

    model.setBandGain(5, 2.0f);
    EXPECT_EQ(cbBand, 5);
    EXPECT_FLOAT_EQ(cbGain, 2.0f);
}

TEST_F(EqModelTest, NoCallbackWhenValueUnchanged)
{
    model.setBandGain(0, 1.0f);

    int callCount = 0;
    const auto subscription1 = model.registerBandChangedCallback([&](int, float) { ++callCount; });

    model.setBandGain(0, 1.0f);
    EXPECT_EQ(callCount, 0);
}

TEST_F(EqModelTest, EchoSuppressionExcludesSubscriber)
{
    int count1 = 0, count2 = 0;
    auto id1 = model.registerBandChangedCallback([&](int, float) { ++count1; });
    const auto subscription2 = model.registerBandChangedCallback([&](int, float) { ++count2; });

    model.setBandGain(0, 1.0f, id1.id());
    EXPECT_EQ(count1, 0);
    EXPECT_EQ(count2, 1);
}

TEST_F(EqModelTest, SetAllBandGainsFiresCallback)
{
    bool called = false;
    const auto subscription3 = model.registerAllBandsChangedCallback(
        [&](std::span<const float> g)
        {
            called = true;
            EXPECT_EQ(static_cast<int>(g.size()), kNumBands);
            EXPECT_FLOAT_EQ(g[0], 3.0f);
        });

    std::array<float, kNumBands> gains;
    gains.fill(3.0f);
    model.setAllBandGains(gains);
    EXPECT_TRUE(called);
}

TEST_F(EqModelTest, SetAllBandGainsEchoSuppression)
{
    int count1 = 0, count2 = 0;
    auto id1 = model.registerAllBandsChangedCallback([&](std::span<const float>) { ++count1; });
    const auto subscription4 = model.registerAllBandsChangedCallback([&](std::span<const float>) { ++count2; });

    std::array<float, kNumBands> gains;
    gains.fill(1.0f);
    model.setAllBandGains(gains, id1.id());
    EXPECT_EQ(count1, 0);
    EXPECT_EQ(count2, 1);
}

TEST_F(EqModelTest, ResetAllBandsSetsToZero)
{
    model.setBandGain(10, 5.0f);
    model.resetAllBands();
    EXPECT_FLOAT_EQ(model.getBandGain(10), 0.0f);
}

// --- Strength ---

TEST_F(EqModelTest, DefaultStrengthIsOne)
{
    EXPECT_FLOAT_EQ(model.getStrength(), 1.0f);
}

TEST_F(EqModelTest, StrengthClampedAndCallbackFires)
{
    float cbStrength = -1.0f;
    const auto subscription5 = model.registerStrengthChangedCallback([&](float s) { cbStrength = s; });

    model.setStrength(0.75f);
    EXPECT_FLOAT_EQ(model.getStrength(), 0.75f);
    EXPECT_FLOAT_EQ(cbStrength, 0.75f);

    model.setStrength(1.5f);
    EXPECT_FLOAT_EQ(model.getStrength(), 1.0f);
}

// --- Bypass ---

TEST_F(EqModelTest, DefaultBypassIsFalse)
{
    EXPECT_FALSE(model.isBypassed());
}

TEST_F(EqModelTest, BypassCallbackFires)
{
    bool cbBypassed = false;
    const auto subscription6 = model.registerBypassChangedCallback([&](bool b) { cbBypassed = b; });

    model.setBypassed(true);
    EXPECT_TRUE(model.isBypassed());
    EXPECT_TRUE(cbBypassed);
}

TEST_F(EqModelTest, NoBypassCallbackWhenUnchanged)
{
    int count = 0;
    const auto subscription7 = model.registerBypassChangedCallback([&](bool) { ++count; });

    model.setBypassed(false); // already false
    EXPECT_EQ(count, 0);
}

TEST(FreqEnvelopeTest, FadesToZeroOverFourBandsOutsideSelectedRange)
{
    const auto env = computeFreqEnvelope(10.0f, 20.0f);

    EXPECT_FLOAT_EQ(env[10], 1.0f);
    EXPECT_FLOAT_EQ(env[9], 0.75f);
    EXPECT_FLOAT_EQ(env[6], 0.0f);
    EXPECT_FLOAT_EQ(env[20], 1.0f);
    EXPECT_FLOAT_EQ(env[21], 0.75f);
    EXPECT_FLOAT_EQ(env[24], 0.0f);
}

TEST(FreqEnvelopeTest, FullRangeKeepsAllBandsAtFullWeight)
{
    const auto env = computeFreqEnvelope(0.0f, static_cast<float>(kNumBands - 1));

    for (float value : env)
    {
        EXPECT_FLOAT_EQ(value, 1.0f);
    }
}
