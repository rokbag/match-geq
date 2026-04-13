#include "ControlBar.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel& model, juce::AudioParameterFloat& outputGainParam)
    : model_(model), outputGainAttachment_(outputGainParam, outputGainSlider_)
{
    titleLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    bypassButton_.onClick = [this]() { model_.setBypassed(bypassButton_.getToggleState()); };
    addAndMakeVisible(bypassButton_);

    outputGainSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    outputGainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
    outputGainSlider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(outputGainSlider_);

    juce::Component::SafePointer<ControlBar> safeThis(this);

    model_.registerBypassChangedCallback(
        [safeThis](bool b)
        {
            juce::MessageManager::callAsync(
                [safeThis, b]()
                {
                    if (safeThis) safeThis->bypassButton_.setToggleState(b, juce::dontSendNotification);
                });
        });
}

void ControlBar::resized()
{
    auto bounds = getLocalBounds().reduced(4);
    titleLabel_.setBounds(bounds.removeFromLeft(100));
    bypassButton_.setBounds(bounds.removeFromRight(70));
    outputGainSlider_.setBounds(bounds.removeFromRight(160));
}

} // namespace gui
