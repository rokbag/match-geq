#include "fft_eq/FftEq.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>

namespace fft_eq
{

FftEq::FftEq()
{
    H_.fill(1.0f);
    for (auto &a : pendingGains_)
        a.store(0.0f, std::memory_order_relaxed);
}

void FftEq::prepare(double sampleRate)
{
    sampleRate_ = sampleRate;
    reset();
    rebuildFilter();
}

void FftEq::reset()
{
    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        inputAccum_[ch].fill(0.0f);
        accumPos_[ch] = 0;
        overlap_[ch].fill(0.0f);
        outputQueue_[ch].fill(0.0f);
        queueReadPos_[ch]  = 0;
        queueWritePos_[ch] = kBlockSize; // pre-fill kBlockSize zeros for latency
        queueCount_[ch]    = kBlockSize;
    }
    workBuf_.fill(0.0f);
}

void FftEq::setGains(std::span<const float, eq_core::kNumBands> gainsDb)
{
    for (int i = 0; i < eq_core::kNumBands; ++i)
        pendingGains_[i].store(gainsDb[i], std::memory_order_relaxed);
    gainsDirty_.store(true, std::memory_order_release);
}

void FftEq::rebuildFilter()
{
    const float binWidth  = static_cast<float>(sampleRate_) / static_cast<float>(kFftSize);
    const auto &isoFreqs  = eq_core::kIsoFrequencies;

    std::array<float, eq_core::kNumBands> gains;
    for (int i = 0; i < eq_core::kNumBands; ++i)
        gains[i] = pendingGains_[i].load(std::memory_order_relaxed);
    gainsDirty_.store(false, std::memory_order_relaxed);

    for (int k = 0; k < kNumBins; ++k)
    {
        float freq = static_cast<float>(k) * binWidth;

        if (freq < isoFreqs[0] || freq > isoFreqs[30])
        {
            H_[k] = 1.0f; // unity outside ISO range
            continue;
        }

        int lower = 0;
        for (int i = 0; i < 30; ++i)
        {
            if (freq >= isoFreqs[i] && freq <= isoFreqs[i + 1])
            {
                lower = i;
                break;
            }
        }

        float logFreq = std::log(freq);
        float logF1   = std::log(isoFreqs[lower]);
        float logF2   = std::log(isoFreqs[lower + 1]);
        float t       = (logFreq - logF1) / (logF2 - logF1);
        float gainDb  = gains[lower] + t * (gains[lower + 1] - gains[lower]);

        H_[k] = std::pow(10.0f, gainDb / 20.0f);
    }
}

void FftEq::processInternalBlock(int channel)
{
    // Pick up gain changes at OLA block boundary (channel 0 only — both channels share H_)
    if (channel == 0 && gainsDirty_.load(std::memory_order_acquire))
        rebuildFilter();

    // 1. Copy accumulator into work buffer; zero-pad to kFftSize
    std::copy(inputAccum_[channel].begin(), inputAccum_[channel].end(), workBuf_.begin());
    std::fill(workBuf_.begin() + kBlockSize, workBuf_.end(), 0.0f);

    // 2. Forward FFT — output: complex interleaved in workBuf_[0..2*kFftSize-1]
    fft_.performRealOnlyForwardTransform(workBuf_.data());

    // 3. Apply frequency-domain gain H[k] to each complex bin
    for (int k = 0; k < kNumBins; ++k)
    {
        workBuf_[2 * k]     *= H_[k];
        workBuf_[2 * k + 1] *= H_[k];
    }

    // 4. Inverse FFT — real output in workBuf_[0..kFftSize-1]
    fft_.performRealOnlyInverseTransform(workBuf_.data());

    // 5. OLA: output[0..B-1] = IFFT_result[0..B-1] + overlap_[0..B-1]
    for (int i = 0; i < kBlockSize; ++i)
        workBuf_[i] += overlap_[channel][i];

    // 6. Save new overlap from IFFT tail
    std::copy(workBuf_.begin() + kBlockSize,
              workBuf_.begin() + kFftSize,
              overlap_[channel].begin());

    // 7. Enqueue the kBlockSize output samples
    for (int i = 0; i < kBlockSize; ++i)
    {
        outputQueue_[channel][queueWritePos_[channel]] = workBuf_[i];
        queueWritePos_[channel] = (queueWritePos_[channel] + 1) % kQueueSize;
        ++queueCount_[channel];
    }
}

void FftEq::process(juce::AudioBuffer<float> &buffer)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = std::min(buffer.getNumChannels(), kMaxChannels);

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float *data = buffer.getWritePointer(ch);

        // Accumulate input and process complete OLA blocks
        int pos = 0;
        while (pos < numSamples)
        {
            const int space   = kBlockSize - accumPos_[ch];
            const int toCopy  = std::min(space, numSamples - pos);

            std::copy(data + pos, data + pos + toCopy,
                      inputAccum_[ch].data() + accumPos_[ch]);
            accumPos_[ch] += toCopy;
            pos            += toCopy;

            if (accumPos_[ch] == kBlockSize)
            {
                processInternalBlock(ch);
                accumPos_[ch] = 0;
            }
        }

        // Drain output queue to host buffer
        for (int i = 0; i < numSamples; ++i)
        {
            if (queueCount_[ch] > 0)
            {
                data[i] = outputQueue_[ch][queueReadPos_[ch]];
                queueReadPos_[ch] = (queueReadPos_[ch] + 1) % kQueueSize;
                --queueCount_[ch];
            }
            else
            {
                data[i] = 0.0f; // underrun — should not happen in steady state
            }
        }
    }
}

} // namespace fft_eq
