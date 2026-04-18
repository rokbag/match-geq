#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class MatchGEQLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MatchGEQLookAndFeel();

    void drawLinearSlider(
        juce::Graphics&,
        int x,
        int y,
        int width,
        int height,
        float sliderPos,
        float minSliderPos,
        float maxSliderPos,
        juce::Slider::SliderStyle,
        juce::Slider&) override;

    void drawButtonBackground(
        juce::Graphics&,
        juce::Button&,
        const juce::Colour& backgroundColour,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawButtonText(
        juce::Graphics&,
        juce::TextButton&,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawToggleButton(
        juce::Graphics&,
        juce::ToggleButton&,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawComboBox(
        juce::Graphics&,
        int width,
        int height,
        bool isButtonDown,
        int buttonX,
        int buttonY,
        int buttonW,
        int buttonH,
        juce::ComboBox&) override;

    juce::Font getLabelFont(juce::Label&) override;
};

} // namespace gui
