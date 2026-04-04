#pragma once

#include "../widgets/BandSlider.hpp"
#include "../widgets/EqCurveDisplay.hpp"
#include "eq_core/IEqModel.hpp"

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace gui
{

class EqPanel : public juce::Component
{
  public:
    explicit EqPanel(eq_core::IEqModel &model);

    void resized() override;

  private:
    eq_core::IEqModel &model_;
    std::array<std::unique_ptr<BandSlider>, eq_core::kNumBands> sliders_;
    EqCurveDisplay curveDisplay_;
    juce::TextButton resetButton_{"Reset"};
    eq_core::IEqModel::SubscriberId bandSubId_ = eq_core::IEqModel::NoSubscriber;
    eq_core::IEqModel::SubscriberId allBandsSubId_ = eq_core::IEqModel::NoSubscriber;
};

} // namespace gui
