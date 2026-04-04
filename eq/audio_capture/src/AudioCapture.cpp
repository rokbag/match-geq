#include "audio_capture/AudioCapture.hpp"

#include <algorithm>
#include <cstring>

namespace audio_capture
{

void AudioCapture::prepare(double sampleRate, int maxDurationSeconds)
{
    sampleRate_ = sampleRate;
    maxSamples_ = static_cast<int>(sampleRate * maxDurationSeconds);
    buffer_.resize(static_cast<size_t>(maxSamples_), 0.0f);
    writePosition_.store(0);
    capturing_.store(false);
}

void AudioCapture::startCapture()
{
    writePosition_.store(0);
    capturing_.store(true);
}

void AudioCapture::stopCapture()
{
    capturing_.store(false);
}

bool AudioCapture::isCapturing() const
{
    return capturing_.load();
}

void AudioCapture::writeSamples(const float *data, int numSamples)
{
    if (!capturing_.load())
        return;

    int pos = writePosition_.load();
    int toWrite = std::min(numSamples, maxSamples_ - pos);
    if (toWrite <= 0)
        return;

    std::memcpy(buffer_.data() + pos, data, static_cast<size_t>(toWrite) * sizeof(float));
    writePosition_.store(pos + toWrite);
}

std::span<const float> AudioCapture::getCapturedAudio() const
{
    return {buffer_.data(), static_cast<size_t>(writePosition_.load())};
}

float AudioCapture::getCapturedDurationSeconds() const
{
    return static_cast<float>(writePosition_.load()) / static_cast<float>(sampleRate_);
}

double AudioCapture::getSampleRate() const
{
    return sampleRate_;
}

} // namespace audio_capture
