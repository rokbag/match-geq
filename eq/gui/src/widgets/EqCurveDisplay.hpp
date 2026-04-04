#pragma once

#include "eq_core/BandParameters.hpp"

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include <span>

namespace gui
{

class EqCurveDisplay : public juce::Component
{
  public:
    void updateGains(std::span<const float> gains);
    void paint(juce::Graphics &g) override;

  private:
    std::array<float, eq_core::kNumBands> gains_{};
};

} // namespace gui
