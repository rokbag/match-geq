#include "ControlBar.hpp"

#include "theme/Colors.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel& model) : model_(model)
{
    panelToggleButton_.setButtonText("MATCH");
    panelToggleButton_.setTooltip("Open / close Match panel");
    panelToggleButton_.onClick = [this]()
    {
        if (onPanelToggled) onPanelToggled();
    };
    addAndMakeVisible(panelToggleButton_);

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

    titleLabel_.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    titleLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(titleLabel_);

    bypassButton_.onClick = [this]() { model_.setBypassed(bypassButton_.getToggleState()); };
    bypassButton_.setTooltip("Bypass EQ");
    addAndMakeVisible(bypassButton_);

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
    panelToggleButton_.setBounds(bounds.removeFromLeft(60));
    bypassButton_.setBounds(bounds.removeFromRight(70));
    bounds.removeFromRight(4);
    rangeButton_.setBounds(bounds.removeFromRight(60));
    bounds.removeFromRight(4);
    resetButton_.setBounds(bounds.removeFromRight(60));
    constexpr int kTitleW = 200;
    titleLabel_.setBounds((getWidth() - kTitleW) / 2, bounds.getY(), kTitleW, bounds.getHeight());
}

void ControlBar::setRangeText(const juce::String& text)
{
    rangeButton_.setButtonText(text);
}

} // namespace gui
