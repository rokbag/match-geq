#include "BandSlider.hpp"

#include "theme/Colors.hpp"

namespace gui
{

BandSlider::BandSlider(int bandIndex, float frequency) : bandIndex_(bandIndex)
{
    slider_.setSliderStyle(juce::Slider::LinearVertical);
    slider_.setComponentID("eq-band-fader");
    slider_.setRange(-6.0, 6.0, 0.1);
    slider_.setValue(0.0, juce::dontSendNotification);
    slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 52, 18);
    slider_.setDoubleClickReturnValue(true, 0.0);
    slider_.setNumDecimalPlacesToDisplay(1);
    slider_.setColour(juce::Slider::textBoxTextColourId, colors::kTextPrimary.withAlpha(0.62f));
    slider_.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(slider_);

    slider_.onValueChange = [this]()
    {
        if (onGainChanged)
        {
            onGainChanged(static_cast<float>(slider_.getValue()));
        }
    };
    slider_.onDragStart = [this]()
    {
        if (onGestureStarted)
        {
            onGestureStarted();
        }
    };
    slider_.onDragEnd = [this]()
    {
        if (onGestureEnded)
        {
            onGestureEnded();
        }
    };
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
    slider_.setBounds(getLocalBounds());
}

} // namespace gui
