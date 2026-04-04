#include "ir_engine/IrGenerator.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <cmath>
#include <juce_dsp/juce_dsp.h>
#include <numbers>

namespace ir_engine
{

IrGenerator::IrGenerator(int irSize, double sampleRate) : irSize_(irSize), sampleRate_(sampleRate)
{
}

std::vector<float> IrGenerator::generate(std::span<const float, 31> gainsDb) const
{
    const int numBins = irSize_ / 2 + 1;
    const float binWidth = static_cast<float>(sampleRate_) / static_cast<float>(irSize_);
    const auto &isoFreqs = eq_core::kIsoFrequencies;

    // Step 1: Interpolate 31 ISO gains to N/2+1 FFT bins
    std::vector<float> binGainsDb(numBins, 0.0f);

    for (int k = 0; k < numBins; ++k)
    {
        float freq = static_cast<float>(k) * binWidth;

        if (freq < isoFreqs[0] || freq > isoFreqs[30])
        {
            binGainsDb[k] = 0.0f;
            continue;
        }

        // Find bracketing ISO bands
        int lower = 0;
        for (int i = 0; i < 30; ++i)
        {
            if (freq >= isoFreqs[i] && freq <= isoFreqs[i + 1])
            {
                lower = i;
                break;
            }
        }

        // Log-frequency linear interpolation in dB
        float logFreq = std::log(freq);
        float logF1 = std::log(isoFreqs[lower]);
        float logF2 = std::log(isoFreqs[lower + 1]);
        float t = (logFreq - logF1) / (logF2 - logF1);
        binGainsDb[k] = gainsDb[lower] + t * (gainsDb[lower + 1] - gainsDb[lower]);
    }

    // Step 2: Build frequency domain (magnitude, zero phase)
    int fftOrder = static_cast<int>(std::log2(irSize_));
    juce::dsp::FFT fft(fftOrder);

    std::vector<float> fftData(static_cast<size_t>(irSize_) * 2, 0.0f);
    for (int k = 0; k < numBins; ++k)
    {
        float magnitude = std::pow(10.0f, binGainsDb[k] / 20.0f);
        fftData[2 * k] = magnitude; // Real
        fftData[2 * k + 1] = 0.0f;  // Imaginary (zero phase)
    }

    // Step 3: IFFT
    fft.performRealOnlyInverseTransform(fftData.data());

    // Step 4: Circular shift by N/2
    std::vector<float> ir(irSize_);
    for (int i = 0; i < irSize_; ++i)
    {
        int shifted = (i + irSize_ / 2) % irSize_;
        ir[shifted] = fftData[i];
    }

    // Step 5: Hann window
    constexpr float pi = std::numbers::pi_v<float>;
    for (int i = 0; i < irSize_; ++i)
    {
        float window =
            0.5f *
            (1.0f - std::cos(2.0f * pi * static_cast<float>(i) / static_cast<float>(irSize_ - 1)));
        ir[i] *= window;
    }

    return ir;
}

void IrGenerator::setIrSize(int newSize)
{
    irSize_ = newSize;
}

void IrGenerator::setSampleRate(double sr)
{
    sampleRate_ = sr;
}

} // namespace ir_engine
