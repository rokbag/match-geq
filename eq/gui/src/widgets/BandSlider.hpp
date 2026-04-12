#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class BandSlider : public juce::Component
{
public:
    BandSlider(int bandIndex, float frequency);

    void setGain(float gainDb);
    float getGain() const;
    void setRange(float maxDb);
    float getYForGain(float gainDb) const;

    std::function<void(float gainDb)> onGainChanged;

    void resized() override;

private:
    juce::Slider slider_;
    juce::Label freqLabel_;
    int bandIndex_;
};

} // namespace gui
