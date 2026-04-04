#pragma once

#include "audio_capture/AudioCapture.hpp"
#include "convolver/Convolver.hpp"
#include "eq_core/EqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"
#include "file_loader/AudioFileLoader.hpp"
#include "ir_engine/IrGenerator.hpp"
#include "matching_engine/MatchingEngine.hpp"
#include "spectrum_analyzer/SpectrumAnalyzer.hpp"

#include <array>
#include <atomic>
#include <filesystem>
#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include <vector>

class PluginProcessor : public juce::AudioProcessor, public eq_core::IMatchingController
{
  public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MatchGEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}
    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    // IMatchingController
    void addReferenceFile(const std::filesystem::path &file) override;
    void clearReferenceFiles() override;
    void toggleLearn() override;
    void clearCapture() override;
    void analyze() override;
    void applyCorrection() override;

    // Getters for editor
    eq_core::IEqModel &getEqModel();
    eq_core::IMatchingStatus &getMatchingStatus();
    eq_core::IMatchingController &getMatchingController();

  private:
    void rebuildIr();

    // --- Matching status ---
    class MatchingStatus : public eq_core::IMatchingStatus
    {
      public:
        State getState() const override { return state_; }
        float getCapturedDurationSeconds() const override { return capturedDuration_; }
        int getReferenceFileCount() const override { return refCount_; }
        void onStatusChanged(StatusCallback cb) override { callback_ = std::move(cb); }

        void setState(State s);
        void setCapturedDuration(float d) { capturedDuration_ = d; }
        void setRefCount(int c) { refCount_ = c; }

      private:
        State state_ = State::Idle;
        float capturedDuration_ = 0.0f;
        int refCount_ = 0;
        StatusCallback callback_;
    };

    // --- Owned components ---
    eq_core::EqModel eqModel_;
    ir_engine::IrGenerator irGenerator_{4096, 44100.0};
    convolver::Convolver convolver_;
    audio_capture::AudioCapture audioCapture_;
    file_loader::AudioFileLoader fileLoader_;
    spectrum_analyzer::SpectrumAnalyzer spectrumAnalyzer_{4096};
    matching_engine::MatchingEngine matchingEngine_;

    MatchingStatus matchingStatus_;
    std::vector<std::filesystem::path> referenceFiles_;
    std::array<float, eq_core::kNumBands> lastCorrection_{};
    int irSize_ = 4096;

    std::atomic<bool> rebuildRunning_{false};
    std::atomic<bool> rebuildNeeded_{false};

    std::vector<float> monoMixBuffer_;
};
