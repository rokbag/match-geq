#include "ControlBar.hpp"

#include "theme/Colors.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel& model, juce::AudioParameterFloat& outputGainParam)
    : model_(model), outputGainAttachment_(outputGainParam, outputGainSlider_)
{
    titleLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    bypassButton_.onClick = [this]() { model_.setBypassed(bypassButton_.getToggleState()); };
    bypassButton_.setTooltip("Bypass EQ");
    addAndMakeVisible(bypassButton_);

    outLabel_.setFont(juce::FontOptions(9.0f));
    outLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    outLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(outLabel_);

    outputGainSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    outputGainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
    outputGainSlider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    outputGainSlider_.setTooltip("Output gain");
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

void ControlBar::paint(juce::Graphics& g)
{
    juce::ColourGradient grad(
        colors::kHeaderTop, 0.0f, 0.0f, colors::kHeaderBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(grad);
    g.fillRect(getLocalBounds());
}

void ControlBar::resized()
{
    auto bounds = getLocalBounds().reduced(4);
    titleLabel_.setBounds(bounds.removeFromLeft(100));
    bypassButton_.setBounds(bounds.removeFromRight(70));
    outLabel_.setBounds(bounds.removeFromRight(30));
    outputGainSlider_.setBounds(bounds.removeFromRight(130));
}

} // namespace gui
