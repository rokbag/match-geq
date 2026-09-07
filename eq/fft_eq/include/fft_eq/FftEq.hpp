#pragma once

#include "eq_core/BandParameters.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace fft_eq
{

class FftEq
{
public:
    static constexpr int kDefaultBlockSize = 4096;
    static constexpr int kMaxChannels = 2;

    int latencySamples() const { return blockSize_; }

    FftEq();

    // Change the OLA block size. Must NOT be called concurrently with process().
    // Typical use: call under the host's audio callback lock, then update host latency.
    void setBlockSize(int blockSize);

    // Call from the audio thread before any process() calls.
    void prepare(double sampleRate);

    // Flush all internal state between sessions.
    void reset();

    // Thread-safe control-thread gain update. Filter design happens here, never
    // in process(); the audio thread picks up ready partitions at a block boundary.
    // Do not call from the real-time audio thread.
    void setGains(std::span<const float, eq_core::kNumBands> gainsDb);

    // Process buffer in-place. Must be called from the audio thread only.
    // Handles any host buffer size via internal accumulation.
    void process(juce::AudioBuffer<float>& buffer);

private:
    bool rebuildFilter();
    void buildFilterPartitions(
        std::span<const float, eq_core::kNumBands> gainsDb,
        std::vector<float>& destination);
    void processInternalBlock(int channel, float filterMix);
    void allocateBuffers();

    int fftSize() const { return blockSize_ * 2; }
    int numBins() const { return blockSize_ + 1; }
    int spectrumSize() const { return numBins() * 2; }
    int numPartitions() const { return (kFilterLength + blockSize_ - 1) / blockSize_; }
    int queueSize() const { return blockSize_ * 3; }

    static constexpr int kFilterLength = 65536;
    static constexpr int kFilterTransitionBlocks = 4;

    int blockSize_ = kDefaultBlockSize;

    // Gain staging (written from any thread, read on audio thread)
    std::array<std::atomic<float>, eq_core::kNumBands> pendingGains_{};
    std::atomic<std::uint64_t> pendingGainsSequence_{0};

    // Uniformly partitioned minimum-phase FIR. Its length is independent of
    // latency/partition size so every ISO band remains available in every mode.
    static constexpr int kFilterSlotCount = 3;
    enum FilterSlotState
    {
        kFilterSlotFree,
        kFilterSlotActive,
        kFilterSlotPending,
        kFilterSlotBuilding
    };
    std::array<std::vector<float>, kFilterSlotCount> filterSlots_;
    std::array<std::atomic<int>, kFilterSlotCount> filterSlotStates_{};
    std::vector<float> previousFilterPartitions_;
    std::vector<float> filterImpulse_;
    std::atomic<int> activeFilterSlot_{0};
    std::atomic<int> pendingFilterSlot_{-1};
    int filterTransitionBlock_ = kFilterTransitionBlocks;
    bool hasProcessedBlocks_ = false;
    std::mutex filterBuildMutex_;

    // Convolution FFT is recreated when blockSize changes. Filter design always
    // uses a fixed high-resolution FFT for mode-independent low-frequency behavior.
    std::unique_ptr<juce::dsp::FFT> fft_;
    std::unique_ptr<juce::dsp::FFT> filterDesignFft_;
    std::unique_ptr<juce::dsp::FFT> filterPartitionFft_;

    // Per-channel accumulator (input buffering up to blockSize_ samples)
    std::array<std::vector<float>, kMaxChannels> inputAccum_;
    std::array<int, kMaxChannels> accumPos_{};

    // Per-channel OLA overlap buffer
    std::array<std::vector<float>, kMaxChannels> overlap_;

    // Per-channel circular history of spectra for uniform partitioned convolution.
    std::array<std::vector<float>, kMaxChannels> inputSpectrumHistory_;
    std::array<int, kMaxChannels> spectrumHistoryWritePos_{};

    // Per-channel circular output queue (holds processed output until host drains it)
    std::array<std::vector<float>, kMaxChannels> outputQueue_;
    std::array<int, kMaxChannels> queueReadPos_{};
    std::array<int, kMaxChannels> queueWritePos_{};
    std::array<int, kMaxChannels> queueCount_{};

    // Shared FFT work buffer — size 2*fftSize() as required by JUCE FFT API
    std::vector<float> workBuf_;
    std::vector<float> filterDesignWorkBuf_;
    std::vector<float> filterPartitionWorkBuf_;

    double sampleRate_{44100.0};
};

} // namespace fft_eq
