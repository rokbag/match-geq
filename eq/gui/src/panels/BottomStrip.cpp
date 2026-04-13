#include "BottomStrip.hpp"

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

    matchButton_.onClick = [this]()
    {
        if (onMatchToggled) onMatchToggled();
    };
    matchButton_.setTooltip("Open / close Match panel");
    addAndMakeVisible(matchButton_);
}

void BottomStrip::setRangeText(const juce::String& text)
{
    rangeButton_.setButtonText(text);
}

void BottomStrip::resized()
{
    auto bounds = getLocalBounds().reduced(4, 2);
    resetButton_.setBounds(bounds.removeFromLeft(60));
    bounds.removeFromLeft(4);
    rangeButton_.setBounds(bounds.removeFromLeft(80));
    matchButton_.setBounds(bounds.removeFromRight(110));
}

} // namespace gui
