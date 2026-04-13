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
    void resized() override;

    std::function<void()> onReset;
    std::function<void()> onRangeToggled;
    std::function<void()> onMatchToggled;

private:
    juce::TextButton resetButton_{"Reset"};
    juce::TextButton rangeButton_{"±6 dB"};
    juce::TextButton matchButton_{"Match Panel"};
};

} // namespace gui
