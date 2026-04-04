#include "EqCurveDisplay.hpp"

#include "eq_core/FrequencyTable.hpp"

#include <cmath>

namespace gui
{

void EqCurveDisplay::updateGains(std::span<const float> gains)
{
    for (int i = 0; i < eq_core::kNumBands && i < static_cast<int>(gains.size()); ++i)
    {
        gains_[i] = gains[i];
    }
    repaint();
}

void EqCurveDisplay::paint(juce::Graphics &g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colours::black);
    g.fillRect(bounds);

    // Draw zero-line
    float centerY = bounds.getCentreY();
    g.setColour(juce::Colours::grey.withAlpha(0.3f));
    g.drawHorizontalLine(static_cast<int>(centerY), bounds.getX(), bounds.getRight());

    // Draw curve
    juce::Path path;
    float logMin = std::log10(20.0f);
    float logMax = std::log10(20000.0f);

    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        float logFreq = std::log10(eq_core::kIsoFrequencies[i]);
        float x = bounds.getX() + (logFreq - logMin) / (logMax - logMin) * bounds.getWidth();
        float y = centerY - (gains_[i] / eq_core::kMaxGainDb) * (bounds.getHeight() * 0.45f);

        if (i == 0)
            path.startNewSubPath(x, y);
        else
            path.lineTo(x, y);
    }

    g.setColour(juce::Colours::cyan);
    g.strokePath(path, juce::PathStrokeType(2.0f));
}

} // namespace gui
