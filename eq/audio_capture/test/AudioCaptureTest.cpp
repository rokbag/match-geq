#include "audio_capture/AudioCapture.hpp"

#include <gtest/gtest.h>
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
