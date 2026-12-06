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
    for (auto& channel : channels_)
    {
        channel.resize(static_cast<size_t>(maxSamples_), 0.0f);
    }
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

void AudioCapture::writeSamples(const float* data, int numSamples)
{
    writeSamples(data, data, numSamples);
}

void AudioCapture::writeSamples(const float* left, const float* right, int numSamples)
{
    if (left == nullptr || right == nullptr || numSamples <= 0 || !capturing_.load(std::memory_order_acquire))
    {
        return;
    }

    activeWriters_.fetch_add(1, std::memory_order_seq_cst);
    const auto finishWrite = [this]()
    {
        if (activeWriters_.fetch_sub(1, std::memory_order_release) == 1)
        {
            activeWriters_.notify_all();
        }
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

    const auto bytes = static_cast<size_t>(toWrite) * sizeof(float);
    std::memcpy(channels_[0].data() + pos, left, bytes);
    std::memcpy(channels_[1].data() + pos, right, bytes);
    writePosition_.store(pos + toWrite, std::memory_order_release);
    finishWrite();
}

std::span<const float> AudioCapture::getCapturedAudio() const
{
    return getCapturedStereo()[0];
}

std::array<std::span<const float>, 2> AudioCapture::getCapturedStereo() const
{
    const auto size = static_cast<size_t>(writePosition_.load());
    return {std::span{channels_[0].data(), size}, std::span{channels_[1].data(), size}};
}

float AudioCapture::getCapturedDurationSeconds() const
{
    const auto sampleRate = sampleRate_.load(std::memory_order_acquire);
    if (sampleRate <= 0.0)
    {
        return 0.0f;
    }
    return static_cast<float>(writePosition_.load()) / static_cast<float>(sampleRate);
}

double AudioCapture::getSampleRate() const
{
    return sampleRate_.load(std::memory_order_acquire);
}

} // namespace audio_capture
