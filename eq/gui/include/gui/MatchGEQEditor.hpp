#pragma once

#include "eq_core/IEqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace gui
{

class ControlBar;
class MatchDrawer;
class EqPanel;
class MatchGEQLookAndFeel;

class MatchGEQEditor : public juce::Component
{
public:
    MatchGEQEditor(
        eq_core::IEqModel& model,
        eq_core::IMatchingStatus& status,
        eq_core::IMatchingController& controller,
        juce::AudioParameterFloat& outputGainParam);
    ~MatchGEQEditor() override;

    void resized() override;
    void paint(juce::Graphics& g) override;

    std::function<void(int irSize)> onIrSizeChanged;

private:
    eq_core::IMatchingStatus& status_;
    std::unique_ptr<MatchGEQLookAndFeel> lookAndFeel_;
    std::unique_ptr<ControlBar> controlBar_;
    std::unique_ptr<MatchDrawer> matchDrawer_;
    std::unique_ptr<EqPanel> eqPanel_;
    bool drawerVisible_ = false;
};

} // namespace gui
