#pragma once

#include "../widgets/BandSlider.hpp"
#include "../widgets/EqCurveDisplay.hpp"
#include "eq_core/IEqModel.hpp"

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include <span>
#include <memory>

namespace gui
{

class EqPanel : public juce::Component
{
  public:
    explicit EqPanel(eq_core::IEqModel &model);

    void resized() override;
    void paint(juce::Graphics &g) override;
    void updateSuggestedGains(std::span<const float> gains) { curveDisplay_.updateSuggestedGains(gains); }
    void clearSuggestedGains() { curveDisplay_.clearSuggestedGains(); }

  private:
    static constexpr int kScaleLabelWidth = 24;

    eq_core::IEqModel &model_;
    std::array<std::unique_ptr<BandSlider>, eq_core::kNumBands> sliders_;
    EqCurveDisplay curveDisplay_;
    juce::TextButton resetButton_{"Reset"};
    juce::TextButton rangeButton_{"±6 dB"};
    float currentMaxDb_ = 6.0f;
    juce::Rectangle<int> sliderArea_;
    eq_core::IEqModel::SubscriberId bandSubId_ = eq_core::IEqModel::NoSubscriber;
    eq_core::IEqModel::SubscriberId allBandsSubId_ = eq_core::IEqModel::NoSubscriber;
};

} // namespace gui
