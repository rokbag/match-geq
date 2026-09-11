#include "audio_capture/AudioCapture.hpp"

#include <algorithm>
#include <cstring>

namespace audio_capture
{

void AudioCapture::prepare(double sampleRate, int maxDurationSeconds)
{
    stopCapture();
    sampleRate_.store(sampleRate, std::memory_order_release);
    maxSamples_ = static_cast<int>(sampleRate * maxDurationSeconds);
    buffer_.resize(static_cast<size_t>(maxSamples_), 0.0f);
    writePosition_.store(0);
}

void AudioCapture::startCapture()
{
    writePosition_.store(0);
    capturing_.store(true);
}

void AudioCapture::stopCapture()
{
    // The gate and writer count form one admission protocol. Sequential consistency
    // prevents stop and a new writer from both observing the other's old value.
    capturing_.store(false, std::memory_order_seq_cst);

    auto activeWriters = activeWriters_.load(std::memory_order_seq_cst);
    while (activeWriters != 0)
    {
        activeWriters_.wait(activeWriters, std::memory_order_acquire);
        activeWriters = activeWriters_.load(std::memory_order_seq_cst);
    }
}

bool AudioCapture::isCapturing() const
{
    return capturing_.load();
}

void AudioCapture::writeSamples(const float *data, int numSamples)
{
    if (data == nullptr || numSamples <= 0 || !capturing_.load(std::memory_order_acquire))
        return;

    activeWriters_.fetch_add(1, std::memory_order_seq_cst);
    const auto finishWrite = [this]()
    {
        if (activeWriters_.fetch_sub(1, std::memory_order_release) == 1)
            activeWriters_.notify_all();
    };

    if (!capturing_.load(std::memory_order_seq_cst))
    {
        finishWrite();
        return;
    }

    int pos = writePosition_.load();
    int toWrite = std::min(numSamples, maxSamples_ - pos);
    if (toWrite <= 0)
    {
        finishWrite();
        return;
    }

    std::memcpy(buffer_.data() + pos, data, static_cast<size_t>(toWrite) * sizeof(float));
    writePosition_.store(pos + toWrite, std::memory_order_release);
    finishWrite();
}

std::span<const float> AudioCapture::getCapturedAudio() const
{
    return {buffer_.data(), static_cast<size_t>(writePosition_.load())};
}

float AudioCapture::getCapturedDurationSeconds() const
{
    const auto sampleRate = sampleRate_.load(std::memory_order_acquire);
    if (sampleRate <= 0.0)
        return 0.0f;
    return static_cast<float>(writePosition_.load()) / static_cast<float>(sampleRate);
}

double AudioCapture::getSampleRate() const
{
    return sampleRate_.load(std::memory_order_acquire);
}

} // namespace audio_capture
