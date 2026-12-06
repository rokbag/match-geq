#include "ControlBar.hpp"

#include "theme/MatchGEQLookAndFeel.hpp"

namespace gui
{

ControlBar::ControlBar(eq_core::IEqModel& model, bool graphite) : model_(model)
{
    panelToggleButton_.setButtonText(graphite ? "Settings" : "Match");
    panelToggleButton_.setTooltip(graphite ? "Open match settings" : "Open / close Match panel");
    if (graphite)
    {
        panelToggleButton_.setComponentID("match-settings");
    }
    panelToggleButton_.onClick = [this]()
    {
        if (onPanelToggled)
        {
            onPanelToggled();
        }
    };
    addAndMakeVisible(panelToggleButton_);

    resetButton_.onClick = [this]()
    {
        if (onReset)
        {
            onReset();
        }
    };
    resetButton_.setTooltip("Reset all bands to 0 dB");
    addAndMakeVisible(resetButton_);

    rangeButton_.setButtonText("6 dB");
    rangeButton_.onClick = [this]()
    {
        if (onRangeToggled)
        {
            onRangeToggled();
        }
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
                    if (safeThis)
                    {
                        safeThis->bypassButton_.setToggleState(b, juce::dontSendNotification);
                    }
                });
        });
}

void ControlBar::paint(juce::Graphics& g)
{
    MatchGEQLookAndFeel::forComponent(*this).drawHeader(
        g, getLocalBounds(), panelToggleButton_.getRight(), resetButton_.getX());
}

void ControlBar::resized()
{
    const auto& theme = MatchGEQLookAndFeel::forComponent(*this);
    const auto [matchWidth, resetWidth, rangeWidth, bypassWidth] = theme.headerButtonWidths();
    auto bounds = theme.headerButtonInsets().subtractedFrom(getLocalBounds());
    panelToggleButton_.setBounds(bounds.removeFromLeft(matchWidth));

    bypassButton_.setBounds(bounds.removeFromRight(bypassWidth));
    bounds.removeFromRight(6);
    rangeButton_.setBounds(bounds.removeFromRight(rangeWidth));
    bounds.removeFromRight(6);
    resetButton_.setBounds(bounds.removeFromRight(resetWidth));
}

void ControlBar::setRangeText(const juce::String& text)
{
    rangeButton_.setButtonText(text);
}

} // namespace gui
