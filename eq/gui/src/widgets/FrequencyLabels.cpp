#include "FrequencyLabels.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "theme/Colors.hpp"

namespace gui
{

void FrequencyLabels::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds();
    g.setFont(juce::FontOptions(13.0f));
    g.setColour(colors::kTextSecondary);

    int numBands = static_cast<int>(eq_core::kIsoFrequencies.size());
    float colWidth = static_cast<float>(bounds.getWidth()) / numBands;

    // Skip every other label when columns are too narrow to fit text
    int step = (colWidth < 22.0f) ? 2 : 1;

    for (int i = 0; i < numBands; i += step)
    {
        float freq = eq_core::kIsoFrequencies[i];
        juce::String label;
        if (freq >= 1000.0f)
            label = juce::String(freq / 1000.0f, 1) + "k";
        else
            label = juce::String(static_cast<int>(freq));

        g.drawText(
            label,
            static_cast<int>(i * colWidth),
            0,
            static_cast<int>(colWidth * step),
            bounds.getHeight(),
            juce::Justification::centred,
            false);
    }
}

} // namespace gui
