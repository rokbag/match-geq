#include "BandSlider.hpp"

namespace gui
{

BandSlider::BandSlider(int bandIndex, float frequency) : bandIndex_(bandIndex)
{
    slider_.setSliderStyle(juce::Slider::LinearVertical);
    slider_.setRange(-6.0, 6.0, 0.1);
    slider_.setValue(0.0, juce::dontSendNotification);
    slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 14);
    slider_.setDoubleClickReturnValue(true, 0.0);
    slider_.setNumDecimalPlacesToDisplay(1);
    slider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(slider_);

    slider_.onValueChange = [this]()
    {
        if (onGainChanged) onGainChanged(static_cast<float>(slider_.getValue()));
    };

    juce::String label;
    if (frequency >= 1000.0f)
        label = juce::String(frequency / 1000.0f, 1) + "k";
    else
        label = juce::String(static_cast<int>(frequency));

    freqLabel_.setText(label, juce::dontSendNotification);
    freqLabel_.setJustificationType(juce::Justification::centred);
    freqLabel_.setFont(juce::FontOptions(10.0f));
    addAndMakeVisible(freqLabel_);
}

void BandSlider::setGain(float gainDb)
{
    slider_.setValue(gainDb, juce::dontSendNotification);
}

void BandSlider::setRange(float maxDb)
{
    slider_.setRange(-maxDb, maxDb, 0.1);
    slider_.repaint();
}

float BandSlider::getGain() const
{
    return static_cast<float>(slider_.getValue());
}

float BandSlider::getYForGain(float gainDb) const
{
    return static_cast<float>(getY() + slider_.getY()) + slider_.getPositionOfValue(gainDb);
}

void BandSlider::resized()
{
    auto bounds = getLocalBounds();
    freqLabel_.setBounds(bounds.removeFromBottom(16));
    slider_.setBounds(bounds);
}

} // namespace gui
