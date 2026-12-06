#include "audio_capture/AudioCapture.hpp"

#include <atomic>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace audio_capture;

class AudioCaptureTest : public ::testing::Test
{
protected:
    AudioCapture capture;

    void SetUp() override { capture.prepare(44100.0, 5); }
};

TEST_F(AudioCaptureTest, InitiallyNotCapturing)
{
    EXPECT_FALSE(capture.isCapturing());
}

TEST_F(AudioCaptureTest, StartStopCapture)
{
    capture.startCapture();
    EXPECT_TRUE(capture.isCapturing());
    capture.stopCapture();
    EXPECT_FALSE(capture.isCapturing());
}

TEST_F(AudioCaptureTest, WriteSamplesAndRetrieve)
{
    capture.startCapture();
    std::vector<float> samples = {0.1f, 0.2f, 0.3f, 0.4f};
    capture.writeSamples(samples.data(), static_cast<int>(samples.size()));
    capture.stopCapture();

    auto captured = capture.getCapturedAudio();
    ASSERT_EQ(captured.size(), 4u);
    EXPECT_FLOAT_EQ(captured[0], 0.1f);
    EXPECT_FLOAT_EQ(captured[3], 0.4f);
}

TEST_F(AudioCaptureTest, CapturedDuration)
{
    capture.startCapture();
    std::vector<float> samples(44100, 0.5f);
    capture.writeSamples(samples.data(), static_cast<int>(samples.size()));
    capture.stopCapture();

    EXPECT_NEAR(capture.getCapturedDurationSeconds(), 1.0f, 0.001f);
}

TEST_F(AudioCaptureTest, BufferOverflowClamps)
{
    capture.prepare(44100.0, 1); // 1 second max
    capture.startCapture();
    std::vector<float> samples(44100 * 2, 0.5f); // 2 seconds
    capture.writeSamples(samples.data(), static_cast<int>(samples.size()));
    capture.stopCapture();

    EXPECT_LE(capture.getCapturedDurationSeconds(), 1.01f);
}

TEST_F(AudioCaptureTest, WriteSamplesIgnoredWhenNotCapturing)
{
    std::vector<float> samples = {1.0f, 2.0f};
    capture.writeSamples(samples.data(), static_cast<int>(samples.size()));

    EXPECT_EQ(capture.getCapturedAudio().size(), 0u);
}

TEST_F(AudioCaptureTest, SampleRateStored)
{
    EXPECT_DOUBLE_EQ(capture.getSampleRate(), 44100.0);
}

TEST_F(AudioCaptureTest, StartCaptureResetsPosition)
{
    capture.startCapture();
    std::vector<float> samples = {1.0f, 2.0f};
    capture.writeSamples(samples.data(), 2);
    capture.stopCapture();

    capture.startCapture(); // reset
    capture.stopCapture();
    EXPECT_EQ(capture.getCapturedAudio().size(), 0u);
}

TEST_F(AudioCaptureTest, StopCapturePublishesStableBuffer)
{
    std::vector<float> samples(257, 0.25f);
    std::atomic<bool> writerStarted{false};
    capture.startCapture();

    std::thread writer(
        [&]()
        {
            writerStarted.store(true, std::memory_order_release);
            while (capture.isCapturing())
            {
                capture.writeSamples(samples.data(), static_cast<int>(samples.size()));
            }
        });

    while (!writerStarted.load(std::memory_order_acquire))
    {
        std::this_thread::yield();
    }

    capture.stopCapture();
    const auto capturedSize = capture.getCapturedAudio().size();
    writer.join();

    EXPECT_EQ(capture.getCapturedAudio().size(), capturedSize);
    for (const float sample : capture.getCapturedAudio())
    {
        EXPECT_FLOAT_EQ(sample, 0.25f);
    }
}

TEST_F(AudioCaptureTest, IgnoresEmptyWrites)
{
    capture.startCapture();

    capture.writeSamples(nullptr, 1);
    capture.writeSamples(nullptr, 0);

    capture.stopCapture();
    EXPECT_TRUE(capture.getCapturedAudio().empty());
}

TEST_F(AudioCaptureTest, PrepareStopsInFlightCaptureBeforeResizing)
{
    std::vector<float> samples(257, 0.25f);
    std::atomic<bool> writerStarted{false};
    capture.startCapture();
    std::thread writer(
        [&]()
        {
            writerStarted.store(true, std::memory_order_release);
            while (capture.isCapturing())
            {
                capture.writeSamples(samples.data(), static_cast<int>(samples.size()));
            }
        });

    while (!writerStarted.load(std::memory_order_acquire))
    {
        std::this_thread::yield();
    }

    capture.prepare(48000.0, 1);
    writer.join();

    EXPECT_FALSE(capture.isCapturing());
    EXPECT_DOUBLE_EQ(capture.getSampleRate(), 48000.0);
    EXPECT_TRUE(capture.getCapturedAudio().empty());
}
