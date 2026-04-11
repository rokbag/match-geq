#include "fft_eq/FftEq.hpp"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <thread>

using namespace fft_eq;

// Helper: process a vector<float> (mono) through FftEq in chunks of hostBufSize.
static std::vector<float> processSignal(FftEq &eq, const std::vector<float> &input, int hostBufSize)
{
    std::vector<float> output(input.size());
    for (int pos = 0; pos < static_cast<int>(input.size()); pos += hostBufSize)
    {
        const int n = std::min(hostBufSize, static_cast<int>(input.size()) - pos);
        juce::AudioBuffer<float> buf(1, n);
        std::copy(input.data() + pos, input.data() + pos + n, buf.getWritePointer(0));
        eq.process(buf);
        std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + n, output.data() + pos);
    }
    return output;
}

// Helper: compute RMS of a range.
static float rms(const std::vector<float> &v, int start, int end)
{
    double sum = 0.0;
    for (int i = start; i < end; ++i)
        sum += static_cast<double>(v[i]) * v[i];
    return static_cast<float>(std::sqrt(sum / (end - start)));
}

TEST(FftEqTest, PrepareDoesNotCrash)
{
    FftEq eq;
    EXPECT_NO_THROW(eq.prepare(44100.0));
    EXPECT_NO_THROW(eq.prepare(48000.0));
}

TEST(FftEqTest, LatencyIsBlockSize)
{
    EXPECT_EQ(FftEq::latencySamples(), FftEq::kBlockSize);
    EXPECT_EQ(FftEq::latencySamples(), 2048);
}

TEST(FftEqTest, SilenceInSilenceOut)
{
    FftEq eq;
    eq.prepare(44100.0);

    const int n = FftEq::kBlockSize * 4;
    std::vector<float> silence(n, 0.0f);
    auto output = processSignal(eq, silence, 512);

    for (int i = 0; i < n; ++i)
        EXPECT_FLOAT_EQ(output[i], 0.0f) << "non-zero at sample " << i;
}

TEST(FftEqTest, UnityGainsReconstruct)
{
    FftEq eq;
    eq.prepare(44100.0);

    // All gains = 0 dB → H[k] = 1 → output should equal input (after latency)
    std::array<float, eq_core::kNumBands> flatGains{};
    flatGains.fill(0.0f);
    eq.setGains(flatGains);

    const int totalSamples = FftEq::kBlockSize * 4; // 8192
    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / 44100.0f);

    auto output = processSignal(eq, input, 512);

    // Discard first kBlockSize samples (latency pre-fill zeros)
    const int latency = FftEq::kBlockSize;
    for (int i = latency; i < totalSamples; ++i)
        EXPECT_NEAR(output[i], input[i - latency], 1e-3f) << "mismatch at sample " << i;
}

TEST(FftEqTest, BoostAt1kHzMatchesExpected)
{
    constexpr double sampleRate   = 44100.0;
    constexpr int    totalSamples = FftEq::kBlockSize * 8; // 16384

    // 1 kHz pure sine
    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * i /
                            static_cast<float>(sampleRate));

    auto runWith = [&](std::array<float, eq_core::kNumBands> gains) -> std::vector<float>
    {
        FftEq eq;
        eq.prepare(sampleRate);
        eq.setGains(gains);
        return processSignal(eq, input, 512);
    };

    std::array<float, eq_core::kNumBands> flatGains{};
    flatGains.fill(0.0f);

    std::array<float, eq_core::kNumBands> boostGains{};
    boostGains.fill(0.0f);
    boostGains[17] = 6.0f; // 1 kHz band

    auto flatOut  = runWith(flatGains);
    auto boostOut = runWith(boostGains);

    const int start = FftEq::kBlockSize; // skip latency
    const float flatRms  = rms(flatOut,  start, totalSamples);
    const float boostRms = rms(boostOut, start, totalSamples);

    ASSERT_GT(flatRms, 1e-6f) << "flat output is silent";
    const float diffDb = 20.0f * std::log10(boostRms / flatRms);
    EXPECT_NEAR(diffDb, 6.0f, 1.5f) << "expected ~6dB boost at 1kHz";
}

TEST(FftEqTest, ArbitraryBufferSizes)
{
    constexpr double sampleRate   = 44100.0;
    constexpr int    totalSamples = FftEq::kBlockSize * 4;

    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i /
                            static_cast<float>(sampleRate));

    std::array<float, eq_core::kNumBands> gains{};
    gains.fill(0.0f);
    gains[17] = 3.0f; // non-trivial gain

    auto runWith = [&](int hostBufSize) -> std::vector<float>
    {
        FftEq eq;
        eq.prepare(sampleRate);
        eq.setGains(gains);
        return processSignal(eq, input, hostBufSize);
    };

    auto out512  = runWith(512);
    auto out1024 = runWith(1024);
    auto out2048 = runWith(2048);

    for (int i = 0; i < totalSamples; ++i)
    {
        EXPECT_NEAR(out512[i], out1024[i], 1e-4f) << "512 vs 1024 differ at " << i;
        EXPECT_NEAR(out512[i], out2048[i], 1e-4f) << "512 vs 2048 differ at " << i;
    }
}

TEST(FftEqTest, ResetClearsState)
{
    FftEq eq;
    eq.prepare(44100.0);

    // Feed a loud signal
    const int n = FftEq::kBlockSize * 2;
    std::vector<float> loud(n, 1.0f);
    processSignal(eq, loud, 512);

    eq.reset();

    // Feed silence — output must be silence
    std::vector<float> silence(n, 0.0f);
    auto output = processSignal(eq, silence, 512);

    for (int i = 0; i < n; ++i)
        EXPECT_NEAR(output[i], 0.0f, 1e-6f) << "non-zero after reset at " << i;
}

TEST(FftEqTest, GainUpdateNoNaN)
{
    FftEq eq;
    eq.prepare(44100.0);

    const int totalSamples = FftEq::kBlockSize * 16;
    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / 44100.0f);

    // Start a thread that repeatedly updates gains while we process
    std::atomic<bool> stop{false};
    std::thread updater(
        [&]()
        {
            int tick = 0;
            while (!stop.load(std::memory_order_relaxed))
            {
                std::array<float, eq_core::kNumBands> gains{};
                for (int i = 0; i < eq_core::kNumBands; ++i)
                    gains[i] = static_cast<float>((tick + i) % 13) - 6.0f;
                eq.setGains(gains);
                ++tick;
            }
        });

    auto output = processSignal(eq, input, 512);

    stop.store(true);
    updater.join();

    for (int i = 0; i < totalSamples; ++i)
    {
        EXPECT_FALSE(std::isnan(output[i])) << "NaN at sample " << i;
        EXPECT_FALSE(std::isinf(output[i])) << "Inf at sample " << i;
    }
}
