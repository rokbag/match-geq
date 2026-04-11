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
    void updateStrength(float strength);
    void updateSuggestedGains(std::span<const float> gains);
    void clearSuggestedGains();
    void setDisplayRange(float maxDb);
    void paint(juce::Graphics &g) override;

  private:
    std::array<float, eq_core::kNumBands> gains_{};
    std::array<float, eq_core::kNumBands> suggestedGains_{};
    bool hasSuggested_ = false;
    float strength_ = 1.0f;
    float displayRange_ = 6.0f;
};

} // namespace gui
