#pragma once

#include "eq_core/BandParameters.hpp"
#include "eq_core/IMatchingController.hpp"
#include "matching_engine/MatchingEngine.hpp"

#include <array>
#include <span>

namespace matching_engine
{

using BassProfile = std::array<double, 3>;

bool isUsableSpectrum(const spectrum_analyzer::SpectrumData&);
BassProfile measureBassProfile(const spectrum_analyzer::SpectrumData&);

std::array<float, eq_core::kNumBands> computeReferenceCorrection(
    const spectrum_analyzer::StereoSpectrum& reference,
    const spectrum_analyzer::StereoSpectrum& target,
    std::span<const BassProfile> referenceBassProfiles,
    eq_core::MatchMode mode,
    const MatchingEngine::Config&);

} // namespace matching_engine
