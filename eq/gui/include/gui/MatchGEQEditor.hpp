#pragma once

#include "eq_core/IEqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"
#include "eq_core/IRealtimeSpectrum.hpp"

#include <array>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace gui
{

class ControlBar;
class MatchDrawer;
class EqPanel;
class EqCurveDisplay;
class FrequencyLabels;
class FreqRangeSlider;
class MatchGEQLookAndFeel;

class MatchGEQEditor : public juce::Component
{
public:
    MatchGEQEditor(
        eq_core::IEqModel& model,
        eq_core::IMatchingStatus& status,
        eq_core::IMatchingController& controller,
        juce::AudioParameterFloat& outputGainParam,
        eq_core::IRealtimeSpectrum* spectrum = nullptr);
    ~MatchGEQEditor() override;

    void resized() override;
    void paint(juce::Graphics& g) override;

    std::function<void(int irSize)> onIrSizeChanged;

    void setInitialIrSize(int size, bool pending = false);
    void setDisplayRange(float maxDb);

private:
    void openDrawer();
    void closeDrawer();

    eq_core::IEqModel& model_;
    eq_core::IMatchingStatus& status_;
    eq_core::IMatchingController& controller_;
    const bool graphite_;
    std::unique_ptr<MatchGEQLookAndFeel> lookAndFeel_;
    std::unique_ptr<ControlBar> controlBar_;
    std::unique_ptr<EqCurveDisplay> curveDisplay_;
    std::unique_ptr<FrequencyLabels> freqLabels_;
    std::unique_ptr<FreqRangeSlider> freqRangeSlider_;
    std::unique_ptr<EqPanel> eqPanel_;
    std::unique_ptr<MatchDrawer> matchDrawer_;
    juce::Slider strengthSlider_;
    juce::Slider outputGainSlider_;
    std::unique_ptr<juce::SliderParameterAttachment> outputGainAttachment_;
    juce::ComponentAnimator animator_;
    bool drawerVisible_ = false;
    float correctionLimitDb_ = 6.0f;
    juce::TooltipWindow tooltipWindow_{this, 700};
    std::array<eq_core::Subscription, 5> subscriptions_;
};

} // namespace gui
