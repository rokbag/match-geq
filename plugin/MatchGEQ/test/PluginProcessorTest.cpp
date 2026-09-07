#include "PluginProcessor.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <gtest/gtest.h>
#include <memory>

namespace
{

constexpr double kSampleRate = 44100.0;

class PluginProcessorTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        processor = std::make_unique<PluginProcessor>();
        processor->prepareToPlay(kSampleRate, 64);
    }

    void processCaptureBlock(int numChannels, int numSamples)
    {
        juce::AudioBuffer<float> buffer(numChannels, numSamples);
        for (int channel = 0; channel < numChannels; ++channel)
            std::fill_n(buffer.getWritePointer(channel), numSamples, channel == 0 ? 0.25f : 0.75f);
        juce::MidiBuffer midi;
        processor->processBlock(buffer, midi);
    }

    std::unique_ptr<PluginProcessor> processor;
};

TEST_F(PluginProcessorTest, SupportsMonoLayout)
{
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::mono());
    layout.outputBuses.set(0, juce::AudioChannelSet::mono());

    EXPECT_TRUE(processor->checkBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorTest, SupportsStereoLayout)
{
    EXPECT_TRUE(processor->checkBusesLayoutSupported(processor->getBusesLayout()));
}

TEST_F(PluginProcessorTest, RejectsSurroundLayout)
{
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::create5point1());
    layout.outputBuses.set(0, juce::AudioChannelSet::create5point1());

    EXPECT_FALSE(processor->checkBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorTest, RejectsMismatchedInputAndOutputLayouts)
{
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::mono());
    layout.outputBuses.set(0, juce::AudioChannelSet::stereo());

    EXPECT_FALSE(processor->checkBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorTest, RejectsDisabledLayout)
{
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::disabled());
    layout.outputBuses.set(0, juce::AudioChannelSet::disabled());

    EXPECT_FALSE(processor->checkBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorTest, CapturesVariableBlocksLargerThanPreparedSize)
{
    constexpr std::array hostBlockSizes = {0, 1, 64, 128, 256, 4096, 16384};
    int capturedSamples = 0;
    processor->toggleLearn();

    for (const int blockSize : hostBlockSizes)
    {
        processCaptureBlock(2, blockSize);
        capturedSamples += blockSize;
    }

    const float expectedDuration = static_cast<float>(capturedSamples / kSampleRate);
    EXPECT_NE(
        processor->getMatchingStatus().getState(),
        eq_core::IMatchingStatus::State::Error);
    EXPECT_NEAR(
        processor->getMatchingStatus().getCapturedDurationSeconds(),
        expectedDuration,
        1.0e-6f);
}

TEST_F(PluginProcessorTest, CapturesMonoInput)
{
    processor->toggleLearn();

    processCaptureBlock(1, 4096);

    EXPECT_NEAR(
        processor->getMatchingStatus().getCapturedDurationSeconds(),
        4096.0f / static_cast<float>(kSampleRate),
        1.0e-6f);
}

TEST_F(PluginProcessorTest, ClearRejectsInFlightCaptureAnalysis)
{
    const auto lastState = std::make_shared<std::atomic<eq_core::IMatchingStatus::State>>(
        eq_core::IMatchingStatus::State::Idle);
    processor->getMatchingStatus().onStatusChanged(
        [lastState](eq_core::IMatchingStatus::State state)
        {
            lastState->store(state, std::memory_order_release);
        });
    processor->toggleLearn();
    processCaptureBlock(2, 65536);
    processor->toggleLearn();

    processor->clearCapture();
    processor.reset();

    EXPECT_EQ(
        lastState->load(std::memory_order_acquire),
        eq_core::IMatchingStatus::State::Idle);
}

TEST_F(PluginProcessorTest, DestroyDuringCaptureAnalysisIsSafe)
{
    processor->toggleLearn();
    processCaptureBlock(2, 65536);
    processor->toggleLearn();

    EXPECT_NO_THROW(processor.reset());
}

} // namespace
