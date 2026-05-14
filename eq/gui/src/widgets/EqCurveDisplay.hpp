#pragma once

#include "eq_core/BandParameters.hpp"
#include "eq_core/IRealtimeSpectrum.hpp"
#include "eq_core/FreqEnvelope.hpp"

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include <span>

namespace gui
{

class EqCurveDisplay : public juce::Component, private juce::Timer
{
public:
    void updateGains(std::span<const float> gains);
    void updateStrength(float strength);
    void updateFreqRange(float lowBand, float highBand);
    void updateSuggestedGains(std::span<const float> gains);
    void clearSuggestedGains();
    void updateRefBands(std::span<const float> bands);
    void clearRefBands();
    void setDisplayRange(float maxDb);

    // Pass nullptr to disable spectrum overlay; non-null starts 30 Hz repaint timer.
    void setRealtimeSpectrum(eq_core::IRealtimeSpectrum* spectrum);

    // Enable/disable 3 dB/octave tilt (relative to 1 kHz) on spectrum and reference curve.
    void setTiltEnabled(bool enabled);

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;

    std::array<float, eq_core::kNumBands> gains_{};
    std::array<float, eq_core::kNumBands> suggestedGains_{};
    std::array<float, eq_core::kNumBands> refBands_{};
    bool hasSuggested_ = false;
    bool hasRef_ = false;
    float strength_ = 1.0f;
    float freqLowBand_ = 0.0f;
    float freqHighBand_ = static_cast<float>(eq_core::kNumBands - 1);
    float displayRange_ = 6.0f;
    bool tiltEnabled_ = true;
    eq_core::IRealtimeSpectrum* spectrum_ = nullptr;
};

} // namespace gui
