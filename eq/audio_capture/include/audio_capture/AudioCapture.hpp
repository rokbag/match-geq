#pragma once

#include <atomic>
#include <span>
#include <vector>

namespace audio_capture
{

class AudioCapture
{
  public:
    void prepare(double sampleRate, int maxDurationSeconds = 30);
    void startCapture();
    void stopCapture();
    bool isCapturing() const;

    // Called from processBlock — zero allocations, just memcpy
    void writeSamples(const float *data, int numSamples);

    // After stopCapture — returns captured buffer for offline analysis
    std::span<const float> getCapturedAudio() const;
    float getCapturedDurationSeconds() const;
    double getSampleRate() const;

  private:
    std::vector<float> buffer_;
    std::atomic<int> writePosition_{0};
    std::atomic<bool> capturing_{false};
    std::atomic<int> activeWriters_{0};
    std::atomic<double> sampleRate_{0.0};
    int maxSamples_ = 0;
};

} // namespace audio_capture
