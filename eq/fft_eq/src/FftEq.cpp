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

static int fftOrderForSize(int fftSize)
{
    int order = 0;
    while (fftSize > 1)
    {
        fftSize >>= 1;
        ++order;
    }
    return order;
}

FftEq::FftEq()
{
    for (auto& a : pendingGains_)
        a.store(0.0f, std::memory_order_relaxed);
    fft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    filterDesignFft_ = std::make_unique<juce::dsp::FFT>(fftOrderForSize(kFilterLength));
    filterPartitionFft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    allocateBuffers();
}

void FftEq::setBlockSize(int blockSize)
{
    const std::scoped_lock lock(filterBuildMutex_);
    blockSize_ = blockSize;
    fft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    filterPartitionFft_ = std::make_unique<juce::dsp::FFT>(fftOrderForBlockSize(blockSize_));
    allocateBuffers();
    reset();
    if (sampleRate_ > 0.0) rebuildFilter();
}

void FftEq::allocateBuffers()
{
    workBuf_.assign(static_cast<size_t>(fftSize()) * 2, 0.0f);
    filterDesignWorkBuf_.assign(static_cast<size_t>(kFilterLength) * 2, 0.0f);
    filterPartitionWorkBuf_.assign(static_cast<size_t>(fftSize()) * 2, 0.0f);
    filterImpulse_.assign(kFilterLength, 0.0f);

    const auto partitionDataSize =
        static_cast<size_t>(numPartitions()) * static_cast<size_t>(spectrumSize());
    for (auto& slot : filterSlots_)
        slot.assign(partitionDataSize, 0.0f);
    previousFilterPartitions_.assign(partitionDataSize, 0.0f);
    activeFilterSlot_.store(0, std::memory_order_relaxed);
    pendingFilterSlot_.store(-1, std::memory_order_relaxed);
    for (int slot = 0; slot < kFilterSlotCount; ++slot)
    {
        filterSlotStates_[slot].store(
            slot == 0 ? kFilterSlotActive : kFilterSlotFree,
            std::memory_order_relaxed);
    }
    filterTransitionBlock_ = kFilterTransitionBlocks;

    for (int ch = 0; ch < kMaxChannels; ++ch)
    {
        inputAccum_[ch].assign(blockSize_, 0.0f);
        overlap_[ch].assign(blockSize_, 0.0f);
        inputSpectrumHistory_[ch].assign(partitionDataSize, 0.0f);
        outputQueue_[ch].assign(queueSize(), 0.0f);
    }
}

void FftEq::prepare(double sampleRate)
{
    const std::scoped_lock lock(filterBuildMutex_);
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
        std::fill(inputSpectrumHistory_[ch].begin(), inputSpectrumHistory_[ch].end(), 0.0f);
        spectrumHistoryWritePos_[ch] = 0;
        std::fill(outputQueue_[ch].begin(), outputQueue_[ch].end(), 0.0f);
        queueReadPos_[ch] = 0;
        queueWritePos_[ch] = blockSize_; // pre-fill blockSize_ zeros for latency
        queueCount_[ch] = blockSize_;
    }
    std::fill(workBuf_.begin(), workBuf_.end(), 0.0f);
    hasProcessedBlocks_ = false;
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
    const auto publishedSequence = sequence + 2;
    pendingGainsSequence_.store(publishedSequence, std::memory_order_release);

    const std::scoped_lock lock(filterBuildMutex_);
    if (pendingGainsSequence_.load(std::memory_order_acquire) != publishedSequence)
        return;

    int buildSlot = -1;
    for (int slot = 0; slot < kFilterSlotCount; ++slot)
    {
        int expectedState = kFilterSlotFree;
        if (filterSlotStates_[slot].compare_exchange_strong(
                expectedState,
                kFilterSlotBuilding,
                std::memory_order_acq_rel,
                std::memory_order_acquire))
        {
            buildSlot = slot;
            break;
        }
    }
    jassert(buildSlot >= 0);
    if (buildSlot < 0)
        return;

    buildFilterPartitions(gainsDb, filterSlots_[buildSlot]);
    if (pendingGainsSequence_.load(std::memory_order_acquire) != publishedSequence)
    {
        filterSlotStates_[buildSlot].store(kFilterSlotFree, std::memory_order_release);
        return;
    }

    filterSlotStates_[buildSlot].store(kFilterSlotPending, std::memory_order_release);
    const int replacedPendingSlot =
        pendingFilterSlot_.exchange(buildSlot, std::memory_order_acq_rel);
    if (replacedPendingSlot >= 0)
    {
        filterSlotStates_[replacedPendingSlot].store(
            kFilterSlotFree,
            std::memory_order_release);
    }
}

bool FftEq::rebuildFilter()
{
    std::array<float, eq_core::kNumBands> gains;
    for (;;)
    {
        const auto sequenceBefore = pendingGainsSequence_.load(std::memory_order_acquire);
        if ((sequenceBefore & 1U) != 0U)
            continue;

        for (int i = 0; i < eq_core::kNumBands; ++i)
            gains[i] = pendingGains_[i].load(std::memory_order_relaxed);

        if (sequenceBefore == pendingGainsSequence_.load(std::memory_order_acquire))
            break;
    }

    buildFilterPartitions(gains, filterSlots_[0]);
    previousFilterPartitions_ = filterSlots_[0];
    activeFilterSlot_.store(0, std::memory_order_release);
    pendingFilterSlot_.store(-1, std::memory_order_release);
    for (int slot = 0; slot < kFilterSlotCount; ++slot)
    {
        filterSlotStates_[slot].store(
            slot == 0 ? kFilterSlotActive : kFilterSlotFree,
            std::memory_order_release);
    }
    filterTransitionBlock_ = kFilterTransitionBlocks;
    return true;
}

void FftEq::buildFilterPartitions(
    std::span<const float, eq_core::kNumBands> gainsDb,
    std::vector<float>& destination)
{
    std::fill(filterDesignWorkBuf_.begin(), filterDesignWorkBuf_.end(), 0.0f);
    const auto& isoFrequencies = eq_core::kIsoFrequencies;
    const int designBins = kFilterLength / 2 + 1;
    const float binWidth = static_cast<float>(sampleRate_) / static_cast<float>(kFilterLength);

    for (int bin = 0; bin < designBins; ++bin)
    {
        const float frequency = static_cast<float>(bin) * binWidth;
        float gainDb = gainsDb.front();
        if (frequency >= isoFrequencies.back())
        {
            gainDb = gainsDb.back();
        }
        else if (frequency > isoFrequencies.front())
        {
            const auto upper = std::upper_bound(
                isoFrequencies.begin(), isoFrequencies.end(), frequency);
            const auto upperIndex = static_cast<int>(std::distance(isoFrequencies.begin(), upper));
            const int lowerIndex = upperIndex - 1;
            const float logFrequency = std::log(frequency);
            const float logLower = std::log(isoFrequencies[lowerIndex]);
            const float logUpper = std::log(isoFrequencies[upperIndex]);
            const float interpolation = (logFrequency - logLower) / (logUpper - logLower);
            gainDb = gainsDb[lowerIndex]
                   + interpolation * (gainsDb[upperIndex] - gainsDb[lowerIndex]);
        }

        filterDesignWorkBuf_[2 * bin] =
            std::log(std::pow(10.0f, gainDb / 20.0f));
    }

    filterDesignFft_->performRealOnlyInverseTransform(filterDesignWorkBuf_.data());
    for (int sample = 1; sample < kFilterLength / 2; ++sample)
        filterDesignWorkBuf_[sample] *= 2.0f;
    std::fill(
        filterDesignWorkBuf_.begin() + kFilterLength / 2 + 1,
        filterDesignWorkBuf_.end(),
        0.0f);
    filterDesignFft_->performRealOnlyForwardTransform(filterDesignWorkBuf_.data());

    for (int bin = 0; bin < designBins; ++bin)
    {
        const float logMagnitude = filterDesignWorkBuf_[2 * bin];
        const float phase = filterDesignWorkBuf_[2 * bin + 1];
        const float magnitude = std::exp(logMagnitude);
        filterDesignWorkBuf_[2 * bin] = magnitude * std::cos(phase);
        filterDesignWorkBuf_[2 * bin + 1] = magnitude * std::sin(phase);
    }
    filterDesignFft_->performRealOnlyInverseTransform(filterDesignWorkBuf_.data());
    std::copy_n(filterDesignWorkBuf_.begin(), kFilterLength, filterImpulse_.begin());

    std::fill(destination.begin(), destination.end(), 0.0f);
    for (int partition = 0; partition < numPartitions(); ++partition)
    {
        std::fill(filterPartitionWorkBuf_.begin(), filterPartitionWorkBuf_.end(), 0.0f);
        const int impulseOffset = partition * blockSize_;
        const int samplesInPartition = std::min(blockSize_, kFilterLength - impulseOffset);
        std::copy_n(
            filterImpulse_.begin() + impulseOffset,
            samplesInPartition,
            filterPartitionWorkBuf_.begin());
        filterPartitionFft_->performRealOnlyForwardTransform(filterPartitionWorkBuf_.data());
        std::copy_n(
            filterPartitionWorkBuf_.begin(),
            spectrumSize(),
            destination.begin() + static_cast<size_t>(partition) * spectrumSize());
    }
}

void FftEq::processInternalBlock(int channel, float filterMix)
{
    const int bs = blockSize_;
    const int fs = fftSize();
    const int nb = numBins();
    const int qs = queueSize();
    const int spectrumValues = spectrumSize();
    const int historyWritePos = spectrumHistoryWritePos_[channel];
    const auto& activeFilter =
        filterSlots_[activeFilterSlot_.load(std::memory_order_relaxed)];

    std::copy(inputAccum_[channel].begin(), inputAccum_[channel].end(), workBuf_.begin());
    std::fill(workBuf_.begin() + bs, workBuf_.begin() + fs, 0.0f);
    std::fill(workBuf_.begin() + fs, workBuf_.end(), 0.0f);
    fft_->performRealOnlyForwardTransform(workBuf_.data());

    auto* currentInputSpectrum = inputSpectrumHistory_[channel].data()
                               + static_cast<size_t>(historyWritePos) * spectrumValues;
    std::copy_n(workBuf_.begin(), spectrumValues, currentInputSpectrum);
    std::fill(workBuf_.begin(), workBuf_.end(), 0.0f);

    for (int partition = 0; partition < numPartitions(); ++partition)
    {
        const int historyIndex =
            (historyWritePos - partition + numPartitions()) % numPartitions();
        const auto* inputSpectrum = inputSpectrumHistory_[channel].data()
                                  + static_cast<size_t>(historyIndex) * spectrumValues;
        const auto* targetFilter = activeFilter.data()
                                 + static_cast<size_t>(partition) * spectrumValues;
        const auto* previousFilter = previousFilterPartitions_.data()
                                   + static_cast<size_t>(partition) * spectrumValues;

        for (int bin = 0; bin < nb; ++bin)
        {
            const int realIndex = 2 * bin;
            const int imaginaryIndex = realIndex + 1;
            const float filterReal = previousFilter[realIndex]
                                   + filterMix * (targetFilter[realIndex] - previousFilter[realIndex]);
            const float filterImaginary = previousFilter[imaginaryIndex]
                                        + filterMix
                                            * (targetFilter[imaginaryIndex]
                                               - previousFilter[imaginaryIndex]);
            const float inputReal = inputSpectrum[realIndex];
            const float inputImaginary = inputSpectrum[imaginaryIndex];
            workBuf_[realIndex] +=
                inputReal * filterReal - inputImaginary * filterImaginary;
            workBuf_[imaginaryIndex] +=
                inputReal * filterImaginary + inputImaginary * filterReal;
        }
    }

    fft_->performRealOnlyInverseTransform(workBuf_.data());
    for (int i = 0; i < bs; ++i)
        workBuf_[i] += overlap_[channel][i];
    std::copy(workBuf_.begin() + bs, workBuf_.begin() + fs, overlap_[channel].begin());

    for (int i = 0; i < bs; ++i)
    {
        outputQueue_[channel][queueWritePos_[channel]] = workBuf_[i];
        queueWritePos_[channel] = (queueWritePos_[channel] + 1) % qs;
        ++queueCount_[channel];
    }
    spectrumHistoryWritePos_[channel] = (historyWritePos + 1) % numPartitions();
}

void FftEq::process(juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = std::min(buffer.getNumChannels(), kMaxChannels);
    const int bs = blockSize_;
    const int qs = queueSize();

    if (numChannels == 0)
        return;

    int pos = 0;
    while (pos < numSamples)
    {
        const int space = bs - accumPos_[0];
        const int toCopy = std::min(space, numSamples - pos);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            jassert(accumPos_[ch] == accumPos_[0]);
            float* data = buffer.getWritePointer(ch);

            std::copy(data + pos, data + pos + toCopy, inputAccum_[ch].data() + accumPos_[ch]);
            for (int i = 0; i < toCopy; ++i)
            {
                jassert(queueCount_[ch] > 0);
                data[pos + i] = outputQueue_[ch][queueReadPos_[ch]];
                queueReadPos_[ch] = (queueReadPos_[ch] + 1) % qs;
                --queueCount_[ch];
            }
            accumPos_[ch] += toCopy;
        }
        pos += toCopy;

        if (accumPos_[0] == bs)
        {
            const int newFilterSlot =
                pendingFilterSlot_.exchange(-1, std::memory_order_acq_rel);
            if (newFilterSlot >= 0)
            {
                const int oldFilterSlot = activeFilterSlot_.load(std::memory_order_acquire);
                if (hasProcessedBlocks_)
                {
                    const float currentMix = std::min(
                        1.0f,
                        static_cast<float>(filterTransitionBlock_)
                            / static_cast<float>(kFilterTransitionBlocks));
                    const auto& oldTarget = filterSlots_[oldFilterSlot];
                    for (size_t i = 0; i < oldTarget.size(); ++i)
                    {
                        previousFilterPartitions_[i] +=
                            currentMix * (oldTarget[i] - previousFilterPartitions_[i]);
                    }
                    filterTransitionBlock_ = 0;
                }
                else
                {
                    std::copy(
                        filterSlots_[newFilterSlot].begin(),
                        filterSlots_[newFilterSlot].end(),
                        previousFilterPartitions_.begin());
                    filterTransitionBlock_ = kFilterTransitionBlocks;
                }

                activeFilterSlot_.store(newFilterSlot, std::memory_order_release);
                filterSlotStates_[newFilterSlot].store(
                    kFilterSlotActive,
                    std::memory_order_release);
                filterSlotStates_[oldFilterSlot].store(
                    kFilterSlotFree,
                    std::memory_order_release);
            }

            const float filterMix = std::min(
                1.0f,
                static_cast<float>(filterTransitionBlock_ + 1)
                    / static_cast<float>(kFilterTransitionBlocks));
            for (int ch = 0; ch < numChannels; ++ch)
            {
                jassert(queueCount_[ch] + bs <= qs);
                processInternalBlock(ch, filterMix);
                accumPos_[ch] = 0;
            }
            filterTransitionBlock_ = std::min(
                filterTransitionBlock_ + 1,
                kFilterTransitionBlocks);
            hasProcessedBlocks_ = true;
        }
    }
}

} // namespace fft_eq
