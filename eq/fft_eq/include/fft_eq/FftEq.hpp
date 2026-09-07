#pragma once

#include "eq_core/BandParameters.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <juce_dsp/juce_dsp.h>
#include <memory>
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

    // Thread-safe gain update — callable from any thread.
    // Gains are in dB; picked up by the audio thread at the next OLA block boundary.
    void setGains(std::span<const float, eq_core::kNumBands> gainsDb);

    // Process buffer in-place. Must be called from the audio thread only.
    // Handles any host buffer size via internal accumulation.
    void process(juce::AudioBuffer<float>& buffer);

private:
    bool rebuildFilter();
    void processInternalBlock(int channel);
    void allocateBuffers();

    int fftSize() const { return blockSize_ * 2; }
    int numBins() const { return blockSize_ + 1; }
    int queueSize() const { return blockSize_ * 3; }

    int blockSize_ = kDefaultBlockSize;

    // Gain staging (written from any thread, read on audio thread)
    std::array<std::atomic<float>, eq_core::kNumBands> pendingGains_{};
    std::atomic<std::uint64_t> pendingGainsSequence_{0};
    std::uint64_t appliedGainsSequence_ = 0;

    // Filter magnitude response — built from gains, used to derive H_re_/H_im_ (audio thread only)
    std::vector<float> H_;
    // Complex minimum-phase filter (same magnitude as H_, causal IR) — audio thread only
    std::vector<float> H_re_;
    std::vector<float> H_im_;

    // FFT engine — recreated when blockSize changes
    std::unique_ptr<juce::dsp::FFT> fft_;

    // Per-channel accumulator (input buffering up to blockSize_ samples)
    std::array<std::vector<float>, kMaxChannels> inputAccum_;
    std::array<int, kMaxChannels> accumPos_{};

    // Per-channel OLA overlap buffer
    std::array<std::vector<float>, kMaxChannels> overlap_;

    // Per-channel circular output queue (holds processed output until host drains it)
    std::array<std::vector<float>, kMaxChannels> outputQueue_;
    std::array<int, kMaxChannels> queueReadPos_{};
    std::array<int, kMaxChannels> queueWritePos_{};
    std::array<int, kMaxChannels> queueCount_{};

    // Shared FFT work buffer — size 2*fftSize() as required by JUCE FFT API
    std::vector<float> workBuf_;

    double sampleRate_{44100.0};
};

} // namespace fft_eq
