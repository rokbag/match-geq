#include "BandSlider.hpp"

namespace gui
{

BandSlider::BandSlider(int bandIndex, float frequency) : bandIndex_(bandIndex)
{
    slider_.setSliderStyle(juce::Slider::LinearVertical);
    slider_.setRange(-12.0, 12.0, 0.5);
    slider_.setValue(0.0, juce::dontSendNotification);
    slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible(slider_);

    slider_.onValueChange = [this]()
    {
        if (onGainChanged)
            onGainChanged(static_cast<float>(slider_.getValue()));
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

float BandSlider::getGain() const
{
    return static_cast<float>(slider_.getValue());
}

void BandSlider::resized()
{
    auto bounds = getLocalBounds();
    freqLabel_.setBounds(bounds.removeFromBottom(16));
    slider_.setBounds(bounds);
}

} // namespace gui
