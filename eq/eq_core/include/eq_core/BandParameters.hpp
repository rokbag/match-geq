#pragma once

#include <algorithm>
#include <cmath>

namespace eq_core
{

inline constexpr int kNumBands = 31;
inline constexpr float kMinGainDb = -12.0f;
inline constexpr float kMaxGainDb = 12.0f;
inline constexpr float kGainStepDb = 0.1f;
inline constexpr float kDefaultGainDb = 0.0f;

inline float quantizeGain(float gainDb)
{
    float clamped = std::clamp(gainDb, kMinGainDb, kMaxGainDb);
    return std::round(clamped / kGainStepDb) * kGainStepDb;
}

} // namespace eq_core
