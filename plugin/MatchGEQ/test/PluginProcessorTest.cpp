#include "PluginProcessor.hpp"
#include "../../../eq/gui/src/panels/EqPanel.hpp"
#include "../../../eq/gui/src/panels/MatchDrawer.hpp"
#include "../../../eq/gui/src/widgets/BandSlider.hpp"
#include "../../../eq/gui/src/widgets/FreqRangeSlider.hpp"
#include "PluginState.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <future>
#include <gtest/gtest.h>
#include <iostream>
#include <juce_audio_formats/juce_audio_formats.h>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <thread>
#include <vector>

#if JUCE_MAC
#include <CoreFoundation/CFRunLoop.h>
#endif

namespace
{

constexpr double kSampleRate = 44100.0;
constexpr int kOfflineBlockSize = 256;
constexpr int kOfflineChannels = 2;
constexpr int kNoisePeriodSamples = static_cast<int>(kSampleRate);

juce::AudioBuffer<float> makePeriodicNoise()
{
    juce::AudioBuffer<float> noise(kOfflineChannels, kNoisePeriodSamples);
    std::mt19937 generator(12345);
    std::uniform_real_distribution<float> amplitude(-0.15f, 0.15f);
    for (int channel = 0; channel < noise.getNumChannels(); ++channel)
    {
        for (int sample = 0; sample < noise.getNumSamples(); ++sample)
        {
            noise.setSample(channel, sample, amplitude(generator));
        }
    }
    return noise;
}

juce::AudioBuffer<float> renderNoise(PluginProcessor& processor, const juce::AudioBuffer<float>& input)
{
    processor.setNonRealtime(true);
    processor.prepareToPlay(kSampleRate, kOfflineBlockSize);

    // Let the filter settle for one period and then capture a full period, aligned to the input.
    const int captureStart = input.getNumSamples() + processor.getLatencySamples();
    const int renderEnd = captureStart + input.getNumSamples();
    juce::AudioBuffer<float> output(input.getNumChannels(), input.getNumSamples());
    juce::AudioBuffer<float> block(input.getNumChannels(), kOfflineBlockSize);
    juce::MidiBuffer midi;

    for (int position = 0; position < renderEnd; position += kOfflineBlockSize)
    {
        for (int channel = 0; channel < block.getNumChannels(); ++channel)
        {
            for (int sample = 0; sample < block.getNumSamples(); ++sample)
            {
                block.setSample(channel, sample, input.getSample(channel, (position + sample) % input.getNumSamples()));
            }
        }

        processor.processBlock(block, midi);

        const int start = std::max(position, captureStart);
        const int end = std::min(position + block.getNumSamples(), renderEnd);
        if (start < end)
        {
            for (int channel = 0; channel < block.getNumChannels(); ++channel)
            {
                output.copyFrom(channel, start - captureStart, block, channel, start - position, end - start);
            }
        }
    }
    return output;
}

double magnitudeAt(const juce::AudioBuffer<float>& audio, int channel, double frequency)
{
    const double radiansPerSample = 2.0 * std::numbers::pi * frequency / kSampleRate;
    double real = 0.0;
    double imaginary = 0.0;
    for (int sample = 0; sample < audio.getNumSamples(); ++sample)
    {
        const double value = audio.getSample(channel, sample);
        real += value * std::cos(radiansPerSample * sample);
        imaginary += value * std::sin(radiansPerSample * sample);
    }
    return std::hypot(real, imaginary) / audio.getNumSamples();
}

juce::TemporaryFile makeTemporaryWav()
{
    const auto tempPath = std::filesystem::temp_directory_path().u8string();
    const juce::File directory(juce::String::fromUTF8(reinterpret_cast<const char*>(tempPath.c_str())));
    const auto filename = "matchgeq-" + juce::Uuid().toString() + ".wav";
    return juce::TemporaryFile(juce::File{}, directory.getChildFile(filename));
}

bool writeTestWav(const juce::File& destination, const juce::AudioBuffer<float>& audio)
{
    juce::TemporaryFile temporary(destination);
    std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
    if (!stream)
    {
        return false;
    }

    juce::WavAudioFormat format;
    auto writer = format.createWriterFor(
        stream,
        juce::AudioFormatWriterOptions{}
            .withSampleRate(kSampleRate)
            .withNumChannels(audio.getNumChannels())
            .withBitsPerSample(24));
    if (!writer || !writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()))
    {
        return false;
    }

    writer.reset();
    return temporary.overwriteTargetFileWithTemporary();
}

void exportTestWav(const char* filename, const juce::AudioBuffer<float>& audio)
{
    const auto wavPath = juce::SystemStats::getEnvironmentVariable("MATCHGEQ_OFFLINE_WAV_DIR", {});
    if (wavPath.isEmpty())
    {
        return;
    }

    const auto directory = juce::File::getCurrentWorkingDirectory().getChildFile(wavPath);
    const auto created = directory.createDirectory();
    ASSERT_TRUE(created.wasOk()) << created.getErrorMessage();
    EXPECT_TRUE(writeTestWav(directory.getChildFile(filename), audio)) << filename;
}

struct ImpulseResult
{
    int peakPosition = -1;
    float peakMagnitude = 0.0f;
};

class ParameterEvents : public juce::AudioProcessorListener
{
public:
    explicit ParameterEvents(juce::AudioProcessor& owner) : processor(owner) { processor.addListener(this); }
    ~ParameterEvents() override { processor.removeListener(this); }
    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override
    {
        gestures.emplace_back(index, true);
    }
    void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override
    {
        gestures.emplace_back(index, false);
    }
    std::vector<std::pair<int, bool>> gestures;

private:
    juce::AudioProcessor& processor;
};

class TestPlayHead : public juce::AudioPlayHead
{
public:
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo position;
        position.setIsPlaying(playing);
        return position;
    }
    bool playing = true;
};

constexpr int kLiveBlockSize = 256;
constexpr int kLiveWarmupBlocks = 80;
constexpr double kLiveToneHz = 1000.0;
constexpr double kLiveToneAmplitude = 0.1;
constexpr double kLiveTonePhaseStep = 2.0 * std::numbers::pi * kLiveToneHz / kSampleRate;

struct LiveEdit
{
    double value;
    int blocks;
    std::optional<double> settledGainDb = std::nullopt;
};

template <typename ApplyEdit>
juce::AudioBuffer<float> renderLiveTone(
    PluginProcessor& processor,
    std::span<const LiveEdit> edits,
    ApplyEdit applyEdit)
{
    processor.setNonRealtime(false);
    processor.setRateAndBufferSizeDetails(kSampleRate, kLiveBlockSize);
    processor.prepareToPlay(kSampleRate, kLiveBlockSize);
    TestPlayHead playHead;
    processor.setPlayHead(&playHead);
    const juce::ScopeGuard clearPlayHead{[&processor] { processor.setPlayHead(nullptr); }};

    int totalBlocks = kLiveWarmupBlocks;
    for (const auto& edit : edits)
    {
        totalBlocks += edit.blocks;
    }
    juce::AudioBuffer<float> output(2, totalBlocks * kLiveBlockSize);
    juce::AudioBuffer<float> block(2, kLiveBlockSize);
    juce::MidiBuffer midi;
    std::barrier editBoundary(2);

    std::jthread audioThread(
        [&]
        {
            using Clock = std::chrono::steady_clock;
            using Seconds = std::chrono::duration<double>;
            int position = 0;
            const auto playBlocks = [&](int count)
            {
                const auto start = Clock::now();
                for (int index = 0; index < count; ++index)
                {
                    const auto elapsed = Seconds(index * kLiveBlockSize / kSampleRate);
                    std::this_thread::sleep_until(start + std::chrono::duration_cast<Clock::duration>(elapsed));
                    for (int sample = 0; sample < kLiveBlockSize; ++sample)
                    {
                        const auto value =
                            static_cast<float>(kLiveToneAmplitude * std::sin(kLiveTonePhaseStep * (position + sample)));
                        block.setSample(0, sample, value);
                        block.setSample(1, sample, -value);
                    }
                    processor.processBlock(block, midi);
                    for (int channel = 0; channel < output.getNumChannels(); ++channel)
                    {
                        output.copyFrom(channel, position, block, channel, 0, kLiveBlockSize);
                    }
                    position += kLiveBlockSize;
                }
                std::this_thread::sleep_until(
                    start + std::chrono::duration_cast<Clock::duration>(Seconds(count * kLiveBlockSize / kSampleRate)));
            };

            playBlocks(kLiveWarmupBlocks);
            for (const auto& edit : edits)
            {
                editBoundary.arrive_and_wait();
                editBoundary.arrive_and_wait();
                playBlocks(edit.blocks);
            }
        });

    for (const auto& edit : edits)
    {
        editBoundary.arrive_and_wait();
        applyEdit(edit.value);
        editBoundary.arrive_and_wait();
    }
    audioThread.join();
    return output;
}

void expectLiveToneGains(const juce::AudioBuffer<float>& output, double initialGainDb, std::span<const LiveEdit> edits)
{
    constexpr int measurementSamples = 2205; // 50 complete cycles at 1 kHz and 44.1 kHz.
    constexpr double toleranceDb = 0.25;
    const double inputRms = kLiveToneAmplitude / std::sqrt(2.0);
    const auto expectGain = [&](int endBlock, double expectedDb)
    {
        const int start = endBlock * kLiveBlockSize - measurementSamples;
        for (int channel = 0; channel < output.getNumChannels(); ++channel)
        {
            const double rms = output.getRMSLevel(channel, start, measurementSamples);
            EXPECT_NEAR(20.0 * std::log10(rms / inputRms), expectedDb, toleranceDb)
                << "Channel " << channel << ", ending at block " << endBlock;
        }
    };

    int endBlock = kLiveWarmupBlocks;
    expectGain(endBlock, initialGainDb);
    for (const auto& edit : edits)
    {
        endBlock += edit.blocks;
        if (edit.settledGainDb)
        {
            expectGain(endBlock, *edit.settledGainDb);
        }
    }
}

void expectLiveToneWithoutClicks(const juce::AudioBuffer<float>& output)
{
    constexpr int firstEditSample = kLiveWarmupBlocks * kLiveBlockSize;
    constexpr double maxRelativeResidual = 0.01; // -40 dB relative to the input tone's peak.
    const double limit = kLiveToneAmplitude * maxRelativeResidual;
    const double coefficient = 2.0 * std::cos(kLiveTonePhaseStep);
    for (int channel = 0; channel < output.getNumChannels(); ++channel)
    {
        const auto* samples = output.getReadPointer(channel);
        double peakResidual = 0.0;
        int peakSample = firstEditSample;
        for (int i = firstEditSample; i < output.getNumSamples(); ++i)
        {
            // A steady sine satisfies this recurrence at any gain and phase. A step does not.
            const double residual = std::abs(samples[i] - coefficient * samples[i - 1] + samples[i - 2]);
            ASSERT_TRUE(std::isfinite(residual)) << "Channel " << channel << ", sample " << i;
            if (residual > peakResidual)
            {
                peakResidual = residual;
                peakSample = i;
            }
        }
        EXPECT_LT(peakResidual, limit) << "Channel " << channel << ", sample " << peakSample;
    }
}

template <class Component>
Component* findComponent(juce::Component& parent)
{
    if (auto* match = dynamic_cast<Component*>(&parent))
    {
        return match;
    }
    for (auto* child : parent.getChildren())
    {
        if (auto* match = findComponent<Component>(*child))
        {
            return match;
        }
    }
    return nullptr;
}

ImpulseResult processImpulseAndFindPeak(PluginProcessor& processor, bool bypassed, bool useHostBypass = false)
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
        {
            processor.processBlockBypassed(buffer, midi);
        }
        else
        {
            processor.processBlock(buffer, midi);
        }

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
        {
            std::fill_n(buffer.getWritePointer(channel), numSamples, channel == 0 ? 0.25f : 0.75f);
        }
        juce::MidiBuffer midi;
        processor->processBlock(buffer, midi);
    }

    bool waitForAnalysis()
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (processor->getMatchingStatus().getState() == eq_core::IMatchingStatus::State::Analyzing)
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return true;
    }

    juce::RangedAudioParameter& parameter(const juce::String& id)
    {
        for (auto* raw : processor->getParameters())
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(raw); ranged && ranged->paramID == id)
            {
                return *ranged;
            }
        }
        throw std::runtime_error("Missing parameter " + id.toStdString());
    }

    void automate(const juce::String& id, float nativeValue)
    {
        auto& target = parameter(id);
        target.setValueNotifyingHost(target.convertTo0to1(nativeValue));
    }

    std::vector<float> renderTone(PluginProcessor& target, int samples = 131072)
    {
        std::vector<float> result;
        result.reserve(samples);
        juce::MidiBuffer midi;
        for (int position = 0; position < samples; position += 256)
        {
            const int count = std::min(256, samples - position);
            juce::AudioBuffer<float> audio(2, count);
            for (int sample = 0; sample < count; ++sample)
            {
                const float value = 0.1f *
                    std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(position + sample) /
                             static_cast<float>(kSampleRate));
                audio.setSample(0, sample, value);
                audio.setSample(1, sample, value);
            }
            target.processBlock(audio, midi);
            result.insert(result.end(), audio.getReadPointer(0), audio.getReadPointer(0) + count);
        }
        return result;
    }

    double tailRms(const std::vector<float>& samples)
    {
        double energy = 0.0;
        const size_t start = samples.size() / 2;
        for (size_t sample = start; sample < samples.size(); ++sample)
        {
            energy += static_cast<double>(samples[sample]) * samples[sample];
        }
        return std::sqrt(energy / static_cast<double>(samples.size() - start));
    }

    void capture(int length, bool silent = false)
    {
        processor->toggleLearn();
        juce::AudioBuffer<float> buffer(2, length);
        for (int i = 0; i < length; ++i)
        {
            const float value = silent
                ? 0.0f
                : 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * 1000.0f * i / static_cast<float>(kSampleRate));
            for (int channel = 0; channel < 2; ++channel)
            {
                buffer.setSample(channel, i, value);
            }
        }
        juce::MidiBuffer midi;
        processor->processBlock(buffer, midi);
        processor->toggleLearn();
    }

    void writeReference(const juce::File& file, int length = 65536, bool silent = false)
    {
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        ASSERT_NE(stream, nullptr);
        auto writer = format.createWriterFor(
            stream,
            juce::AudioFormatWriterOptions{}.withSampleRate(kSampleRate).withNumChannels(1).withBitsPerSample(24));
        ASSERT_NE(writer, nullptr);
        juce::AudioBuffer<float> audio(1, length);
        for (int i = 0; i < length; ++i)
        {
            audio.setSample(
                0,
                i,
                silent ? 0.0f
                       : 0.5f *
                        std::sin(2.0f * std::numbers::pi_v<float> * 4000.0f * i / static_cast<float>(kSampleRate)));
        }
        EXPECT_TRUE(writer->writeFromAudioSampleBuffer(audio, 0, length));
    }

    juce::TextButton* findButton(juce::Component& component, const juce::String& text)
    {
        for (auto* child : component.getChildren())
        {
            if (auto* button = dynamic_cast<juce::TextButton*>(child); button && button->getButtonText() == text)
            {
                return button;
            }
        }
        return nullptr;
    }

    int countReferenceRows(juce::Component& component)
    {
        int rows = 0;
        for (auto* child : component.getChildren())
        {
            if (auto* button = dynamic_cast<juce::TextButton*>(child);
                button && button->getTooltip() == "Remove this file")
            {
                ++rows;
            }
        }
        return rows;
    }

    juce::ScopedJuceInitialiser_GUI guiInitialiser;
    std::unique_ptr<PluginProcessor> processor;
};

TEST_F(PluginProcessorTest, InvalidCaptureCannotProduceMatch)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    for (const int length : {0, 1, 44100, 65535, 65536, 65537})
    {
        capture(length, length >= 65536);
        ASSERT_TRUE(waitForAnalysis());
        EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Error) << length;
        processor->getEqModel().setBandGain(17, 3.0f);
        processor->applyCorrection();
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
    }
}

TEST_F(PluginProcessorTest, ClearRemovesSuggestionButPreservesAppliedGains)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    const auto correction = processor->getMatchingStatus().getLastCorrection();
    ASSERT_TRUE(std::any_of(correction.begin(), correction.end(), [](float gain) { return std::abs(gain) > 0.1f; }));
    processor->applyCorrection();
    std::array<float, 31> appliedGains;
    for (int band = 0; band < 31; ++band)
    {
        appliedGains[band] = processor->getEqModel().getBandGain(band);
    }

    processor->clearCapture();
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), (std::array<float, 31>{}));
    EXPECT_FLOAT_EQ(processor->getMatchingStatus().getCapturedDurationSeconds(), 0.0f);
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_NE(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    processor->applyCorrection();
    for (int band = 0; band < 31; ++band)
    {
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(band), appliedGains[band]);
    }
}

TEST_F(PluginProcessorTest, ReferenceChangesAndRelearnInvalidateSuggestion)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    const auto path = reference.getFile().getFullPathName().toStdString();
    processor->addReferenceFile(path);
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    for (int operation = 0; operation < 4; ++operation)
    {
        ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
        processor->getEqModel().setBandGain(17, 3.0f);
        if (operation == 0)
        {
            processor->addReferenceFile(path);
        }
        if (operation == 1)
        {
            processor->removeReferenceFile(0);
        }
        if (operation == 2)
        {
            processor->clearReferenceFiles();
        }
        if (operation == 3)
        {
            processor->toggleLearn();
        }

        EXPECT_NE(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
        EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), (std::array<float, 31>{}));
        if (operation < 3)
        {
            EXPECT_FALSE(processor->getMatchingStatus().hasRefSpectrum());
        }
        processor->applyCorrection();
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);

        if (operation == 2)
        {
            processor->addReferenceFile(path);
        }
        if (operation < 3)
        {
            processor->analyzeReferences();
            ASSERT_TRUE(waitForAnalysis());
        }
    }
}

TEST_F(PluginProcessorTest, CorrectionLimitInvalidatesAndRecomputesWithoutChangingEq)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    const auto previous = processor->getMatchingStatus().getLastCorrection();
    processor->getEqModel().setBandGain(17, 3.0f);
    processor->setMaxCorrectionDb(12.0f);

    EXPECT_NE(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), (std::array<float, 31>{}));
    processor->applyCorrection();
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    EXPECT_NE(processor->getMatchingStatus().getLastCorrection(), previous);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
}

TEST_F(PluginProcessorTest, ShortAndSilentReferencesAreRejected)
{
    for (const int length : {1, 44100, 65536, 65537})
    {
        const auto reference = makeTemporaryWav();
        writeReference(reference.getFile(), length, length >= 65536);
        processor->clearReferenceFiles();
        processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
        capture(65536);
        ASSERT_TRUE(waitForAnalysis());
        EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Error);
        EXPECT_FALSE(processor->getMatchingStatus().hasRefSpectrum());
    }
}

TEST_F(PluginProcessorTest, ClearDuringReferenceAnalysisCannotRestoreOldTarget)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    processor->analyzeReferences();
    processor->clearCapture();
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Idle);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), (std::array<float, 31>{}));
}

TEST_F(PluginProcessorTest, CapturedAudioRetainsItsSampleRateAfterHostReprepare)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    const auto path = reference.getFile().getFullPathName().toStdString();
    processor->addReferenceFile(path);
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    const auto correction = processor->getMatchingStatus().getLastCorrection();

    processor->prepareToPlay(96000.0, 64);
    processor->clearReferenceFiles();
    processor->addReferenceFile(path);
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), correction);
}

TEST_F(PluginProcessorTest, StateRestoresIrAndLatencyBeforeOrAfterPrepare)
{
    for (const int irSize : {512, 1024, 2048, 4096, 8192})
    {
        processor->setIrSize(irSize);
        processor->getEqModel().setBandGain(17, 5.0f);
        juce::MemoryBlock saved;
        processor->getStateInformation(saved);

        for (const bool prepareFirst : {false, true})
        {
            PluginProcessor restored;
            if (prepareFirst)
            {
                restored.prepareToPlay(kSampleRate, 64);
            }
            restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
            if (!prepareFirst)
            {
                restored.prepareToPlay(kSampleRate, 64);
            }

            EXPECT_EQ(restored.getIrSize(), irSize);
            EXPECT_EQ(restored.getLatencySamples(), irSize);
            EXPECT_FLOAT_EQ(restored.getEqModel().getBandGain(17), 5.0f);
        }
    }
}

TEST_F(PluginProcessorTest, OpeningEditorPreservesGainsOutsideDisplayRange)
{
    processor->getEqModel().setBandGain(17, 9.0f);
    processor->getEqModel().setBandGain(5, -10.0f);

    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());

    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 9.0f);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(5), -10.0f);
}

TEST_F(PluginProcessorTest, EditorReflectsHostAutomationWhileOpenAndAfterReopen)
{
    automate("band0", 10.0f);
    auto editor = std::unique_ptr<juce::AudioProcessorEditor>(processor->createEditor());
    auto* band = findComponent<gui::BandSlider>(*editor);
    ASSERT_NE(band, nullptr);
    EXPECT_FLOAT_EQ(band->getGain(), 10.0f);

    automate("band0", -9.0f);
#if JUCE_MAC
    // JUCE posts editor timers and async updates to the main Core Foundation run loop.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::abs(band->getGain() + 9.0f) > 1.0e-5f && std::chrono::steady_clock::now() < deadline)
    {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, true);
    }
#else
    auto* messages = juce::MessageManager::getInstance();
    juce::Timer::callAfterDelay(350, [messages] { messages->stopDispatchLoop(); });
    messages->runDispatchLoop();
#endif
    EXPECT_NEAR(band->getGain(), -9.0f, 1.0e-5f);

    editor.reset();
    editor.reset(processor->createEditor());
    band = findComponent<gui::BandSlider>(*editor);
    ASSERT_NE(band, nullptr);
    EXPECT_FLOAT_EQ(band->getGain(), -9.0f);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(0), -9.0f);
}

TEST_F(PluginProcessorTest, HostParameterContractHasStableIdsRangesAndDefaults)
{
    ASSERT_EQ(processor->getParameters().size(), 36);
    const auto* output = dynamic_cast<juce::RangedAudioParameter*>(processor->getParameters()[0]);
    ASSERT_NE(output, nullptr);
    EXPECT_EQ(output->paramID, "outputGain");
    for (int index = 0; index < 36; ++index)
    {
        const juce::String id = index == 0
            ? "outputGain"
            : (index <= 31 ? "band" + juce::String(index - 1)
                           : (index == 32 ? "strength"
                                          : (index == 33 ? "freqLowBand" : (index == 34 ? "freqHighBand" : "bypass"))));
        auto& hostParameter = parameter(id);
        EXPECT_EQ(hostParameter.getParameterIndex(), index);
        const auto& range = hostParameter.getNormalisableRange();
        EXPECT_FLOAT_EQ(range.start, index < 32 ? -12.0f : 0.0f);
        EXPECT_FLOAT_EQ(range.end, index < 32 ? 12.0f : ((index == 33 || index == 34) ? 30.0f : 1.0f));
        EXPECT_NEAR(
            hostParameter.convertFrom0to1(hostParameter.getDefaultValue()),
            index == 32 ? 1.0f : (index == 34 ? 30.0f : 0.0f),
            1.0e-5f);
        if (index < 32)
        {
            EXPECT_EQ(hostParameter.getLabel(), "dB");
        }
        if (index > 0 && index < 32)
        {
            EXPECT_TRUE(hostParameter.getName(100).contains("Hz"));
        }
    }
    EXPECT_EQ(parameter("strength").getLabel(), "%");
    EXPECT_EQ(parameter("freqLowBand").getLabel(), "Hz");
    EXPECT_NEAR(parameter("freqLowBand").getText(0.0f, 100).getFloatValue(), 20.0f, 0.1f);
    EXPECT_NEAR(parameter("freqHighBand").getText(1.0f, 100).getFloatValue(), 20000.0f, 0.1f);
    EXPECT_EQ(processor->getBypassParameter(), nullptr);
}

TEST_F(PluginProcessorTest, HostAndModelShareValuesWithoutEditor)
{
    for (int band = 0; band < 31; ++band)
    {
        const float expected = static_cast<float>(band % 25 - 12);
        automate("band" + juce::String(band), expected);
        EXPECT_NEAR(processor->getEqModel().getBandGain(band), expected, 1.0e-5f);
    }
    automate("strength", 0.37f);
    automate("freqLowBand", 7.25f);
    automate("freqHighBand", 25.75f);
    automate("bypass", 1.0f);
    EXPECT_NEAR(processor->getEqModel().getStrength(), 0.37f, 1.0e-6f);
    EXPECT_NEAR(processor->getEqModel().getFreqLow(), 7.25f, 1.0e-6f);
    EXPECT_NEAR(processor->getEqModel().getFreqHigh(), 25.75f, 1.0e-6f);
    EXPECT_TRUE(processor->getEqModel().isBypassed());
    processor->getEqModel().setBandGain(17, 4.5f);
    EXPECT_NEAR(parameter("band17").convertFrom0to1(parameter("band17").getValue()), 4.5f, 1.0e-5f);
}

TEST_F(PluginProcessorTest, OfflineAutomationChangesToneStrengthRangeBypassAndOutput)
{
    processor->setNonRealtime(true);
    const double flat = tailRms(renderTone(*processor));
    automate("band17", 12.0f);
    automate("strength", 0.5f);
    const double matched = tailRms(renderTone(*processor));
    EXPECT_NEAR(matched / flat, juce::Decibels::decibelsToGain(6.0), 0.04);
    automate("strength", 0.0f);
    EXPECT_NEAR(tailRms(renderTone(*processor)) / flat, 1.0, 0.01);
    automate("strength", 1.0f);
    automate("freqLowBand", 25.0f);
    EXPECT_NEAR(tailRms(renderTone(*processor)) / flat, 1.0, 0.01);
    automate("freqLowBand", 0.0f);
    automate("freqHighBand", 8.0f);
    EXPECT_NEAR(tailRms(renderTone(*processor)) / flat, 1.0, 0.01);
    automate("freqHighBand", 30.0f);
    automate("bypass", 1.0f);
    automate("outputGain", -6.0f);
    EXPECT_NEAR(tailRms(renderTone(*processor)) / flat, juce::Decibels::decibelsToGain(-6.0), 0.01);
}

TEST_F(PluginProcessorTest, OfflineAutomationIsDeterministicAcrossInstances)
{
    PluginProcessor other;
    processor->setNonRealtime(true);
    other.setNonRealtime(true);
    other.prepareToPlay(kSampleRate, 64);
    for (float gain : {8.0f, -8.0f, 3.0f})
    {
        automate("band17", gain);
        auto* otherGain = dynamic_cast<juce::RangedAudioParameter*>(other.getParameters()[18]);
        ASSERT_NE(otherGain, nullptr);
        otherGain->setValueNotifyingHost(otherGain->convertTo0to1(gain));
        const auto first = renderTone(*processor, 32768);
        const auto second = renderTone(other, 32768);
        EXPECT_EQ(first, second);
    }
}

TEST_F(PluginProcessorTest, OfflineNoiseFlatPreservesStereoSignal)
{
    const auto input = makePeriodicNoise();

    const auto output = renderNoise(*processor, input);

    constexpr double maxRmsError = 1.0e-5;
    for (int channel = 0; channel < input.getNumChannels(); ++channel)
    {
        double errorEnergy = 0.0;
        for (int sample = 0; sample < input.getNumSamples(); ++sample)
        {
            const double error = output.getSample(channel, sample) - input.getSample(channel, sample);
            errorEnergy += error * error;
        }
        EXPECT_LT(std::sqrt(errorEnergy / input.getNumSamples()), maxRmsError) << "Channel " << channel;
    }
}

TEST_F(PluginProcessorTest, OfflineNoiseMeasuresBoostAndCut)
{
    constexpr float boostDb = 6.0f;
    constexpr float cutDb = -6.0f;
    automate("band17", boostDb);
    automate("band23", cutDb);
    const auto input = makePeriodicNoise();

    const auto output = renderNoise(*processor, input);

    exportTestWav("noise-before.wav", input);
    exportTestWav("noise-after.wav", output);

    constexpr std::array<double, 3> frequenciesHz{250.0, 1000.0, 4000.0};
    constexpr std::array<double, 3> expectedDb{0.0, boostDb, cutDb};
    constexpr double gainToleranceDb = 0.25;
    constexpr double minInputMagnitude = 1.0e-6;
    for (int channel = 0; channel < input.getNumChannels(); ++channel)
    {
        for (size_t bin = 0; bin < frequenciesHz.size(); ++bin)
        {
            const auto frequency = frequenciesHz[bin];
            SCOPED_TRACE("Channel " + std::to_string(channel) + ", " + std::to_string(frequency) + " Hz");
            const double inputMagnitude = magnitudeAt(input, channel, frequency);
            ASSERT_GT(inputMagnitude, minInputMagnitude);
            const double outputMagnitude = magnitudeAt(output, channel, frequency);
            const double gainDb = 20.0 * std::log10(outputMagnitude / inputMagnitude);
            EXPECT_NEAR(gainDb, expectedDb[bin], gainToleranceDb);
        }
    }
}

TEST_F(PluginProcessorTest, RealtimeAutomationReachesAudioWithoutMessageLoop)
{
    automate("band17", 12.0f);
    const double expected = 0.1 / std::sqrt(2.0) * juce::Decibels::decibelsToGain(12.0);
    bool reached = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline)
    {
        const auto audio = renderTone(*processor, 65536);
        if (std::abs(tailRms(audio) - expected) < 0.01)
        {
            reached = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_TRUE(reached);
}

TEST_F(PluginProcessorTest, OutputGainAutomationIsSmoothed)
{
    processor->setNonRealtime(true);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio(2, 8192);
    for (int channel = 0; channel < 2; ++channel)
    {
        std::fill_n(audio.getWritePointer(channel), 8192, 1.0f);
    }
    processor->processBlock(audio, midi);
    automate("outputGain", 12.0f);
    for (int channel = 0; channel < 2; ++channel)
    {
        std::fill_n(audio.getWritePointer(channel), 8192, 1.0f);
    }
    processor->processBlock(audio, midi);
    float previous = 1.0f;
    float maxDelta = 0.0f;
    for (int sample = 0; sample < audio.getNumSamples(); ++sample)
    {
        maxDelta = std::max(maxDelta, std::abs(audio.getSample(0, sample) - previous));
        previous = audio.getSample(0, sample);
    }
    EXPECT_LT(maxDelta, 0.005f);
    EXPECT_NEAR(previous, juce::Decibels::decibelsToGain(12.0f), 1.0e-5f);
}

TEST_F(PluginProcessorTest, StateRoundTripPreservesEveryParameterAndAudio)
{
    processor->setNonRealtime(true);
    for (int band = 0; band < 31; ++band)
    {
        automate("band" + juce::String(band), static_cast<float>(band % 13 - 6));
    }
    automate("strength", 0.73f);
    automate("freqLowBand", 2.5f);
    automate("freqHighBand", 28.25f);
    automate("outputGain", -3.0f);
    for (int size : {512, 1024, 2048, 4096, 8192})
    {
        processor->setIrSize(size);
        processor->prepareToPlay(kSampleRate, 64);
        juce::MemoryBlock saved;
        processor->getStateInformation(saved);
        PluginProcessor restored;
        restored.setNonRealtime(true);
        restored.prepareToPlay(kSampleRate, 64);
        restored.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
        EXPECT_EQ(restored.getLatencySamples(), size);
        for (int index = 0; index < 36; ++index)
        {
            EXPECT_FLOAT_EQ(restored.getParameters()[index]->getValue(), processor->getParameters()[index]->getValue());
        }
        const auto before = renderTone(*processor, 65536);
        const auto after = renderTone(restored, 65536);
        float maxError = 0.0f;
        for (size_t sample = 0; sample < before.size(); ++sample)
        {
            maxError = std::max(maxError, std::abs(before[sample] - after[sample]));
        }
        EXPECT_LE(maxError, 1.0e-5f) << "IR " << size;
    }
}

TEST_F(PluginProcessorTest, LegacyStateMigratesWithoutEditor)
{
    juce::XmlElement xml("MatchGEQ");
    xml.setAttribute("band17", 5.0);
    xml.setAttribute("strength", 0.5);
    xml.setAttribute("freqLowBand", 3.25);
    xml.setAttribute("freqHighBand", 27.5);
    xml.setAttribute("bypass", 1);
    xml.setAttribute("outputGain", -2.0);
    xml.setAttribute("displayRangeDb", 12.0);
    juce::MemoryBlock saved;
    juce::AudioProcessor::copyXmlToBinary(xml, saved);
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    EXPECT_EQ(processor->getIrSize(), 4096);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 5.0f);
    EXPECT_FLOAT_EQ(processor->getEqModel().getStrength(), 0.5f);
    EXPECT_TRUE(processor->getEqModel().isBypassed());
    EXPECT_FLOAT_EQ(processor->getOutputGainParam().get(), -2.0f);
    EXPECT_FLOAT_EQ(processor->getMaxCorrectionDb(), 12.0f);
}

TEST_F(PluginProcessorTest, SavedMatchingCanBeReusedWhenReferenceFilesAreMissing)
{
    juce::MemoryBlock saved;
    std::array<float, 31> correction;
    {
        const auto reference = makeTemporaryWav();
        const auto secondReference = makeTemporaryWav();
        const auto thirdReference = makeTemporaryWav();
        writeReference(reference.getFile());
        processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
        juce::AudioBuffer<float> audio(1, 65536);
        for (const auto* file : {&secondReference, &thirdReference})
        {
            const double frequency = file == &secondReference ? 85.0 : 175.0;
            for (int i = 0; i < audio.getNumSamples(); ++i)
            {
                audio.setSample(0, i, 0.3f * std::sin(2.0 * std::numbers::pi * frequency * i / kSampleRate));
            }
            ASSERT_TRUE(writeTestWav(file->getFile(), audio));
            processor->addReferenceFile(file->getFile().getFullPathName().toStdString());
        }
        capture(65536);
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
        correction = processor->getMatchingStatus().getLastCorrection();
        processor->getStateInformation(saved);
    }
    processor->clearCapture();
    processor->clearReferenceFiles();
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), correction);
    EXPECT_TRUE(processor->getMatchingStatus().hasRefSpectrum());
    EXPECT_EQ(processor->getMatchingStatus().getReferenceFileCount(), 3);
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), correction);
    processor->applyCorrection();
    for (int band = 0; band < 31; ++band)
    {
        EXPECT_NEAR(processor->getEqModel().getBandGain(band), correction[band], 0.051f);
    }
}

TEST_F(PluginProcessorTest, StereoMatchModesKeepSignalWhenChannelsHaveOppositePolarity)
{
    using Mode = eq_core::MatchMode;
    using State = eq_core::IMatchingStatus::State;
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    constexpr int samples = 65536;
    constexpr double phaseStep = 2.0 * std::numbers::pi * 1000.0 / kSampleRate;
    std::array<float, 31> inPhaseCorrection{};
    for (const float polarity : {1.0f, -1.0f})
    {
        processor->setMatchMode(Mode::StereoPower);
        juce::AudioBuffer<float> audio(2, samples);
        for (int sample = 0; sample < samples; ++sample)
        {
            const auto value = static_cast<float>(0.1 * std::sin(phaseStep * sample));
            audio.setSample(0, sample, value);
            audio.setSample(1, sample, polarity * value);
        }
        processor->toggleLearn();
        juce::MidiBuffer midi;
        processor->processBlock(audio, midi);
        processor->toggleLearn();
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
        const auto power = processor->getMatchingStatus().getLastCorrection();
        if (polarity > 0)
        {
            inPhaseCorrection = power;
        }
        else
        {
            EXPECT_EQ(power, inPhaseCorrection);
        }

        processor->setMatchMode(Mode::AverageLR);
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
        EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), power);
    }
}

TEST_F(PluginProcessorTest, SwitchingStereoMatchModeUpdatesSuggestionAndSurvivesRecall)
{
    using Mode = eq_core::MatchMode;
    using State = eq_core::IMatchingStatus::State;
    constexpr int band = 17;
    constexpr int length = 65536;
    const auto stereoSignal = [&](float rightBoost)
    {
        std::mt19937 generator(12345);
        std::uniform_real_distribution<float> noise(-0.05f, 0.05f);
        const auto filterShape = juce::dsp::IIR::Coefficients<float>::makeBandPass(kSampleRate, 1000.0f, 4.0f);
        juce::AudioBuffer<float> audio(2, length);
        for (int channel = 0; channel < 2; ++channel)
        {
            juce::dsp::IIR::Filter<float> filter(filterShape);
            const float boost = channel == 0 ? 2.0f : rightBoost;
            for (int sample = 0; sample < length; ++sample)
            {
                const float value = noise(generator);
                audio.setSample(channel, sample, value + boost * filter.processSample(value));
            }
        }
        return audio;
    };

    juce::MemoryBlock saved;
    std::array<float, 31> power{};
    std::array<float, 31> averaged{};
    {
        const auto reference = makeTemporaryWav();
        ASSERT_TRUE(writeTestWav(reference.getFile(), stereoSignal(4.0f)));
        processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
        auto audio = stereoSignal(0.0f);
        juce::MidiBuffer midi;
        processor->toggleLearn();
        processor->processBlock(audio, midi);
        processor->toggleLearn();
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchMode(), Mode::StereoPower);
        ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
        power = processor->getMatchingStatus().getLastCorrection();

        const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
        auto* drawer = findComponent<gui::MatchDrawer>(*editor);
        ASSERT_NE(drawer, nullptr);
        const auto& children = drawer->getChildren();
        const auto modeSelector = std::find_if(
            children.begin(),
            children.end(),
            [](auto* child)
            {
                const auto* box = dynamic_cast<juce::ComboBox*>(child);
                return box && box->getItemText(0) == "Stereo Power";
            });
        ASSERT_NE(modeSelector, children.end());
        auto* combo = static_cast<juce::ComboBox*>(*modeSelector);
        EXPECT_EQ(combo->getText(), "Stereo Power");
        processor->getEqModel().setBandGain(band, -3.0f);
        const auto capturedDuration = processor->getMatchingStatus().getCapturedDurationSeconds();
        combo->setSelectedItemIndex(1, juce::sendNotificationSync);
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchMode(), Mode::AverageLR);
        ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
        averaged = processor->getMatchingStatus().getLastCorrection();
        // The left channel already matches. The right reaches the +6 dB limit before averaging.
        EXPECT_NEAR(averaged[band], 3.0f, 0.05f);
        EXPECT_GT(power[band], averaged[band] + 1.0f);
        EXPECT_FLOAT_EQ(processor->getMatchingStatus().getCapturedDurationSeconds(), capturedDuration);
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(band), -3.0f);
        processor->applyCorrection();
        EXPECT_NEAR(processor->getEqModel().getBandGain(band), averaged[band], 0.051f);
        processor->getStateInformation(saved);
    }

    processor->clearCapture();
    processor->clearReferenceFiles();
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_EQ(processor->getMatchMode(), Mode::AverageLR);
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), averaged);
    processor->setMatchMode(Mode::StereoPower);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), power);
    EXPECT_NEAR(processor->getEqModel().getBandGain(band), averaged[band], 0.051f);
}

TEST_F(PluginProcessorTest, OlderMonoAnalysisKeepsAppliedGainsAndRequiresNewCaptureToSwitchModes)
{
    using State = eq_core::IMatchingStatus::State;
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    processor->getEqModel().setBandGain(17, 4.5f);

    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_NE(xml, nullptr);
    xml->setAttribute("schemaVersion", 1);
    xml->removeAttribute("matchMode");
    for (const auto* tag : {"CaptureSpectrum", "ReferenceSpectrum"})
    {
        auto* spectrum = xml->getChildByName("Workflow")->getChildByName(tag);
        ASSERT_NE(spectrum, nullptr);
        spectrum->removeAttribute("leftBins");
        spectrum->removeAttribute("rightBins");
    }
    juce::AudioProcessor::copyXmlToBinary(*xml, saved);

    processor->clearCapture();
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    EXPECT_TRUE(processor->needsStereoCapture());
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 4.5f);
    processor->setMatchMode(eq_core::MatchMode::AverageLR);
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), State::Captured);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 4.5f);
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    EXPECT_FALSE(processor->needsStereoCapture());
}

TEST_F(PluginProcessorTest, NormalizationButtonRecalculatesWithoutApplyingAndRestoresSelection)
{
    using Method = eq_core::MatchNormalization;
    using State = eq_core::IMatchingStatus::State;
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    const auto median = processor->getMatchingStatus().getLastCorrection();
    const auto duration = processor->getMatchingStatus().getCapturedDurationSeconds();

    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    auto* drawer = findComponent<gui::MatchDrawer>(*editor);
    ASSERT_NE(drawer, nullptr);
    auto* toggle = findButton(*drawer, "Zero: Median");
    ASSERT_NE(toggle, nullptr);
    processor->getEqModel().setBandGain(17, -3.0f);
    toggle->onClick();
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    ASSERT_EQ(processor->getMatchNormalization(), Method::SpectralRms);
    EXPECT_EQ(toggle->getButtonText(), "Zero: RMS");
    const auto rms = processor->getMatchingStatus().getLastCorrection();
    EXPECT_NE(rms, median);
    EXPECT_FLOAT_EQ(processor->getMatchingStatus().getCapturedDurationSeconds(), duration);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), -3.0f);

    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    toggle->onClick();
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchNormalization(), Method::BandMedian);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), median);

    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    EXPECT_EQ(processor->getMatchNormalization(), Method::SpectralRms);
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), rms);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), -3.0f);

    const auto oldState = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_NE(oldState, nullptr);
    oldState->removeAttribute("normalization");
    juce::AudioProcessor::copyXmlToBinary(*oldState, saved);
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    EXPECT_EQ(processor->getMatchNormalization(), Method::BandMedian);
}

TEST_F(PluginProcessorTest, InvalidStateIsRejectedWithoutPartialChanges)
{
    processor->getEqModel().setBandGain(17, 3.0f);
    const auto originalBand0 = processor->getEqModel().getBandGain(0);
    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    const auto valid = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_NE(valid, nullptr);
    for (const auto& attribute : {"schemaVersion", "irSize", "band17", "strength"})
    {
        juce::XmlElement corrupt(*valid);
        corrupt.setAttribute("band0", 9.0);
        corrupt.setAttribute(attribute, "nan");
        juce::MemoryBlock invalid;
        juce::AudioProcessor::copyXmlToBinary(corrupt, invalid);
        processor->setStateInformation(invalid.getData(), static_cast<int>(invalid.getSize()));
        EXPECT_EQ(processor->getEqModel().getBandGain(0), originalBand0);
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
    }
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()) / 2);
    processor->setStateInformation(nullptr, 100);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
}

TEST_F(PluginProcessorTest, GuiSliderAndCompleteEditsSendBalancedHostGestures)
{
    ParameterEvents events(*processor);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    auto* band = findComponent<gui::BandSlider>(*editor);
    ASSERT_NE(band, nullptr);
    auto* slider = findComponent<juce::Slider>(*band);
    ASSERT_NE(slider, nullptr);
    slider->onDragStart();
    slider->setValue(2.0, juce::sendNotificationSync);
    slider->setValue(3.0, juce::sendNotificationSync);
    slider->onDragEnd();
    const std::vector<std::pair<int, bool>> expected = {{1, true}, {1, false}};
    EXPECT_EQ(events.gestures, expected);
    events.gestures.clear();
    processor->getEqModel().setStrength(0.5f);
    processor->getEqModel().setBypassed(true);
    processor->getEqModel().resetAllBands();
    const std::vector<std::pair<int, bool>> expectedComplete = {
        {32, true}, {32, false}, {35, true}, {35, false}, {1, true}, {1, false}};
    EXPECT_EQ(events.gestures, expectedComplete);
}

TEST_F(PluginProcessorTest, LivePlaybackSliderDragDoesNotClick)
{
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    auto* panel = findComponent<gui::EqPanel>(*editor);
    ASSERT_NE(panel, nullptr);
    constexpr int oneKhzBand = 17;
    auto* band = dynamic_cast<gui::BandSlider*>(panel->getChildComponent(oneKhzBand));
    ASSERT_NE(band, nullptr);
    auto* slider = findComponent<juce::Slider>(*band);
    ASSERT_NE(slider, nullptr);
    constexpr int dragStepBlocks = 3;
    constexpr int holdBlocks = 112;
    constexpr std::array edits{
        LiveEdit{-2.0, dragStepBlocks},
        LiveEdit{-4.0, dragStepBlocks},
        LiveEdit{-6.0, holdBlocks, -6.0},
        LiveEdit{-4.0, dragStepBlocks},
        LiveEdit{-2.0, dragStepBlocks},
        LiveEdit{0.0, dragStepBlocks},
        LiveEdit{2.0, dragStepBlocks},
        LiveEdit{4.0, dragStepBlocks},
        LiveEdit{6.0, holdBlocks, 6.0},
        LiveEdit{4.0, dragStepBlocks},
        LiveEdit{2.0, dragStepBlocks},
        LiveEdit{0.0, holdBlocks, 0.0}};

    size_t editIndex = 0;
    const auto output = renderLiveTone(
        *processor,
        edits,
        [&](double value)
        {
            if (editIndex == 0)
            {
                slider->onDragStart();
            }
            slider->setValue(value, juce::sendNotificationSync);
            if (++editIndex == edits.size())
            {
                slider->onDragEnd();
            }
        });

    exportTestWav("live-slider-drag.wav", output);
    expectLiveToneGains(output, 0.0, edits);
    expectLiveToneWithoutClicks(output);
}

TEST_F(PluginProcessorTest, LivePlaybackRapidEqBypassDoesNotClick)
{
    constexpr double activeGainDb = 6.0;
    automate("band17", static_cast<float>(activeGainDb));
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    auto* bypass = findComponent<juce::ToggleButton>(*editor);
    ASSERT_NE(bypass, nullptr);
    ASSERT_EQ(bypass->getButtonText(), "Bypass");
    constexpr int quickToggleBlocks = 3;
    constexpr int holdBlocks = 16;
    constexpr std::array edits{
        LiveEdit{1.0, holdBlocks, 0.0},
        LiveEdit{0.0, quickToggleBlocks},
        LiveEdit{1.0, quickToggleBlocks},
        LiveEdit{0.0, quickToggleBlocks},
        LiveEdit{1.0, holdBlocks, 0.0},
        LiveEdit{0.0, holdBlocks, activeGainDb}};

    const auto output = renderLiveTone(
        *processor, edits, [&](double value) { bypass->setToggleState(value != 0.0, juce::sendNotificationSync); });

    exportTestWav("live-eq-bypass.wav", output);
    expectLiveToneGains(output, activeGainDb, edits);
    expectLiveToneWithoutClicks(output);
}

TEST_F(PluginProcessorTest, ApplyMatchSendsCompleteGesturesForChangedBands)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ParameterEvents events(*processor);
    processor->applyCorrection();
    ASSERT_FALSE(events.gestures.empty());
    ASSERT_EQ(events.gestures.size() % 2, 0u);
    for (size_t event = 0; event < events.gestures.size(); event += 2)
    {
        EXPECT_TRUE(events.gestures[event].second);
        EXPECT_FALSE(events.gestures[event + 1].second);
        EXPECT_EQ(events.gestures[event].first, events.gestures[event + 1].first);
        EXPECT_GE(events.gestures[event].first, 1);
        EXPECT_LE(events.gestures[event].first, 31);
    }
}

TEST_F(PluginProcessorTest, IrChangeWaitsForStoppedTransportOrPrepare)
{
    TestPlayHead playHead;
    processor->setPlayHead(&playHead);
    processCaptureBlock(2, 64);
    processor->setIrSize(512);
    EXPECT_EQ(processor->getIrSize(), 512);
    EXPECT_EQ(processor->getActiveIrSize(), 4096);
    EXPECT_EQ(processor->getLatencySamples(), 4096);
    playHead.playing = false;
    processCaptureBlock(2, 64);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (processor->getActiveIrSize() != 512 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    EXPECT_EQ(processor->getActiveIrSize(), 512);
    EXPECT_EQ(processor->getLatencySamples(), 512);
    processor->setPlayHead(nullptr);
    processCaptureBlock(2, 64);
    processor->setIrSize(8192);
    EXPECT_EQ(processor->getActiveIrSize(), 512);
    processor->prepareToPlay(kSampleRate, 64);
    EXPECT_EQ(processor->getActiveIrSize(), 8192);
    EXPECT_EQ(processor->getLatencySamples(), 8192);
}

TEST_F(PluginProcessorTest, RestoreInvalidatesAnInFlightAnalysis)
{
    juce::MemoryBlock idleState;
    processor->getEqModel().setBandGain(17, 3.0f);
    processor->getStateInformation(idleState);
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile(), 131072);
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    processor->setStateInformation(idleState.getData(), static_cast<int>(idleState.getSize()));
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getReferenceFileCount(), 0);
    EXPECT_FALSE(processor->getMatchingStatus().hasRefSpectrum());
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), (std::array<float, 31>{}));
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 3.0f);
}

TEST_F(PluginProcessorTest, InvalidSchemaIrAndSpectrumMetadataAreRejected)
{
    const auto reference = makeTemporaryWav();
    writeReference(reference.getFile());
    processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    const auto original = juce::AudioProcessor::getXmlFromBinary(saved.getData(), static_cast<int>(saved.getSize()));
    ASSERT_NE(original, nullptr);
    processor->getEqModel().setBandGain(0, 3.0f);
    for (int corruption = 0; corruption < 10; ++corruption)
    {
        juce::XmlElement invalid(*original);
        auto* captureSpectrum = invalid.getChildByName("Workflow")->getChildByName("CaptureSpectrum");
        ASSERT_NE(captureSpectrum, nullptr);
        if (corruption == 0)
        {
            invalid.setAttribute("schemaVersion", 3);
        }
        if (corruption == 1)
        {
            invalid.setAttribute("irSize", 513);
        }
        if (corruption == 2)
        {
            invalid.setAttribute("band17", "inf");
        }
        if (corruption == 3)
        {
            captureSpectrum->setAttribute("bins", "bad data");
        }
        if (corruption == 4)
        {
            captureSpectrum->setAttribute("fftSize", 4096);
        }
        if (corruption == 5)
        {
            captureSpectrum->setAttribute("sampleRate", 96000);
        }
        if (corruption == 6)
        {
            invalid.removeAttribute("strength");
        }
        if (corruption == 7)
        {
            invalid.setAttribute("matchMode", "unknown");
        }
        if (corruption == 8)
        {
            captureSpectrum->removeAttribute("rightBins");
        }
        if (corruption == 9)
        {
            invalid.setAttribute("normalization", "unknown");
        }
        juce::MemoryBlock binary;
        juce::AudioProcessor::copyXmlToBinary(invalid, binary);
        processor->setStateInformation(binary.getData(), static_cast<int>(binary.getSize()));
        EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(0), 3.0f) << corruption;
    }
}

TEST_F(PluginProcessorTest, AnalyzeUsesValidReferencesAfterShortAndUnreadableFiles)
{
    using State = eq_core::IMatchingStatus::State;
    const auto valid = makeTemporaryWav();
    const auto shortReference = makeTemporaryWav();
    const auto missingReference = makeTemporaryWav();
    writeReference(valid.getFile());
    constexpr int shortReferenceSamples = 59797;
    writeReference(shortReference.getFile(), shortReferenceSamples);
    const auto validPath = valid.getFile().getFullPathName().toStdString();
    processor->addReferenceFile(validPath);
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    const auto expected = processor->getMatchingStatus().getLastCorrection();

    processor->clearReferenceFiles();
    processor->addReferenceFile(missingReference.getFile().getFullPathName().toStdString());
    processor->addReferenceFile(shortReference.getFile().getFullPathName().toStdString());
    processor->addReferenceFile(validPath);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    auto* drawer = findComponent<gui::MatchDrawer>(*editor);
    ASSERT_NE(drawer, nullptr);
    auto* analyze = findButton(*drawer, "Analyze");
    ASSERT_NE(analyze, nullptr);
    analyze->onClick();

    ASSERT_TRUE(waitForAnalysis());
    EXPECT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    EXPECT_TRUE(processor->getMatchingStatus().hasRefSpectrum());
    EXPECT_EQ(processor->getMatchingStatus().getLastCorrection(), expected);
}

TEST_F(PluginProcessorTest, AnalyzeIncludesRecoveredReferenceAfterStateRestore)
{
    using State = eq_core::IMatchingStatus::State;
    const auto valid = makeTemporaryWav();
    const auto missing = makeTemporaryWav();
    writeReference(valid.getFile());
    processor->addReferenceFile(valid.getFile().getFullPathName().toStdString());
    processor->addReferenceFile(missing.getFile().getFullPathName().toStdString());
    capture(65536);
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    const auto partialCurve = processor->getMatchingStatus().getLastCorrection();

    juce::MemoryBlock saved;
    processor->getStateInformation(saved);
    processor = std::make_unique<PluginProcessor>();
    processor->prepareToPlay(kSampleRate, 64);
    processor->setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    juce::AudioBuffer<float> repairedAudio(1, 65536);
    for (int i = 0; i < repairedAudio.getNumSamples(); ++i)
    {
        repairedAudio.setSample(0, i, 0.5f * std::sin(2.0 * std::numbers::pi * 750.0 * i / kSampleRate));
    }
    ASSERT_TRUE(writeTestWav(missing.getFile(), repairedAudio));

    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    const auto restoredCurve = processor->getMatchingStatus().getLastCorrection();
    processor->removeReferenceFile(1);
    processor->addReferenceFile(missing.getFile().getFullPathName().toStdString());
    processor->analyzeReferences();
    ASSERT_TRUE(waitForAnalysis());
    ASSERT_EQ(processor->getMatchingStatus().getState(), State::Ready);
    const auto freshCurve = processor->getMatchingStatus().getLastCorrection();

    ASSERT_NE(partialCurve, freshCurve);
    EXPECT_EQ(restoredCurve, freshCurve);
}

TEST_F(PluginProcessorTest, ReferenceAndLimitChangesPreserveLearningState)
{
    processor->toggleLearn();
    processor->addReferenceFile("one.wav");
    processor->addReferenceFile("two.wav");
    processor->removeReferenceFile(0);
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Learning);
    processor->setMaxCorrectionDb(12.0f);
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Learning);
    processor->analyzeReferences();
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Learning);
    processor->clearReferenceFiles();
    EXPECT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Learning);
}

TEST_F(PluginProcessorTest, DrawerUsesAcceptedReferenceListAfterDropRemoveAndReopen)
{
    auto drawer =
        std::make_unique<gui::MatchDrawer>(processor->getEqModel(), processor->getMatchingStatus(), *processor);
    juce::StringArray files;
    for (int i = 0; i < 7; ++i)
    {
        files.add(
            juce::File::getCurrentWorkingDirectory().getChildFile("ref" + juce::String(i) + ".wav").getFullPathName());
    }
    drawer->filesDropped(files, 0, 0);
    EXPECT_EQ(processor->getMatchingStatus().getReferenceFileCount(), 5);
    EXPECT_EQ(countReferenceRows(*drawer), 5);
    processor->removeReferenceFile(1);
    juce::MessageManager::callAsync(
        [&]()
        {
            EXPECT_EQ(countReferenceRows(*drawer), 4);
            drawer->filesDropped({files[6]}, 0, 0);
            const std::vector<std::string> expected = {"ref0.wav", "ref2.wav", "ref3.wav", "ref4.wav", "ref6.wav"};
            EXPECT_EQ(processor->getMatchingStatus().getReferenceFileNames(), expected);
            drawer.reset();
            drawer =
                std::make_unique<gui::MatchDrawer>(processor->getEqModel(), processor->getMatchingStatus(), *processor);
            EXPECT_EQ(countReferenceRows(*drawer), 5);
            auto* apply = findButton(*drawer, "Apply Match");
            EXPECT_NE(apply, nullptr);
            if (apply)
            {
                EXPECT_FALSE(apply->isEnabled());
            }
            processor->clearReferenceFiles();
            juce::MessageManager::callAsync(
                [&]()
                {
                    EXPECT_EQ(countReferenceRows(*drawer), 0);
                    juce::MessageManager::getInstance()->stopDispatchLoop();
                });
        });
    juce::MessageManager::getInstance()->runDispatchLoop();
}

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
    EXPECT_NE(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Error);
    EXPECT_NEAR(processor->getMatchingStatus().getCapturedDurationSeconds(), expectedDuration, 1.0e-6f);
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

        EXPECT_EQ(activeResult.peakPosition, activeProcessor.getLatencySamples()) << "IR size " << irSize;
        EXPECT_EQ(bypassedResult.peakPosition, bypassedProcessor.getLatencySamples()) << "IR size " << irSize;
        EXPECT_EQ(activeResult.peakPosition, bypassedResult.peakPosition) << "IR size " << irSize;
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

        const auto bypassedResult = processImpulseAndFindPeak(hostBypassedProcessor, false, true);

        EXPECT_EQ(bypassedResult.peakPosition, hostBypassedProcessor.getLatencySamples()) << "IR size " << irSize;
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
    const auto eqBypassedResult = processImpulseAndFindPeak(eqBypassedProcessor, true);

    PluginProcessor hostBypassedProcessor;
    hostBypassedProcessor.getOutputGainParam() = outputGainDb;
    hostBypassedProcessor.prepareToPlay(kSampleRate, 128);
    const auto hostBypassedResult = processImpulseAndFindPeak(hostBypassedProcessor, false, true);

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
        {
            toggledProcessor.getEqModel().setBypassed(true);
        }
        if (position == bypassEnd)
        {
            toggledProcessor.getEqModel().setBypassed(false);
        }

        juce::AudioBuffer<float> activeBuffer(2, hostBlockSize);
        juce::AudioBuffer<float> toggledBuffer(2, hostBlockSize);
        for (int channel = 0; channel < 2; ++channel)
        {
            for (int i = 0; i < hostBlockSize; ++i)
            {
                const float sample = std::sin(
                    2.0f * std::numbers::pi_v<float> * 1000.0f * static_cast<float>(position + i) /
                    static_cast<float>(kSampleRate));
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
            {
                maxDelta = std::max(maxDelta, std::abs(sample - previousSample));
            }
            previousSample = sample;
        }
        if (position >= bypassEnd + bypassTransitionSamples)
        {
            for (int i = 0; i < hostBlockSize; ++i)
            {
                maxErrorAfterReturn = std::max(
                    maxErrorAfterReturn, std::abs(activeBuffer.getSample(0, i) - toggledBuffer.getSample(0, i)));
            }
        }
    }

    EXPECT_LE(maxErrorAfterReturn, 1.0e-5f);
    EXPECT_LE(maxDelta, 0.75f);
}

TEST_F(PluginProcessorTest, ClearRejectsInFlightCaptureAnalysis)
{
    const auto lastState =
        std::make_shared<std::atomic<eq_core::IMatchingStatus::State>>(eq_core::IMatchingStatus::State::Idle);
    const auto subscription = processor->getMatchingStatus().onStatusChanged(
        [lastState](eq_core::IMatchingStatus::State state) { lastState->store(state, std::memory_order_release); });
    processor->toggleLearn();
    processCaptureBlock(2, 65536);
    processor->toggleLearn();

    processor->clearCapture();
    processor.reset();

    EXPECT_EQ(lastState->load(std::memory_order_acquire), eq_core::IMatchingStatus::State::Idle);
}

TEST_F(PluginProcessorTest, DestroyDuringCaptureAnalysisIsSafe)
{
    processor->toggleLearn();
    processCaptureBlock(2, 65536);
    processor->toggleLearn();

    EXPECT_NO_THROW(processor.reset());
}

TEST_F(PluginProcessorTest, ReopeningEditorOneHundredTimesRestoresSubscriptionBaseline)
{
    const auto baseline = processor->getEqModel().subscriberCount();
    EXPECT_EQ(baseline, 4u);
    EXPECT_EQ(processor->getMatchingStatus().subscriberCount(), 0u);
    for (int iteration = 0; iteration < 100; ++iteration)
    {
        SCOPED_TRACE(iteration);
        {
            const std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
            EXPECT_EQ(processor->getEqModel().subscriberCount(), baseline + 7);
            EXPECT_EQ(processor->getMatchingStatus().subscriberCount(), 2u);
        }
        EXPECT_EQ(processor->getEqModel().subscriberCount(), baseline);
        EXPECT_EQ(processor->getMatchingStatus().subscriberCount(), 0u);
        processor->getEqModel().setBandGain(0, iteration % 2 ? 1.0f : 0.0f);
        processor->clearCapture();
    }
}

TEST_F(PluginProcessorTest, StatusDisconnectWaitsForRunningCallbackAndStopsLaterDelivery)
{
    std::promise<void> entered;
    auto started = entered.get_future();
    std::promise<void> release;
    auto mayExit = release.get_future().share();
    std::atomic<int> calls{0};
    auto subscription = processor->getMatchingStatus().onStatusChanged(
        [&](auto)
        {
            ++calls;
            entered.set_value();
            mayExit.wait_for(std::chrono::seconds(5));
        });
    std::jthread publisher([&] { processor->clearCapture(); });
    const auto startResult = started.wait_for(std::chrono::seconds(2));
    EXPECT_EQ(startResult, std::future_status::ready);
    auto disconnected = std::async(std::launch::async, [&] { subscription.disconnect(); });
    EXPECT_EQ(disconnected.wait_for(std::chrono::milliseconds(20)), std::future_status::timeout);
    release.set_value();
    EXPECT_EQ(disconnected.wait_for(std::chrono::seconds(2)), std::future_status::ready);
    disconnected.get();
    publisher.join();
    processor->clearCapture();
    EXPECT_EQ(calls.load(), 1);
    EXPECT_EQ(processor->getMatchingStatus().subscriberCount(), 0u);
}

TEST_F(PluginProcessorTest, RealtimeTimingWithAutomationAndMultipleInstances)
{
    constexpr double rate = 48000.0;
    constexpr int blockSize = 256;
    constexpr int measuredBlocks = 128;
    TestPlayHead playHead;
    for (const int ir : {512, 4096, 8192})
    {
        for (const int instanceCount : {1, 4})
        {
            std::vector<std::unique_ptr<PluginProcessor>> instances;
            for (int index = 0; index < instanceCount; ++index)
            {
                auto instance = std::make_unique<PluginProcessor>();
                instance->setIrSize(ir);
                instance->setRateAndBufferSizeDetails(rate, blockSize);
                instance->prepareToPlay(rate, blockSize);
                instance->setPlayHead(&playHead);
                instances.push_back(std::move(instance));
            }
            juce::AudioBuffer<float> audio(2, blockSize);
            juce::MidiBuffer midi;
            std::vector<double> microseconds;
            microseconds.reserve(measuredBlocks);
            for (int block = 0; block < measuredBlocks; ++block)
            {
                double callbackTotal = 0.0;
                for (auto& instance : instances)
                {
                    if (block % 16 == 0)
                    {
                        auto* gain = dynamic_cast<juce::RangedAudioParameter*>(instance->getParameters()[18]);
                        ASSERT_NE(gain, nullptr);
                        gain->setValueNotifyingHost(gain->convertTo0to1(block % 32 ? 6.0f : -6.0f));
                    }
                    if (block == measuredBlocks / 2)
                    {
                        instance->setIrSize(ir == 512 ? 8192 : 512);
                    }
                    for (int channel = 0; channel < 2; ++channel)
                    {
                        for (int sample = 0; sample < blockSize; ++sample)
                        {
                            audio.setSample(channel, sample, sample % 2 ? 0.1f : -0.1f);
                        }
                    }
                    const auto start = std::chrono::steady_clock::now();
                    instance->processBlock(audio, midi);
                    callbackTotal +=
                        std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
                    EXPECT_TRUE(std::isfinite(audio.getMagnitude(0, blockSize)));
                }
                microseconds.push_back(callbackTotal);
            }
            for (const auto& instance : instances)
            {
                EXPECT_EQ(instance->getActiveIrSize(), ir);
            }
            std::sort(microseconds.begin(), microseconds.end());
            // Informational measurement, not a portable realtime performance guarantee.
            std::cout << "Callback timing: IR=" << ir << " instances=" << instanceCount
                      << " median_us=" << microseconds[measuredBlocks / 2]
                      << " p99_us=" << microseconds[measuredBlocks * 99 / 100] << " max_us=" << microseconds.back()
                      << " deadline_us=" << blockSize * 1.0e6 / rate << '\n';
        }
    }
}

TEST_F(PluginProcessorTest, TailContractTracksPreparedRateAndActiveIr)
{
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        for (const int ir : {512, 1024, 2048, 4096, 8192})
        {
            processor->releaseResources();
            processor->setIrSize(ir);
            processor->prepareToPlay(rate, 64);
            EXPECT_DOUBLE_EQ(processor->getTailLengthSeconds(), (65535.0 + ir) / rate);
            processor->getEqModel().setBypassed(true);
            EXPECT_DOUBLE_EQ(processor->getTailLengthSeconds(), (65535.0 + ir) / rate);
        }
    }
}

TEST_F(PluginProcessorTest, MatchingAudioIgnoresLevelAndOpposesKnownSpectralTilt)
{
    constexpr int sampleCount = 131072;
    std::mt19937 generator(1701);
    std::uniform_real_distribution<float> noise(-0.25f, 0.25f);
    std::vector<float> referenceSamples(sampleCount);
    for (auto& sample : referenceSamples)
    {
        sample = noise(generator);
    }

    for (const int scenario : {0, 1, 2})
    {
        SCOPED_TRACE(scenario == 0 ? "identical audio" : (scenario == 1 ? "level only" : "6 dB shelving tilt"));
        processor->clearCapture();
        processor->clearReferenceFiles();
        const auto reference = makeTemporaryWav();
        {
            juce::WavAudioFormat format;
            std::unique_ptr<juce::OutputStream> stream = reference.getFile().createOutputStream();
            ASSERT_NE(stream, nullptr);
            auto writer = format.createWriterFor(
                stream,
                juce::AudioFormatWriterOptions{}.withSampleRate(kSampleRate).withNumChannels(1).withBitsPerSample(32));
            ASSERT_NE(writer, nullptr);
            const float* channels[] = {referenceSamples.data()};
            EXPECT_TRUE(writer->writeFromFloatArrays(channels, 1, sampleCount));
        }

        processor->addReferenceFile(reference.getFile().getFullPathName().toStdString());
        processor->toggleLearn();
        juce::AudioBuffer<float> captured(2, sampleCount);
        constexpr double cutoffHz = 1200.0;
        const float coefficient = static_cast<float>(1.0 - std::exp(-2.0 * std::numbers::pi * cutoffHz / kSampleRate));
        float filtered = 0.0f;
        for (int sample = 0; sample < sampleCount; ++sample)
        {
            filtered += coefficient * (referenceSamples[sample] - filtered);
            const float input = scenario == 2 ? 0.5f * (filtered + referenceSamples[sample])
                                              : referenceSamples[sample] * (scenario == 1 ? 0.25f : 1.0f);
            captured.setSample(0, sample, input);
            captured.setSample(1, sample, input);
        }
        juce::MidiBuffer midi;
        processor->processBlock(captured, midi);
        processor->toggleLearn();
        ASSERT_TRUE(waitForAnalysis());
        ASSERT_EQ(processor->getMatchingStatus().getState(), eq_core::IMatchingStatus::State::Ready);
        const auto correction = processor->getMatchingStatus().getLastCorrection();
        if (scenario < 2)
        {
            for (int band = 0; band < eq_core::kNumBands; ++band)
            {
                EXPECT_NEAR(correction[band], 0.0f, 0.01f) << "band " << band;
            }
        }
        else
        {
            // A dry/low-pass blend gives a bounded shelf within the 6 dB correction limit.
            EXPECT_LT(correction[11], correction[23] - 1.0f); // 250 Hz vs 4 kHz
        }
    }
}

TEST_F(PluginProcessorTest, RejectsDisabledMainBuses)
{
    auto layout = processor->getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::disabled());
    layout.outputBuses.set(0, juce::AudioChannelSet::disabled());
    EXPECT_FALSE(processor->checkBusesLayoutSupported(layout));
}

TEST_F(PluginProcessorTest, LayoutAndRateReconfigurationPreservesDelayedChannels)
{
    processor->setNonRealtime(true);
    constexpr std::array<int, 8> blockSizes{0, 1, 17, 257, 8193, 31, 0, 4096};
    juce::MidiBuffer midi;
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        for (const int ir : {512, 1024, 2048, 4096, 8192})
        {
            for (const int channels : {1, 2})
            {
                SCOPED_TRACE(::testing::Message() << rate << " Hz, IR " << ir << ", channels " << channels);
                processor->releaseResources();
                auto layout = processor->getBusesLayout();
                const auto channelSet = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
                layout.inputBuses.set(0, channelSet);
                layout.outputBuses.set(0, channelSet);
                ASSERT_TRUE(processor->setBusesLayout(layout));
                processor->setIrSize(ir);
                processor->setRateAndBufferSizeDetails(rate, 64);
                processor->prepareToPlay(rate, 64);
                EXPECT_EQ(processor->getLatencySamples(), ir);

                const auto input = [rate](int channel, int position)
                {
                    return position < 0
                        ? 0.0f
                        : static_cast<float>(
                              0.25 *
                              std::sin(2.0 * std::numbers::pi * (channel == 0 ? 317.0 : 1733.0) * position / rate));
                };
                int position = 0;
                double maxError = 0.0;
                for (const int count : blockSizes)
                {
                    juce::AudioBuffer<float> audio(channels, count);
                    for (int channel = 0; channel < channels; ++channel)
                    {
                        for (int sample = 0; sample < count; ++sample)
                        {
                            audio.setSample(channel, sample, input(channel, position + sample));
                        }
                    }
                    processor->processBlock(audio, midi);
                    for (int channel = 0; channel < channels; ++channel)
                    {
                        for (int sample = 0; sample < count; ++sample)
                        {
                            maxError = std::max(
                                maxError,
                                static_cast<double>(std::abs(
                                    audio.getSample(channel, sample) - input(channel, position + sample - ir))));
                        }
                    }
                    position += count;
                }
                EXPECT_LT(maxError, 1.0e-5);
            }
        }
    }
}

TEST_F(PluginProcessorTest, ReportedTailCoversImpulseAfterLatency)
{
    processor->setNonRealtime(true);
    processor->getEqModel().setBandGain(17, 12.0f);
    processor->prepareToPlay(kSampleRate, 256);
    const int reportedEnd =
        processor->getLatencySamples() + static_cast<int>(std::ceil(processor->getTailLengthSeconds() * kSampleRate));
    constexpr int totalSamples = 8192 + 65536 + 512;
    float residualBeyondReportedTail = 0.0f;
    juce::MidiBuffer midi;
    for (int position = 0; position < totalSamples; position += 256)
    {
        juce::AudioBuffer<float> audio(2, 256);
        audio.clear();
        if (position == 0)
        {
            audio.setSample(0, 0, 1.0f);
        }
        processor->processBlock(audio, midi);
        for (int sample = 0; sample < 256; ++sample)
        {
            if (position + sample > reportedEnd)
            {
                residualBeyondReportedTail = std::max(residualBeyondReportedTail, std::abs(audio.getSample(0, sample)));
            }
        }
    }
    EXPECT_LT(residualBeyondReportedTail, 1.0e-6f);
}

TEST_F(PluginProcessorTest, HostResetClearsPendingAudioAndPreservesParameters)
{
    processor->setNonRealtime(true);
    processor->getEqModel().setBandGain(17, 6.0f);
    processor->prepareToPlay(kSampleRate, 256);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> input(2, 256);
    input.clear();
    input.setSample(0, 0, 1.0f);
    processor->processBlock(input, midi);
    processor->reset();

    float residual = 0.0f;
    for (int block = 0; block < 288; ++block)
    {
        input.clear();
        processor->processBlock(input, midi);
        residual = std::max(residual, input.getMagnitude(0, input.getNumSamples()));
    }
    EXPECT_LT(residual, 1.0e-6f);
    EXPECT_FLOAT_EQ(processor->getEqModel().getBandGain(17), 6.0f);
    EXPECT_EQ(processor->getLatencySamples(), 4096);
}

} // namespace
