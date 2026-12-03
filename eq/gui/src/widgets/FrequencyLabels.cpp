#include "FrequencyLabels.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"

namespace gui
{

void FrequencyLabels::paint(juce::Graphics& g)
{
    const auto& theme = MatchGEQLookAndFeel::forComponent(*this);
    const auto font = theme.frequencyFont();
    const auto bounds = getLocalBounds();
    g.setFont(font);
    g.setColour(theme.findColour(MatchGEQLookAndFeel::secondaryTextColourId));

    int numBands = static_cast<int>(eq_core::kIsoFrequencies.size());
    float colWidth = static_cast<float>(bounds.getWidth()) / numBands;

    // Skip every other label when columns are too narrow to fit text
    int step = (colWidth < 22.0f) ? 2 : 1;

    for (int i = 0; i < numBands; i += step)
    {
        const auto label = theme.formatBandFrequency(eq_core::kIsoFrequencies[i]);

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
