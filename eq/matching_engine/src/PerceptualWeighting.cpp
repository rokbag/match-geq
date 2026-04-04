#include "matching_engine/PerceptualWeighting.hpp"

namespace matching_engine
{

PerceptualWeighting::PerceptualWeighting(int fftSize, double sampleRate)
{
    int numBins = fftSize / 2 + 1;
    weights_.resize(numBins);
    float binWidth = static_cast<float>(sampleRate) / static_cast<float>(fftSize);

    for (int i = 0; i < numBins; ++i)
    {
        float freq = static_cast<float>(i) * binWidth;

        if (freq < 20.0f)
        {
            weights_[i] = 0.3f;
        }
        else if (freq < 60.0f)
        {
            // Smooth transition 0.3 → 1.0
            float t = (freq - 20.0f) / 40.0f;
            weights_[i] = 0.3f + t * 0.7f;
        }
        else if (freq < 14000.0f)
        {
            weights_[i] = 1.0f;
        }
        else if (freq < 20000.0f)
        {
            // Smooth transition 1.0 → 0.4
            float t = (freq - 14000.0f) / 6000.0f;
            weights_[i] = 1.0f - t * 0.6f;
        }
        else
        {
            weights_[i] = 0.4f;
        }
    }
}

void PerceptualWeighting::apply(std::span<float> dBPerBin) const
{
    for (size_t i = 0; i < dBPerBin.size() && i < weights_.size(); ++i)
    {
        dBPerBin[i] *= weights_[i];
    }
}

} // namespace matching_engine
