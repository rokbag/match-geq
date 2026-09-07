#include "fft_eq/FftEq.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>

namespace fft_eq
{

static int fftOrderForBlockSize(int blockSize)
{
    // fftSize = 2 * blockSize = 2^order
    int order = 0;
    int n = 2 * blockSize;
    while (n > 1)
    {
        n >>= 1;
        ++order;
    }
    return order;
}

FftEq::FftEq()
{
    for (auto& a : pendingGains_)
        a.store(0.0f, std::memory_order_relaxed);
    fft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    allocateBuffers();
}

void FftEq::setBlockSize(int blockSize)
{
    blockSize_ = blockSize;
    fft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    allocateBuffers();
    reset();
    if (sampleRate_ > 0.0) rebuildFilter();
}

void FftEq::allocateBuffers()
{
    H_.assign(numBins(), 1.0f);
    H_re_.assign(numBins(), 1.0f);
    H_im_.assign(numBins(), 0.0f);
    workBuf_.assign(static_cast<size_t>(fftSize()) * 2, 0.0f);
    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        inputAccum_[ch].assign(blockSize_, 0.0f);
        overlap_[ch].assign(blockSize_, 0.0f);
        outputQueue_[ch].assign(queueSize(), 0.0f);
    }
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
        std::fill(inputAccum_[ch].begin(), inputAccum_[ch].end(), 0.0f);
        accumPos_[ch] = 0;
        std::fill(overlap_[ch].begin(), overlap_[ch].end(), 0.0f);
        std::fill(outputQueue_[ch].begin(), outputQueue_[ch].end(), 0.0f);
        queueReadPos_[ch] = 0;
        queueWritePos_[ch] = blockSize_; // pre-fill blockSize_ zeros for latency
        queueCount_[ch] = blockSize_;
    }
    std::fill(workBuf_.begin(), workBuf_.end(), 0.0f);
}

void FftEq::setGains(std::span<const float, eq_core::kNumBands> gainsDb)
{
    auto sequence = pendingGainsSequence_.load(std::memory_order_relaxed);
    for (;;)
    {
        while ((sequence & 1U) != 0U)
            sequence = pendingGainsSequence_.load(std::memory_order_relaxed);

        if (pendingGainsSequence_.compare_exchange_weak(
                sequence, sequence + 1, std::memory_order_acquire, std::memory_order_relaxed))
            break;
    }

    for (int i = 0; i < eq_core::kNumBands; ++i)
        pendingGains_[i].store(gainsDb[i], std::memory_order_relaxed);
    pendingGainsSequence_.store(sequence + 2, std::memory_order_release);
}

bool FftEq::rebuildFilter()
{
    const auto sequenceBefore = pendingGainsSequence_.load(std::memory_order_acquire);
    if ((sequenceBefore & 1U) != 0U)
        return false;

    std::array<float, eq_core::kNumBands> gains;
    for (int i = 0; i < eq_core::kNumBands; ++i)
        gains[i] = pendingGains_[i].load(std::memory_order_relaxed);

    const auto sequenceAfter = pendingGainsSequence_.load(std::memory_order_acquire);
    if (sequenceBefore != sequenceAfter)
        return false;

    const float binWidth = static_cast<float>(sampleRate_) / static_cast<float>(fftSize());
    const auto& isoFreqs = eq_core::kIsoFrequencies;

    const int nb = numBins();
    for (int k = 0; k < nb; ++k)
    {
        float freq = static_cast<float>(k) * binWidth;

        if (freq < isoFreqs[0] || freq > isoFreqs[30])
        {
            H_[k] = 1.0f;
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
        float logF1 = std::log(isoFreqs[lower]);
        float logF2 = std::log(isoFreqs[lower + 1]);
        float t = (logFreq - logF1) / (logF2 - logF1);
        float gainDb = gains[lower] + t * (gains[lower + 1] - gains[lower]);

        H_[k] = std::pow(10.0f, gainDb / 20.0f);
    }

    // Convert zero-phase H_ to minimum-phase via complex cepstrum so the IR is causal.
    // Zero-phase (real) H causes OLA aliasing because its symmetric IR has a large anti-causal
    // half that wraps around in the circular convolution and corrupts block boundaries.
    //
    // Algorithm:
    //   1. c[n] = IFFT(log|H[k]|)              — real cepstrum (JUCE IFFT fills conjugate)
    //   2. c_causal = causal window: keep c[0..N/2], zero c[N/2+1..N-1]
    //   3. C_min[k] = FFT(c_causal)             — complex: Re=log-mag, Im=min-phase
    //   4. H_min[k] = exp(C_min[k])             — complex minimum-phase filter

    const int N = fftSize();
    // nb already declared above

    // Step 1: write log|H| as complex interleaved input for IFFT
    // performRealOnlyInverseTransform reads only the first (N/2+1) complex numbers [0..N/2]
    // and fills conjugate symmetry internally.
    for (int k = 0; k < nb; ++k)
    {
        workBuf_[2 * k]     = std::log(H_[k]); // Re = log magnitude
        workBuf_[2 * k + 1] = 0.0f;            // Im = 0 (real spectrum)
    }

    // Step 2: IFFT → real cepstrum c[n] in workBuf_[0..N-1]
    fft_->performRealOnlyInverseTransform(workBuf_.data());

    // Step 3: causal windowing — double c[1..N/2-1], leave c[0] and c[N/2], zero the rest
    for (int n = 1; n < N / 2; ++n)
        workBuf_[n] *= 2.0f;
    std::fill(workBuf_.begin() + N / 2 + 1, workBuf_.begin() + N, 0.0f);
    std::fill(workBuf_.begin() + N, workBuf_.end(), 0.0f); // clear scratch space

    // Step 4: forward FFT of causal cepstrum
    fft_->performRealOnlyForwardTransform(workBuf_.data());

    // Step 5: H_min[k] = exp(Re[k] + j*Im[k])
    for (int k = 0; k < nb; ++k)
    {
        const float logMag = workBuf_[2 * k];
        const float phase  = workBuf_[2 * k + 1];
        const float mag    = std::exp(logMag);
        H_re_[k] = mag * std::cos(phase);
        H_im_[k] = mag * std::sin(phase);
    }

    appliedGainsSequence_ = sequenceAfter;
    return true;
}

void FftEq::processInternalBlock(int channel)
{
    // Pick up gain changes at OLA block boundary (channel 0 only — both channels share H_)
    if (channel == 0
        && pendingGainsSequence_.load(std::memory_order_acquire) != appliedGainsSequence_)
        rebuildFilter();

    const int bs = blockSize_;
    const int fs = fftSize();
    const int nb = numBins();
    const int qs = queueSize();

    // 1. Copy accumulator into work buffer; zero-pad to fftSize
    std::copy(inputAccum_[channel].begin(), inputAccum_[channel].end(), workBuf_.begin());
    std::fill(workBuf_.begin() + bs, workBuf_.begin() + fs, 0.0f);

    // 2. Forward FFT — output: complex interleaved in workBuf_[0..2*fftSize-1]
    fft_->performRealOnlyForwardTransform(workBuf_.data());

    // 3. Apply minimum-phase filter H_min[k] to each complex bin
    for (int k = 0; k < nb; ++k)
    {
        const float re = workBuf_[2 * k];
        const float im = workBuf_[2 * k + 1];
        workBuf_[2 * k]     = re * H_re_[k] - im * H_im_[k];
        workBuf_[2 * k + 1] = re * H_im_[k] + im * H_re_[k];
    }

    // 4. Inverse FFT — real output in workBuf_[0..fftSize-1]
    fft_->performRealOnlyInverseTransform(workBuf_.data());

    // 5. OLA: output[0..bs-1] = IFFT_result[0..bs-1] + overlap_[0..bs-1]
    for (int i = 0; i < bs; ++i)
        workBuf_[i] += overlap_[channel][i];

    // 6. Save new overlap from IFFT tail
    std::copy(workBuf_.begin() + bs, workBuf_.begin() + fs, overlap_[channel].begin());

    // 7. Enqueue the bs output samples
    for (int i = 0; i < bs; ++i)
    {
        outputQueue_[channel][queueWritePos_[channel]] = workBuf_[i];
        queueWritePos_[channel] = (queueWritePos_[channel] + 1) % qs;
        ++queueCount_[channel];
    }
}

void FftEq::process(juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = std::min(buffer.getNumChannels(), kMaxChannels);
    const int bs = blockSize_;
    const int qs = queueSize();

    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* data = buffer.getWritePointer(ch);

        // Accumulate input and process complete OLA blocks
        int pos = 0;
        while (pos < numSamples)
        {
            const int space = bs - accumPos_[ch];
            const int toCopy = std::min(space, numSamples - pos);

            std::copy(data + pos, data + pos + toCopy, inputAccum_[ch].data() + accumPos_[ch]);
            for (int i = 0; i < toCopy; ++i)
            {
                jassert(queueCount_[ch] > 0);
                data[pos + i] = outputQueue_[ch][queueReadPos_[ch]];
                queueReadPos_[ch] = (queueReadPos_[ch] + 1) % qs;
                --queueCount_[ch];
            }
            accumPos_[ch] += toCopy;
            pos += toCopy;

            if (accumPos_[ch] == bs)
            {
                jassert(queueCount_[ch] + bs <= qs);
                processInternalBlock(ch);
                accumPos_[ch] = 0;
            }
        }

    }
}

} // namespace fft_eq
