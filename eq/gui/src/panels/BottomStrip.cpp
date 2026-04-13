#include "BottomStrip.hpp"

namespace gui
{

BottomStrip::BottomStrip()
{
    resetButton_.onClick = [this]()
    {
        if (onReset) onReset();
    };
    addAndMakeVisible(resetButton_);

    rangeButton_.onClick = [this]()
    {
        if (onRangeToggled) onRangeToggled();
    };
    addAndMakeVisible(rangeButton_);

    matchButton_.onClick = [this]()
    {
        if (onMatchToggled) onMatchToggled();
    };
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
