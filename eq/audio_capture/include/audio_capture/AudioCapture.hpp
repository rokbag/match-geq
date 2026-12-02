#pragma once

#include <array>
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
    void writeSamples(const float* left, const float* right, int numSamples);

    // After stopCapture — returns captured buffer for offline analysis
    std::span<const float> getCapturedAudio() const;
    std::array<std::span<const float>, 2> getCapturedStereo() const;
    float getCapturedDurationSeconds() const;
    double getSampleRate() const;

  private:
      std::array<std::vector<float>, 2> channels_;
      std::atomic<int> writePosition_{0};
      std::atomic<bool> capturing_{false};
      std::atomic<int> activeWriters_{0};
      std::atomic<double> sampleRate_{0.0};
      int maxSamples_ = 0;
};

} // namespace audio_capture
