#pragma once

#include <span>
#include <vector>

namespace matching_engine
{

class PerceptualWeighting
{
  public:
    PerceptualWeighting(int fftSize, double sampleRate);

    void apply(std::span<float> dBPerBin) const;

  private:
    std::vector<float> weights_;
};

} // namespace matching_engine
