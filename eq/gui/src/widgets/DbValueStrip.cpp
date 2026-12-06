#include "DbValueStrip.hpp"

#include "theme/Colors.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{

void DbValueStrip::updateGains(std::span<const float> gains)
{
    int n = std::min(static_cast<int>(gains.size()), eq_core::kNumBands);
    for (int i = 0; i < n; ++i)
    {
        gains_[i] = gains[i];
    }
    repaint();
}

void DbValueStrip::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();
    g.setFont(juce::FontOptions(10.0f));

    float colWidth = static_cast<float>(bounds.getWidth()) / eq_core::kNumBands;

    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        float val = gains_[i];
        bool active = std::abs(val) > 0.05f;
        if (!active)
        {
            continue; // hide 0.0 values to reduce clutter
        }

        g.setColour(colors::kSliderActiveFill);

        g.drawText(
            juce::String(val, 1),
            static_cast<int>(i * colWidth),
            0,
            static_cast<int>(colWidth),
            bounds.getHeight(),
            juce::Justification::centred,
            false);
    }
}

} // namespace gui
