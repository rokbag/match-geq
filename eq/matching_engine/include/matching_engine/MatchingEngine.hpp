#pragma once

#include "spectrum_analyzer/SpectrumData.hpp"

#include <array>

namespace matching_engine
{

class MatchingEngine
{
  public:
    struct Config
    {
        float maxCorrectionDb = 6.0f;
        float strength = 1.0f;
        bool useSpectralRms = false;
    };

    std::array<float, 31> computeCorrection(const spectrum_analyzer::SpectrumData &reference,
                                            const spectrum_analyzer::SpectrumData &target,
                                            const Config &config) const;
};

} // namespace matching_engine
