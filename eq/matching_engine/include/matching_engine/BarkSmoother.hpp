#pragma once

#include <span>
#include <vector>

namespace matching_engine
{

class BarkSmoother
{
  public:
    BarkSmoother(int fftSize, double sampleRate);

    std::vector<float> smooth(std::span<const float> dBPerBin) const;

  private:
    struct BarkBand
    {
        int startBin;
        int endBin; // exclusive
    };
    std::vector<BarkBand> bands_;
    int numBins_;
};

} // namespace matching_engine
