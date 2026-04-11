#pragma once

#include <filesystem>

namespace eq_core
{

class IMatchingController
{
  public:
    virtual ~IMatchingController() = default;

    virtual void addReferenceFile(const std::filesystem::path &file) = 0;
    virtual void clearReferenceFiles() = 0;

    virtual void toggleLearn() = 0;
    virtual void clearCapture() = 0;

    virtual void analyzeReferences() = 0;
    virtual void applyCorrection() = 0;
};

} // namespace eq_core
