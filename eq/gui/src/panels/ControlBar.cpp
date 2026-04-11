#include "ControlBar.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel &model, juce::AudioParameterFloat &outputGainParam)
    : model_(model), outputGainAttachment_(outputGainParam, outputGainSlider_)
{
    titleLabel_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel_);

    matchButton_.onClick = [this]()
    {
        if (onMatchToggled)
            onMatchToggled();
    };
    addAndMakeVisible(matchButton_);

    irSizeBox_.addItem("2048", 1);
    irSizeBox_.addItem("4096", 2);
    irSizeBox_.addItem("8192", 3);
    irSizeBox_.setSelectedId(2); // default 4096
    irSizeBox_.onChange = [this]()
    {
        constexpr int sizes[] = {2048, 4096, 8192};
        if (onIrSizeChanged)
            onIrSizeChanged(sizes[irSizeBox_.getSelectedId() - 1]);
    };
    addAndMakeVisible(irSizeBox_);

    strengthSlider_.setRange(0.0, 100.0, 1.0);
    strengthSlider_.setValue(100.0, juce::dontSendNotification);
    strengthSlider_.setTextValueSuffix("%");
    strengthSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    strengthSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
    strengthSlider_.onValueChange = [this]()
    { model_.setStrength(static_cast<float>(strengthSlider_.getValue()) / 100.0f); };
    addAndMakeVisible(strengthSlider_);

    bypassButton_.onClick = [this]() { model_.setBypassed(bypassButton_.getToggleState()); };
    addAndMakeVisible(bypassButton_);

    outputGainSlider_.setSliderStyle(juce::Slider::LinearHorizontal);
    outputGainSlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 50, 20);
    outputGainSlider_.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible(outputGainSlider_);

    // Strength/bypass sync from model
    juce::Component::SafePointer<ControlBar> safeThis(this);

    model_.registerStrengthChangedCallback(
        [safeThis](float s)
        {
            juce::MessageManager::callAsync(
                [safeThis, s]()
                {
                    if (safeThis)
                        safeThis->strengthSlider_.setValue(s * 100.0, juce::dontSendNotification);
                });
        });

    model_.registerBypassChangedCallback(
        [safeThis](bool b)
        {
            juce::MessageManager::callAsync(
                [safeThis, b]()
                {
                    if (safeThis)
                        safeThis->bypassButton_.setToggleState(b, juce::dontSendNotification);
                });
        });
}

void ControlBar::resized()
{
    auto bounds = getLocalBounds().reduced(4);
    titleLabel_.setBounds(bounds.removeFromLeft(100));
    bypassButton_.setBounds(bounds.removeFromRight(70));
    outputGainSlider_.setBounds(bounds.removeFromRight(160));
    strengthSlider_.setBounds(bounds.removeFromRight(160));
    irSizeBox_.setBounds(bounds.removeFromRight(80));
    matchButton_.setBounds(bounds.removeFromRight(80));
}

} // namespace gui
