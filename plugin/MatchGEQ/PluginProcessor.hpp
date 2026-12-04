#pragma once

#include "HostParameterModel.hpp"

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
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>
#include <mutex>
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
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MatchGEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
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
    eq_core::MatchMode getMatchMode() const override;
    void setMatchMode(eq_core::MatchMode mode) override;
    eq_core::MatchNormalization getMatchNormalization() const override;
    void setMatchNormalization(eq_core::MatchNormalization method) override;
    bool needsStereoCapture() const override;
    void setMaxCorrectionDb(float maxDb) override;
    void removeReferenceFile(int index) override;

    void setIrSize(int newBlockSize);
    int getIrSize() const { return irSize_.load(std::memory_order_acquire); }
    int getActiveIrSize() const { return activeIrSize_.load(std::memory_order_acquire); }
    float getMaxCorrectionDb() const { return maxCorrectionDb_.load(std::memory_order_acquire); }

    // Getters for editor
    eq_core::IEqModel& getEqModel();
    eq_core::IMatchingStatus& getMatchingStatus();
    eq_core::IMatchingController& getMatchingController();
    juce::AudioParameterFloat& getOutputGainParam() { return eqModel_.outputGain(); }
    void refreshEditorState(); // Message thread only; host automation never calls GUI listeners.

private:
    friend class PluginEditorWrapper;

    void analyzeCapture(); // called automatically when LEARN stops
    void processAudio(juce::AudioBuffer<float>& buffer, bool hostBypassed);
    void prepareDryDelay();
    void synchronizeFilter(); // Caller holds dspControlMutex_; never on the realtime callback.
    void applyIrSize(int size);
    void applyPendingIrSize();
    void runParameterWorker(std::stop_token);

    enum class AnalysisKind
    {
        Capture,
        References
    };

    using CapturedAudio = std::array<std::vector<float>, 2>;
    using StereoSpectrum = spectrum_analyzer::StereoSpectrum;

    struct AnalysisJob
    {
        AnalysisKind kind = AnalysisKind::Capture;
        std::uint64_t revision = 0;
        double sampleRate = 0.0;
        float maxCorrectionDb = 6.0f;
        eq_core::MatchMode matchMode = eq_core::MatchMode::StereoPower;
        eq_core::MatchNormalization normalization = eq_core::MatchNormalization::BandMedian;
        std::shared_ptr<const CapturedAudio> capturedAudio;
        std::vector<std::filesystem::path> referenceFiles;
        std::shared_ptr<const StereoSpectrum> capturedSpectrum;
        std::shared_ptr<const StereoSpectrum> refSpectrum;
    };

    void queueAnalysis(
        AnalysisKind kind,
        std::optional<eq_core::MatchMode> newMode = std::nullopt,
        std::optional<eq_core::MatchNormalization> newNormalization = std::nullopt);
    void runAnalysisWorker(std::stop_token stopToken);
    void processAnalysisJob(AnalysisJob job, std::stop_token stopToken);
    std::array<float, eq_core::kNumBands> computeCorrection(
        const StereoSpectrum& reference,
        const StereoSpectrum& target,
        const AnalysisJob&) const;

    // --- Matching status ---
    class MatchingStatus : public eq_core::IMatchingStatus
    {
    public:
        State getState() const override;
        float getCapturedDurationSeconds() const override;
        int getReferenceFileCount() const override;
        std::vector<std::string> getReferenceFileNames() const override;
        std::array<float, eq_core::kNumBands> getLastCorrection() const override;
        std::array<float, eq_core::kNumBands> getRefSpectrumBands() const override;
        bool hasRefSpectrum() const override;
        eq_core::Subscription onStatusChanged(StatusCallback cb) override;
        std::size_t subscriberCount() const override;

        std::optional<std::array<float, eq_core::kNumBands>> correctionForRevision(std::uint64_t revision) const;

        void beginRevision(std::uint64_t revision, State state);
        bool publishAnalysis(
            std::uint64_t revision,
            State state,
            const std::optional<std::array<float, eq_core::kNumBands>>& correction,
            const std::optional<std::array<float, eq_core::kNumBands>>& refSpectrumBands,
            juce::StringArray referenceWarnings = {});
        juce::StringArray takeReferenceWarnings();
        void setCapturedDuration(float duration);
        void setReferenceFiles(std::vector<std::string> names);
        void clearRefSpectrum();

    private:
        mutable std::mutex mutex_;
        std::uint64_t revision_ = 0;
        State state_ = State::Idle;
        std::atomic<float> capturedDuration_{0.0f};
        std::vector<std::string> refFileNames_;
        juce::StringArray referenceWarnings_;
        std::array<float, eq_core::kNumBands> lastCorrection_{};
        std::array<float, eq_core::kNumBands> refSpectrumBands_{};
        bool hasRefSpectrum_ = false;
        eq_core::CallbackList<void(State)> callbacks_;
    };

    // --- Owned components ---
    matchgeq::HostParameterModel eqModel_;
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
    std::shared_ptr<const CapturedAudio> capturedAudio_;
    double capturedSampleRate_ = 0.0; // Protected by analysisMutex_; belongs to capturedAudio_.
    std::shared_ptr<const StereoSpectrum> capturedSpectrum_;
    std::shared_ptr<const StereoSpectrum> refSpectrum_;
    bool referenceAnalysisIncomplete_ = false;

    std::atomic<int> irSize_{fft_eq::FftEq::kDefaultBlockSize};
    std::atomic<int> activeIrSize_{fft_eq::FftEq::kDefaultBlockSize};
    std::atomic<float> maxCorrectionDb_{6.0f};
    std::atomic<eq_core::MatchMode> matchMode_{eq_core::MatchMode::StereoPower};
    std::atomic<eq_core::MatchNormalization> normalization_{eq_core::MatchNormalization::BandMedian};
    std::atomic<bool> prepared_{false};
    std::atomic<double> dspSampleRate_{44100.0};
    std::atomic<bool> transportKnown_{false};
    std::atomic<bool> transportPlaying_{false};
    juce::SmoothedValue<float> outputGainSmoother_;
    std::mutex dspControlMutex_;
    std::array<float, eq_core::kNumBands> designedGains_{};
    bool hasDesignedGains_ = false;
    std::array<std::vector<float>, fft_eq::FftEq::kMaxChannels> dryDelay_;
    juce::AudioBuffer<float> delayedDryScratch_{fft_eq::FftEq::kMaxChannels, 1};
    int dryDelayWritePos_ = 0;
    float bypassMix_ = 0.0f;

    static constexpr int kBypassTransitionSamples = 128;

    // Thread ownership:
    // - the audio callback owns FftEq's mutable DSP state,
    //   dryDelay_, delayedDryScratch_, dryDelayWritePos_, bypassMix_, and outputGainSmoother_;
    // - dspControlMutex_ serializes filter design, prepare, IR changes, and recall;
    //   realtime processAudio never takes it; offline rendering may design synchronously;
    // - IR reconfiguration takes the callback lock before dspControlMutex_;
    //   parameterWorker_ designs filters and applies deferred IR only when transport is stopped;
    // - host parameters own sound settings; EqModel inside the adapter is only a message-thread
    //   presentation cache, refreshed while an editor exists;
    // - controller/message-thread calls replace immutable analysis inputs;
    // - analysisWorker_ alone uses the analyzer/loader/engine and publishes results;
    // - analysisMutex_ protects the input/result snapshots and job revision;
    // - MatchingStatus protects its presentation snapshot independently.
    mutable std::mutex analysisMutex_;
    std::condition_variable_any analysisCondition_;
    std::optional<AnalysisJob> pendingAnalysis_;
    std::uint64_t nextAnalysisRevision_ = 0;
    std::uint64_t currentAnalysisRevision_ = 0;
    std::jthread analysisWorker_;
    std::jthread parameterWorker_;
    std::array<eq_core::Subscription, 4> controlSubscriptions_;
};
