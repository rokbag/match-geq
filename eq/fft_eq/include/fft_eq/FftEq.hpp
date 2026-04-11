#pragma once

#include "eq_core/BandParameters.hpp"

#include <array>
#include <atomic>
#include <juce_dsp/juce_dsp.h>
#include <span>

namespace fft_eq
{

class FftEq
{
  public:
    static constexpr int kFftSize     = 4096;
    static constexpr int kBlockSize   = 2048;
    static constexpr int kNumBins     = kFftSize / 2 + 1;
    static constexpr int kQueueSize   = kBlockSize * 3;
    static constexpr int kMaxChannels = 2;

    static constexpr int latencySamples() { return kBlockSize; }

    FftEq();

    // Call from the audio thread before any process() calls.
    void prepare(double sampleRate);

    // Flush all internal state between sessions.
    void reset();

    // Thread-safe gain update — callable from any thread.
    // Gains are in dB; picked up by the audio thread at the next OLA block boundary.
    void setGains(std::span<const float, eq_core::kNumBands> gainsDb);

    // Process buffer in-place. Must be called from the audio thread only.
    // Handles any host buffer size via internal accumulation.
    void process(juce::AudioBuffer<float> &buffer);

  private:
    void rebuildFilter();
    void processInternalBlock(int channel);

    // Gain staging (written from any thread, read on audio thread)
    std::array<std::atomic<float>, eq_core::kNumBands> pendingGains_{};
    std::atomic<bool>                                   gainsDirty_{false};

    // Filter response (audio thread only)
    std::array<float, kNumBins> H_{};

    // FFT engine — order=12 because 2^12 = kFftSize (audio thread only)
    juce::dsp::FFT fft_{12};

    // Per-channel accumulator (input buffering up to kBlockSize samples)
    std::array<std::array<float, kBlockSize>, kMaxChannels> inputAccum_{};
    std::array<int, kMaxChannels>                           accumPos_{};

    // Per-channel OLA overlap buffer
    std::array<std::array<float, kBlockSize>, kMaxChannels> overlap_{};

    // Per-channel circular output queue (holds processed output until host drains it)
    std::array<std::array<float, kQueueSize>, kMaxChannels> outputQueue_{};
    std::array<int, kMaxChannels>                           queueReadPos_{};
    std::array<int, kMaxChannels>                           queueWritePos_{};
    std::array<int, kMaxChannels>                           queueCount_{};

    // Shared FFT work buffer — size 2*kFftSize as required by JUCE FFT API
    std::array<float, kFftSize * 2> workBuf_{};

    double sampleRate_{44100.0};
};

} // namespace fft_eq
