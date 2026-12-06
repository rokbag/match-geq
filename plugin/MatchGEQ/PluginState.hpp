#pragma once

#include "HostParameterModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "matching_engine/ReferenceMatching.hpp"
#include "spectrum_analyzer/SpectrumData.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace matchgeq
{

struct PluginState
{
    HostParameterModel::Values parameters{};
    int irSize = 4096;
    float correctionLimitDb = 6.0f;
    eq_core::MatchMode matchMode = eq_core::MatchMode::StereoPower;
    eq_core::MatchNormalization normalization = eq_core::MatchNormalization::BandMedian;
    float capturedDuration = 0.0f;
    bool analysisFailed = false;
    std::vector<std::filesystem::path> referenceFiles;
    std::shared_ptr<const spectrum_analyzer::StereoSpectrum> capturedSpectrum;
    std::shared_ptr<const spectrum_analyzer::StereoSpectrum> referenceSpectrum;
    std::vector<matching_engine::BassProfile> referenceBassProfiles;
    std::optional<std::array<float, eq_core::kNumBands>> correction;
};

std::unique_ptr<juce::XmlElement> serializeState(const PluginState&);
std::optional<PluginState> parseState(const juce::XmlElement&);

} // namespace matchgeq
