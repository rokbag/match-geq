#pragma once

#include <filesystem>

namespace eq_core
{

enum class MatchMode
{
    StereoPower,
    AverageLR
};

enum class MatchNormalization
{
    BandMedian,
    SpectralRms
};

class IMatchingController
{
public:
    virtual ~IMatchingController() = default;

    virtual void addReferenceFile(const std::filesystem::path& file) = 0;
    virtual void clearReferenceFiles() = 0;

    virtual void toggleLearn() = 0;
    virtual void clearCapture() = 0;

    virtual void analyzeReferences() = 0;
    virtual void applyCorrection() = 0;
    virtual MatchMode getMatchMode() const = 0;
    virtual void setMatchMode(MatchMode mode) = 0;
    virtual MatchNormalization getMatchNormalization() const = 0;
    virtual void setMatchNormalization(MatchNormalization method) = 0;
    virtual bool needsStereoCapture() const = 0;

    // Max correction in dB applied by the matching engine (default 6.0).
    // Should match the EQ display range so corrections are not clipped by sliders.
    virtual void setMaxCorrectionDb(float maxDb) = 0;

    virtual void removeReferenceFile(int index) = 0;
};

} // namespace eq_core
