#pragma once

#include "eq_core/IEqModel.hpp"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class ControlBar : public juce::Component
{
  public:
    explicit ControlBar(eq_core::IEqModel &model);

    std::function<void()> onMatchToggled;
    std::function<void(int irSize)> onIrSizeChanged;

    void resized() override;

  private:
    eq_core::IEqModel &model_;
    juce::Label titleLabel_{"title", "MatchGEQ"};
    juce::TextButton matchButton_{"Match"};
    juce::ComboBox irSizeBox_;
    juce::Slider strengthSlider_;
    juce::ToggleButton bypassButton_{"Bypass"};
};

} // namespace gui
