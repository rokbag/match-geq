#pragma once

#include "audio_capture/AudioCapture.hpp"
#include "eq_core/EqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"
#include "fft_eq/FftEq.hpp"
#include "file_loader/AudioFileLoader.hpp"
#include "matching_engine/MatchingEngine.hpp"
#include "spectrum_analyzer/SpectrumAnalyzer.hpp"

#include <array>
#include <atomic>
#include <filesystem>
#include <juce_audio_processors/juce_audio_processors.h>
#include <optional>
#include <thread>
#include <vector>

class PluginProcessor : public juce::AudioProcessor, public eq_core::IMatchingController
{
public:
    PluginProcessor();
    ~PluginProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MatchGEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // IMatchingController
    void addReferenceFile(const std::filesystem::path& file) override;
    void clearReferenceFiles() override;
    void toggleLearn() override;
    void clearCapture() override;
    void analyzeReferences() override;
    void applyCorrection() override;
    void setMaxCorrectionDb(float maxDb) override;
    void removeReferenceFile(int index) override;

    void setIrSize(int blockSize);
    int getIrSize() const { return irSize_; }
    float getMaxCorrectionDb() const { return maxCorrectionDb_; }

    // Getters for editor
    eq_core::IEqModel& getEqModel();
    eq_core::IMatchingStatus& getMatchingStatus();
    eq_core::IMatchingController& getMatchingController();
    juce::AudioParameterFloat& getOutputGainParam() { return *outputGainParam_; }

private:
    void analyzeCapture(); // called automatically when LEARN stops

    // --- Matching status ---
    class MatchingStatus : public eq_core::IMatchingStatus
    {
    public:
        State getState() const override { return state_; }
        float getCapturedDurationSeconds() const override { return capturedDuration_; }
        int getReferenceFileCount() const override { return refCount_; }
        std::vector<std::string> getReferenceFileNames() const override { return refFileNames_; }
        std::array<float, eq_core::kNumBands> getLastCorrection() const override { return lastCorrection_; }
        std::array<float, eq_core::kNumBands> getRefSpectrumBands() const override { return refSpectrumBands_; }
        bool hasRefSpectrum() const override { return hasRefSpectrum_; }
        void onStatusChanged(StatusCallback cb) override { callbacks_.push_back(std::move(cb)); }

        void setState(State s);
        void setCapturedDuration(float d) { capturedDuration_ = d; }
        void setRefCount(int c) { refCount_ = c; }
        void setReferenceFileNames(std::vector<std::string> names) { refFileNames_ = std::move(names); }
        void setLastCorrection(const std::array<float, eq_core::kNumBands>& c) { lastCorrection_ = c; }
        void setRefSpectrumBands(const std::array<float, eq_core::kNumBands>& b)
        {
            refSpectrumBands_ = b;
            hasRefSpectrum_ = true;
        }
        void clearRefSpectrum()
        {
            refSpectrumBands_ = {};
            hasRefSpectrum_ = false;
        }

    private:
        State state_ = State::Idle;
        float capturedDuration_ = 0.0f;
        int refCount_ = 0;
        std::vector<std::string> refFileNames_;
        std::array<float, eq_core::kNumBands> lastCorrection_{};
        std::array<float, eq_core::kNumBands> refSpectrumBands_{};
        bool hasRefSpectrum_ = false;
        std::vector<StatusCallback> callbacks_;
    };

    juce::AudioParameterFloat* outputGainParam_ = nullptr;

    // --- Owned components ---
    eq_core::EqModel eqModel_;
    fft_eq::FftEq fftEq_;
    audio_capture::AudioCapture audioCapture_;
    file_loader::AudioFileLoader fileLoader_;
    // Large FFT for offline file analysis — gives ~0.67 Hz/bin at 44100 Hz
    // vs 10.76 Hz/bin with kFftSize=4096, which is needed for accurate low-freq corrections.
    static constexpr int kAnalysisFftSize = 65536;
    spectrum_analyzer::SpectrumAnalyzer spectrumAnalyzer_{kAnalysisFftSize};
    matching_engine::MatchingEngine matchingEngine_;

    MatchingStatus matchingStatus_;
    std::vector<std::filesystem::path> referenceFiles_;
    std::array<float, eq_core::kNumBands> lastCorrection_{};

    std::optional<spectrum_analyzer::SpectrumData> capturedSpectrum_;
    std::optional<spectrum_analyzer::SpectrumData> refSpectrum_;

    int irSize_ = fft_eq::FftEq::kDefaultBlockSize;
    float maxCorrectionDb_ = 6.0f;
    std::vector<float> monoMixBuffer_;
};
