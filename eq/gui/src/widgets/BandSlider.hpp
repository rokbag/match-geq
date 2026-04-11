#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class BandSlider : public juce::Component
{
  public:
    BandSlider(int bandIndex, float frequency);
    ~BandSlider() override { slider_.setLookAndFeel(nullptr); }

    void setGain(float gainDb);
    float getGain() const;
    void setRange(float maxDb);

    std::function<void(float gainDb)> onGainChanged;

    void resized() override;

  private:
    struct SmallFontLF : juce::LookAndFeel_V4
    {
        juce::Font getLabelFont(juce::Label&) override { return juce::Font(juce::FontOptions(11.0f)); }
    };

    SmallFontLF sliderLF_;
    juce::Slider slider_;
    juce::Label freqLabel_;
    int bandIndex_;
};

} // namespace gui
