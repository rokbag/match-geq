#include "fft_eq/FftEq.hpp"

#include "eq_core/EqModel.hpp"

#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <span>
#include <thread>

using namespace fft_eq;

// Helper: process a vector<float> (mono) through FftEq in chunks of hostBufSize.
static std::vector<float> processSignal(FftEq& eq, const std::vector<float>& input, int hostBufSize)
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

static std::vector<float> processSignal(
    FftEq& eq, const std::vector<float>& input, std::span<const int> hostBufferSizes)
{
    std::vector<float> output(input.size());
    int bufferIndex = 0;
    int position = 0;
    while (position < static_cast<int>(input.size()))
    {
        const int requestedSize = hostBufferSizes[static_cast<size_t>(bufferIndex) % hostBufferSizes.size()];
        const int numSamples = std::min(requestedSize, static_cast<int>(input.size()) - position);
        juce::AudioBuffer<float> buffer(1, numSamples);
        std::copy(input.data() + position, input.data() + position + numSamples, buffer.getWritePointer(0));
        eq.process(buffer);
        std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + numSamples, output.data() + position);
        position += numSamples;
        ++bufferIndex;
    }
    return output;
}

// Helper: compute RMS of a range.
static float rms(const std::vector<float>& v, int start, int end)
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
    FftEq eq;
    EXPECT_EQ(eq.latencySamples(), FftEq::kDefaultBlockSize);
}

TEST(FftEqTest, SilenceInSilenceOut)
{
    FftEq eq;
    eq.prepare(44100.0);

    const int n = FftEq::kDefaultBlockSize * 4;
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

    const int totalSamples = FftEq::kDefaultBlockSize * 4; // 8192
    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / 44100.0f);

    auto output = processSignal(eq, input, 512);

    // Discard first kBlockSize samples (latency pre-fill zeros)
    const int latency = FftEq::kDefaultBlockSize;
    for (int i = latency; i < totalSamples; ++i)
        EXPECT_NEAR(output[i], input[i - latency], 1e-3f) << "mismatch at sample " << i;
}

TEST(FftEqTest, BoostAt1kHzMatchesExpected)
{
    constexpr double sampleRate = 44100.0;
    constexpr int totalSamples = FftEq::kDefaultBlockSize * 8; // 16384

    // 1 kHz pure sine
    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * i / static_cast<float>(sampleRate));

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

    auto flatOut = runWith(flatGains);
    auto boostOut = runWith(boostGains);

    const int start = FftEq::kDefaultBlockSize; // skip latency
    const float flatRms = rms(flatOut, start, totalSamples);
    const float boostRms = rms(boostOut, start, totalSamples);

    ASSERT_GT(flatRms, 1e-6f) << "flat output is silent";
    const float diffDb = 20.0f * std::log10(boostRms / flatRms);
    EXPECT_NEAR(diffDb, 6.0f, 1.5f) << "expected ~6dB boost at 1kHz";
}

TEST(FftEqTest, ArbitraryBufferSizes)
{
    constexpr double sampleRate = 44100.0;
    constexpr int totalSamples = FftEq::kDefaultBlockSize * 4;

    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / static_cast<float>(sampleRate));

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

    auto out512 = runWith(512);
    auto out1024 = runWith(1024);
    auto out2048 = runWith(2048);

    for (int i = 0; i < totalSamples; ++i)
    {
        EXPECT_NEAR(out512[i], out1024[i], 1e-4f) << "512 vs 1024 differ at " << i;
        EXPECT_NEAR(out512[i], out2048[i], 1e-4f) << "512 vs 2048 differ at " << i;
    }
}

TEST(FftEqTest, FlatResponsePreservesSignalForLargeAndVariableHostBuffers)
{
    constexpr double sampleRate = 44100.0;
    constexpr int totalSamples = 65536;
    constexpr std::array<int, 6> hostBufferSizes = {128, 257, 1024, 2048, 16384, 1};

    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / static_cast<float>(sampleRate));

    for (const int internalBlockSize : {512, 4096})
    {
        FftEq eq;
        eq.setBlockSize(internalBlockSize);
        eq.prepare(sampleRate);

        const auto output = processSignal(eq, input, hostBufferSizes);

        for (int i = internalBlockSize; i < totalSamples; ++i)
        {
            EXPECT_NEAR(output[i], input[i - internalBlockSize], 1.0e-5f)
                << "internal block " << internalBlockSize << ", sample " << i;
        }
    }
}

TEST(FftEqTest, ResetClearsState)
{
    FftEq eq;
    eq.prepare(44100.0);

    // Feed a loud signal
    const int n = FftEq::kDefaultBlockSize * 2;
    std::vector<float> loud(n, 1.0f);
    processSignal(eq, loud, 512);

    eq.reset();

    // Feed silence — output must be silence
    std::vector<float> silence(n, 0.0f);
    auto output = processSignal(eq, silence, 512);

    for (int i = 0; i < n; ++i)
        EXPECT_NEAR(output[i], 0.0f, 1e-6f) << "non-zero after reset at " << i;
}

// Checks that steady-state processing of a pure sine with constant gains produces no
// sample-level discontinuities (clicks) at OLA block boundaries.
TEST(FftEqTest, SteadyStateNoClicks)
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = FftEq::kDefaultBlockSize;
    constexpr int totalSamples = blockSize * 18; // covers 16 OLA blocks after latency

    std::array<float, eq_core::kNumBands> gains{};
    gains.fill(0.0f);
    gains[17] = 6.0f; // +6dB at ~1kHz — non-trivial but moderate

    FftEq eq;
    eq.prepare(sampleRate);
    eq.setGains(gains);

    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / static_cast<float>(sampleRate));

    auto output = processSignal(eq, input, 512);

    // For 440Hz boosted by at most 12dB (4×), max derivative ≈ 4 × 2π × 440/44100 ≈ 0.25/sample.
    // A click causes a jump >> 0.5, so this threshold safely separates bugs from valid signal.
    constexpr float kClickThreshold = 0.5f;
    for (int i = blockSize + 1; i < totalSamples; ++i)
    {
        float delta = std::abs(output[i] - output[i - 1]);
        EXPECT_LT(delta, kClickThreshold)
            << "click at sample " << i << " (block boundary: " << (i % blockSize == 0) << ")";
    }
}

// Same as SteadyStateNoClicks but with the extreme alternating ±12dB setting the user reported.
TEST(FftEqTest, SteadyStateNoClicksExtremeComb)
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = FftEq::kDefaultBlockSize;
    constexpr int totalSamples = blockSize * 18;

    std::array<float, eq_core::kNumBands> gains{};
    for (int i = 0; i < eq_core::kNumBands; ++i)
        gains[i] = (i % 2 == 0) ? 12.0f : -12.0f;

    FftEq eq;
    eq.prepare(sampleRate);
    eq.setGains(gains);

    std::vector<float> input(totalSamples);
    for (int i = 0; i < totalSamples; ++i)
        input[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f * i / static_cast<float>(sampleRate));

    auto output = processSignal(eq, input, 512);

    // Even after a comb filter, output at a single sine frequency is still a sine.
    // Max derivative for amplitude 4× at 440Hz ≈ 0.25/sample; threshold 1.0 gives 4× margin.
    constexpr float kClickThreshold = 1.0f;
    for (int i = blockSize + 1; i < totalSamples; ++i)
    {
        float delta = std::abs(output[i] - output[i - 1]);
        EXPECT_LT(delta, kClickThreshold)
            << "click at sample " << i << " (block boundary: " << (i % blockSize == 0) << ")";
    }
}

// Integration test: mirrors PluginProcessor setup and processBlock exactly.
// Exercises EqModel → callback → FftEq::setGains → FftEq::process → applyGain.
static void runProcessBlockIntegration(std::array<float, eq_core::kNumBands> modelGains,
                                       int dawBufSize,
                                       float clickThreshold)
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = FftEq::kDefaultBlockSize;
    constexpr int totalSamples = blockSize * 18;

    eq_core::EqModel model;
    FftEq eq;

    // Replicate PluginProcessor's updateFftGains callback
    auto syncGains = [&]()
    {
        std::array<float, eq_core::kNumBands> effective;
        const float strength = model.getStrength();
        for (int i = 0; i < eq_core::kNumBands; ++i)
            effective[i] = model.getBandGain(i) * strength;
        eq.setGains(effective);
    };
    model.registerBandChangedCallback([&](int, float) { syncGains(); });
    model.registerAllBandsChangedCallback([&](std::span<const float>) { syncGains(); });
    model.registerStrengthChangedCallback([&](float) { syncGains(); });

    // prepareToPlay
    eq.prepare(sampleRate);
    syncGains();

    // Set gains via model, the way user interaction does it
    model.setAllBandGains(modelGains);

    std::vector<float> leftOut, rightOut;
    leftOut.reserve(totalSamples);
    rightOut.reserve(totalSamples);

    for (int pos = 0; pos < totalSamples; pos += dawBufSize)
    {
        const int n = std::min(dawBufSize, totalSamples - pos);
        juce::AudioBuffer<float> buffer(2, n); // stereo, as processBlock receives

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int i = 0; i < n; ++i)
                data[i] = std::sin(2.0f * std::numbers::pi_v<float> * 440.0f
                                   * static_cast<float>(pos + i) / static_cast<float>(sampleRate));
        }

        // processBlock body (capture skipped, not bypassed)
        eq.process(buffer);
        buffer.applyGain(1.0f); // outputGainParam = 0 dB

        std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + n, std::back_inserter(leftOut));
        std::copy(buffer.getReadPointer(1), buffer.getReadPointer(1) + n, std::back_inserter(rightOut));
    }

    for (int i = blockSize + 1; i < totalSamples; ++i)
    {
        EXPECT_LT(std::abs(leftOut[i] - leftOut[i - 1]), clickThreshold)
            << "L click at sample " << i << " (block boundary: " << (i % blockSize == 0) << ")";
        EXPECT_LT(std::abs(rightOut[i] - rightOut[i - 1]), clickThreshold)
            << "R click at sample " << i << " (block boundary: " << (i % blockSize == 0) << ")";
    }
}

TEST(FftEqTest, ProcessBlockIntegration_ModerateGain)
{
    std::array<float, eq_core::kNumBands> gains{};
    gains.fill(0.0f);
    gains[17] = 6.0f; // +6dB at ~1kHz

    // 440Hz × 2× amplitude: max derivative ≈ 0.125/sample → 0.5 has 4× margin
    runProcessBlockIntegration(gains, /*dawBufSize=*/128, /*clickThreshold=*/0.5f);
}

TEST(FftEqTest, ProcessBlockIntegration_ExtremeComb)
{
    std::array<float, eq_core::kNumBands> gains{};
    for (int i = 0; i < eq_core::kNumBands; ++i)
        gains[i] = (i % 2 == 0) ? 12.0f : -12.0f;

    // Max amplitude after comb filter ≤ 4×; max derivative ≈ 0.25/sample → 1.0 has 4× margin
    runProcessBlockIntegration(gains, /*dawBufSize=*/128, /*clickThreshold=*/1.0f);
}

// Reproduces the user-reported artifact: 4 octave-spaced sines (100/200/400/800 Hz),
// alternating +12/-12 dB on bands 7-10 (100-200 Hz), 128-sample DAW buffer.
// Expected: no systematic click at ola_offset=3712 (= blockSize - 3×128).
// If the bug is present, the max delta at ola_offset=3712 will be significantly higher
// than the max delta at all other offsets.
TEST(FftEqTest, OctaveSines_AlternatingGains_NoArtifactAt3712)
{
    constexpr double sampleRate = 44100.0;
    constexpr int blockSize = FftEq::kDefaultBlockSize; // 4096
    constexpr int dawBufSize = 128;
    constexpr int totalSamples = blockSize * 18;

    // User-reported setup: 4 sliders from 100 Hz alternating +12/-12 dB
    std::array<float, eq_core::kNumBands> gains{};
    gains.fill(0.0f);
    gains[7]  = +12.0f; // 100 Hz
    gains[8]  = -12.0f; // 125 Hz
    gains[9]  = +12.0f; // 160 Hz
    gains[10] = -12.0f; // 200 Hz

    FftEq eq;
    eq.prepare(sampleRate);
    eq.setGains(gains);

    // 4 parallel sines at octave intervals; amplitude 0.25 each so combined peak = 1.0
    constexpr std::array<float, 4> freqs = { 100.0f, 200.0f, 400.0f, 800.0f };
    constexpr float amp = 0.25f;

    std::vector<float> leftOut;
    leftOut.reserve(totalSamples);

    for (int pos = 0; pos < totalSamples; pos += dawBufSize)
    {
        const int n = std::min(dawBufSize, totalSamples - pos);
        juce::AudioBuffer<float> buffer(2, n);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            for (int i = 0; i < n; ++i)
            {
                float s = 0.0f;
                for (float f : freqs)
                    s += amp * std::sin(2.0f * std::numbers::pi_v<float> * f
                                        * static_cast<float>(pos + i) / static_cast<float>(sampleRate));
                data[i] = s;
            }
        }
        eq.process(buffer);
        buffer.applyGain(1.0f);
        std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + n, std::back_inserter(leftOut));
    }

    float maxDeltaAt3712 = 0.0f;
    float maxDeltaAtBlockBoundary = 0.0f;

    for (int i = blockSize + 1; i < totalSamples; ++i)
    {
        float delta = std::abs(leftOut[i] - leftOut[i - 1]);
        int   off   = i % blockSize;
        if (off == 3712)
            maxDeltaAt3712 = std::max(maxDeltaAt3712, delta);
        else if (off == 0)
            maxDeltaAtBlockBoundary = std::max(maxDeltaAtBlockBoundary, delta);
    }

    // Natural max inter-sample delta for these sines after EQ ≈ 0.04/sample.
    // Any systematic OLA artifact will spike well above 0.08.
    constexpr float kClickThreshold = 0.08f;
    EXPECT_LT(maxDeltaAt3712, kClickThreshold)
        << "Systematic artifact at ola_offset=3712";
    EXPECT_LT(maxDeltaAtBlockBoundary, kClickThreshold)
        << "Systematic artifact at OLA block boundaries (ola_offset=0)";
}

TEST(FftEqTest, GainUpdateNoNaN)
{
    FftEq eq;
    eq.prepare(44100.0);

    const int totalSamples = FftEq::kDefaultBlockSize * 16;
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
