#pragma once

#include "../widgets/BandSlider.hpp"
#include "eq_core/BandParameters.hpp"
#include "eq_core/IEqModel.hpp"

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace gui
{

class EqPanel : public juce::Component
{
public:
    explicit EqPanel(eq_core::IEqModel& model);

    void resized() override;
    void paint(juce::Graphics& g) override;

    void setRange(float maxDb);
    float getMaxDb() const { return currentMaxDb_; }

private:
    static constexpr int kScaleLabelWidth = 30;

    eq_core::IEqModel& model_;
    std::array<std::unique_ptr<BandSlider>, eq_core::kNumBands> sliders_;
    float currentMaxDb_ = 6.0f;
    juce::Rectangle<int> sliderArea_;
    eq_core::IEqModel::SubscriberId bandSubId_ = eq_core::IEqModel::NoSubscriber;
    eq_core::IEqModel::SubscriberId allBandsSubId_ = eq_core::IEqModel::NoSubscriber;
};

} // namespace gui
