#include "ControlBar.hpp"

#include "theme/Colors.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel& model) : model_(model)
{
    panelToggleButton_.setButtonText("Match");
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

    rangeButton_.setButtonText("6 dB");
    rangeButton_.onClick = [this]()
    {
        if (onRangeToggled) onRangeToggled();
    };
    rangeButton_.setTooltip("Toggle 6 / 12 dB correction limit. The display expands to preserve existing gains.");
    addAndMakeVisible(rangeButton_);

    titleLabel_.setFont(juce::FontOptions(16.0f, juce::Font::bold));
    titleLabel_.setJustificationType(juce::Justification::centred);

    bypassButton_.onClick = [this]() { model_.setBypassed(bypassButton_.getToggleState()); };
    bypassButton_.setTooltip("Bypass EQ");
    bypassButton_.setToggleState(model_.isBypassed(), juce::dontSendNotification);
    addAndMakeVisible(bypassButton_);

    juce::Component::SafePointer<ControlBar> safeThis(this);

    bypassSubscription_ = model_.registerBypassChangedCallback(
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

    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));

    g.setColour(colors::kTextPrimary.withAlpha(0.92f));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("MatchGEQ", getLocalBounds(), juce::Justification::centred, false);
}

void ControlBar::resized()
{
    auto bounds = getLocalBounds().reduced(8, 6);
    panelToggleButton_.setBounds(bounds.removeFromLeft(82));

    bypassButton_.setBounds(bounds.removeFromRight(74));
    bounds.removeFromRight(6);
    rangeButton_.setBounds(bounds.removeFromRight(62));
    bounds.removeFromRight(6);
    resetButton_.setBounds(bounds.removeFromRight(66));
}

void ControlBar::setRangeText(const juce::String& text)
{
    rangeButton_.setButtonText(text);
}

} // namespace gui
