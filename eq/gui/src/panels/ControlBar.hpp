#pragma once

#include "eq_core/IEqModel.hpp"

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class ControlBar : public juce::Component
{
public:
    ControlBar(eq_core::IEqModel& model, bool graphite);

    void paint(juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onPanelToggled;
    std::function<void()> onReset;
    std::function<void()> onRangeToggled;

    void setRangeText(const juce::String& text);

private:
    eq_core::IEqModel& model_;
    juce::TextButton panelToggleButton_;
    juce::TextButton resetButton_{"Reset"};
    juce::TextButton rangeButton_;
    juce::Label titleLabel_{"title", "MatchGEQ"};
    juce::ToggleButton bypassButton_{"Bypass"};
    eq_core::Subscription bypassSubscription_;
};

} // namespace gui
