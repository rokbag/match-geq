#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class BottomStrip : public juce::Component
{
public:
    BottomStrip();

    void setRangeText(const juce::String& text);
    void setStrength(float percent); // 0-100
    void resized() override;

    std::function<void()> onReset;
    std::function<void()> onRangeToggled;
    std::function<void(float)> onStrengthChanged; // 0-100

private:
    juce::TextButton resetButton_{"Reset"};
    juce::TextButton rangeButton_;
    juce::Label strengthLabel_;
    juce::Slider strengthSlider_;
};

} // namespace gui
