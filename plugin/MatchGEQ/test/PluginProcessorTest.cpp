#include "PluginProcessor.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>

namespace
{

constexpr double kSampleRate = 44100.0;

struct ImpulseResult
{
    int peakPosition = -1;
    float peakMagnitude = 0.0f;
};

ImpulseResult processImpulseAndFindPeak(
    PluginProcessor& processor,
    bool bypassed,
    bool useHostBypass = false)
{
    processor.getEqModel().setBypassed(bypassed);
    const int totalSamples = processor.getLatencySamples() * 2 + 512;
    constexpr int hostBlockSize = 128;
    int peakPosition = -1;
    float peakMagnitude = 0.0f;
    juce::MidiBuffer midi;

    for (int position = 0; position < totalSamples; position += hostBlockSize)
    {
        const int numSamples = std::min(hostBlockSize, totalSamples - position);
        juce::AudioBuffer<float> buffer(2, numSamples);
        buffer.clear();
        if (position == 0)
        {
            buffer.setSample(0, 0, 1.0f);
            buffer.setSample(1, 0, 1.0f);
        }
        if (useHostBypass)
            processor.processBlockBypassed(buffer, midi);
        else
            processor.processBlock(buffer, midi);

        for (int i = 0; i < numSamples; ++i)
        {
            const float magnitude = std::abs(buffer.getSample(0, i));
            if (magnitude > peakMagnitude)
            {
                peakMagnitude = magnitude;
                peakPosition = position + i;
            }
        }
    }

    return {peakPosition, peakMagnitude};
}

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

TEST_F(PluginProcessorTest, EqBypassHasSameLatencyAsActiveProcessing)
{
    for (const int irSize : {512, 1024, 2048, 4096, 8192})
    {
        PluginProcessor activeProcessor;
        activeProcessor.setIrSize(irSize);
        activeProcessor.prepareToPlay(kSampleRate, 128);
        PluginProcessor bypassedProcessor;
        bypassedProcessor.setIrSize(irSize);
        bypassedProcessor.prepareToPlay(kSampleRate, 128);

        const auto activeResult = processImpulseAndFindPeak(activeProcessor, false);
        const auto bypassedResult = processImpulseAndFindPeak(bypassedProcessor, true);

        EXPECT_EQ(activeResult.peakPosition, activeProcessor.getLatencySamples())
            << "IR size " << irSize;
        EXPECT_EQ(bypassedResult.peakPosition, bypassedProcessor.getLatencySamples())
            << "IR size " << irSize;
        EXPECT_EQ(activeResult.peakPosition, bypassedResult.peakPosition)
            << "IR size " << irSize;
        EXPECT_EQ(activeProcessor.getLatencySamples(), irSize);
        EXPECT_EQ(bypassedProcessor.getLatencySamples(), irSize);
    }
}

TEST_F(PluginProcessorTest, HostBypassHasReportedLatency)
{
    for (const int irSize : {512, 1024, 2048, 4096, 8192})
    {
        PluginProcessor hostBypassedProcessor;
        hostBypassedProcessor.setIrSize(irSize);
        hostBypassedProcessor.prepareToPlay(kSampleRate, 128);

        const auto bypassedResult =
            processImpulseAndFindPeak(hostBypassedProcessor, false, true);

        EXPECT_EQ(
            bypassedResult.peakPosition,
            hostBypassedProcessor.getLatencySamples())
            << "IR size " << irSize;
        EXPECT_EQ(hostBypassedProcessor.getLatencySamples(), irSize);
    }
}

TEST_F(PluginProcessorTest, OutputGainRemainsActiveDuringBypass)
{
    constexpr float outputGainDb = 6.0f;
    const float expectedGain = juce::Decibels::decibelsToGain(outputGainDb);

    PluginProcessor eqBypassedProcessor;
    eqBypassedProcessor.getOutputGainParam() = outputGainDb;
    eqBypassedProcessor.prepareToPlay(kSampleRate, 128);
    const auto eqBypassedResult =
        processImpulseAndFindPeak(eqBypassedProcessor, true);

    PluginProcessor hostBypassedProcessor;
    hostBypassedProcessor.getOutputGainParam() = outputGainDb;
    hostBypassedProcessor.prepareToPlay(kSampleRate, 128);
    const auto hostBypassedResult =
        processImpulseAndFindPeak(hostBypassedProcessor, false, true);

    EXPECT_NEAR(eqBypassedResult.peakMagnitude, expectedGain, 1.0e-5f);
    EXPECT_NEAR(hostBypassedResult.peakMagnitude, expectedGain, 1.0e-5f);
}

TEST_F(PluginProcessorTest, EqBypassKeepsWetProcessingCurrent)
{
    constexpr int hostBlockSize = 128;
    constexpr int totalSamples = fft_eq::FftEq::kDefaultBlockSize * 8;
    constexpr int bypassStart = fft_eq::FftEq::kDefaultBlockSize * 2;
    constexpr int bypassEnd = fft_eq::FftEq::kDefaultBlockSize * 5;
    constexpr int bypassTransitionSamples = 128;
    PluginProcessor activeProcessor;
    activeProcessor.prepareToPlay(kSampleRate, hostBlockSize);
    PluginProcessor toggledProcessor;
    toggledProcessor.prepareToPlay(kSampleRate, hostBlockSize);

    activeProcessor.getEqModel().setBandGain(17, 9.0f);
    toggledProcessor.getEqModel().setBandGain(17, 9.0f);
    float maxErrorAfterReturn = 0.0f;
    float maxDelta = 0.0f;
    float previousSample = 0.0f;
    juce::MidiBuffer midi;

    for (int position = 0; position < totalSamples; position += hostBlockSize)
    {
        if (position == bypassStart)
            toggledProcessor.getEqModel().setBypassed(true);
        if (position == bypassEnd)
            toggledProcessor.getEqModel().setBypassed(false);

        juce::AudioBuffer<float> activeBuffer(2, hostBlockSize);
        juce::AudioBuffer<float> toggledBuffer(2, hostBlockSize);
        for (int channel = 0; channel < 2; ++channel)
        {
            for (int i = 0; i < hostBlockSize; ++i)
            {
                const float sample = std::sin(
                    2.0f * std::numbers::pi_v<float> * 1000.0f
                    * static_cast<float>(position + i) / static_cast<float>(kSampleRate));
                activeBuffer.setSample(channel, i, sample);
                toggledBuffer.setSample(channel, i, sample);
            }
        }

        activeProcessor.processBlock(activeBuffer, midi);
        toggledProcessor.processBlock(toggledBuffer, midi);
        for (int i = 0; i < hostBlockSize; ++i)
        {
            const float sample = toggledBuffer.getSample(0, i);
            if (position + i > fft_eq::FftEq::kDefaultBlockSize)
                maxDelta = std::max(maxDelta, std::abs(sample - previousSample));
            previousSample = sample;
        }
        if (position >= bypassEnd + bypassTransitionSamples)
        {
            for (int i = 0; i < hostBlockSize; ++i)
            {
                maxErrorAfterReturn = std::max(
                    maxErrorAfterReturn,
                    std::abs(activeBuffer.getSample(0, i) - toggledBuffer.getSample(0, i)));
            }
        }
    }

    EXPECT_LE(maxErrorAfterReturn, 1.0e-5f);
    EXPECT_LE(maxDelta, 0.75f);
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
