#include "BottomStrip.hpp"

#include "theme/Colors.hpp"

namespace gui
{

BottomStrip::BottomStrip()
{
    resetButton_.onClick = [this]()
    {
        if (onReset) onReset();
    };
    resetButton_.setTooltip("Reset all bands to 0 dB");
    addAndMakeVisible(resetButton_);

    rangeButton_.setButtonText(juce::String(juce::CharPointer_UTF8("\u00b16 dB")));
    rangeButton_.onClick = [this]()
    {
        if (onRangeToggled) onRangeToggled();
    };
    rangeButton_.setTooltip(juce::String(juce::CharPointer_UTF8("Toggle \u00b16 / \u00b112 dB range")));
    addAndMakeVisible(rangeButton_);

    strengthLabel_.setText("Strength:", juce::dontSendNotification);
    strengthLabel_.setFont(juce::FontOptions(9.5f));
    strengthLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    strengthLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(strengthLabel_);

    strengthSlider_.setRange(0.0, 100.0, 1.0);
    strengthSlider_.setValue(100.0, juce::dontSendNotification);
    strengthSlider_.setTextValueSuffix("%");
    strengthSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    strengthSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 18);
    strengthSlider_.onValueChange = [this]()
    {
        if (onStrengthChanged) onStrengthChanged(static_cast<float>(strengthSlider_.getValue()));
    };
    addAndMakeVisible(strengthSlider_);
}

void BottomStrip::setRangeText(const juce::String& text)
{
    rangeButton_.setButtonText(text);
}

void BottomStrip::setStrength(float percent)
{
    strengthSlider_.setValue(static_cast<double>(percent), juce::dontSendNotification);
}

void BottomStrip::resized()
{
    auto bounds = getLocalBounds().reduced(4, 2);
    resetButton_.setBounds(bounds.removeFromLeft(60));
    bounds.removeFromLeft(4);
    rangeButton_.setBounds(bounds.removeFromLeft(80));
    bounds.removeFromLeft(8);
    strengthLabel_.setBounds(bounds.removeFromLeft(56));
    strengthSlider_.setBounds(bounds);
}

} // namespace gui
