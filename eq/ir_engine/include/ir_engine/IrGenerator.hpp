#pragma once

#include <span>
#include <vector>

namespace ir_engine
{

class IrGenerator
{
  public:
    IrGenerator(int irSize, double sampleRate);

    std::vector<float> generate(std::span<const float, 31> gainsDb) const;

    void setIrSize(int newSize);
    void setSampleRate(double sr);

  private:
    int irSize_;
    double sampleRate_;
};

} // namespace ir_engine
