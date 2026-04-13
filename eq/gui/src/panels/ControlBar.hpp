#pragma once

#include "eq_core/IEqModel.hpp"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class ControlBar : public juce::Component
{
public:
    ControlBar(eq_core::IEqModel& model, juce::AudioParameterFloat& outputGainParam);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    eq_core::IEqModel& model_;
    juce::Label titleLabel_{"title", "MatchGEQ"};
    juce::ToggleButton bypassButton_{"Bypass"};
    juce::Label outLabel_{"out", "OUT"};
    juce::Slider outputGainSlider_;
    juce::SliderParameterAttachment outputGainAttachment_;
};

} // namespace gui
