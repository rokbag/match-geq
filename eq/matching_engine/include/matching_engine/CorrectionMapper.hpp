#pragma once

#include <array>
#include <span>
#include <vector>

namespace matching_engine
{

class CorrectionMapper
{
  public:
    CorrectionMapper(int fftSize, double sampleRate);

    std::array<float, 31> mapToBands(std::span<const float> dBPerBin, float maxCorrectionDb,
                                     float strength) const;

  private:
    struct BandMapping
    {
        int startBin;
        int endBin; // exclusive
    };
    std::array<BandMapping, 31> bandMappings_;
};

} // namespace matching_engine
