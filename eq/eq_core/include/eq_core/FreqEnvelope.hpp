#pragma once

#include "BandParameters.hpp"

#include <algorithm>
#include <array>

namespace eq_core
{

inline constexpr float kFreqEnvelopeFadeBands = 4.0f;

// Returns a per-band multiplier array (0..1) forming a trapezoid shape.
// Bands inside the selected range receive full weight; bands outside fade to
// zero over kFreqEnvelopeFadeBands.
inline std::array<float, kNumBands> computeFreqEnvelope(float lowBand, float highBand)
{
    constexpr float kMax = static_cast<float>(kNumBands - 1);
    float low = std::clamp(lowBand, 0.0f, kMax);
    float high = std::clamp(highBand, low, kMax);

    std::array<float, kNumBands> env;
    for (int b = 0; b < kNumBands; ++b)
    {
        float bf = static_cast<float>(b);
        float v;
        if (bf < low)
        {
            v = 1.0f - (low - bf) / kFreqEnvelopeFadeBands;
        }
        else if (bf > high)
        {
            v = 1.0f - (bf - high) / kFreqEnvelopeFadeBands;
        }
        else
        {
            v = 1.0f;
        }
        env[b] = std::clamp(v, 0.0f, 1.0f);
    }
    return env;
}

} // namespace eq_core
