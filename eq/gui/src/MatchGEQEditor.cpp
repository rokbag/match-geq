#include "gui/MatchGEQEditor.hpp"

#include "panels/ControlBar.hpp"
#include "panels/EqPanel.hpp"
#include "panels/MatchDrawer.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"

namespace gui
{

MatchGEQEditor::MatchGEQEditor(
    eq_core::IEqModel& model,
    eq_core::IMatchingStatus& status,
    eq_core::IMatchingController& controller,
    juce::AudioParameterFloat& outputGainParam)
    : status_(status)
{
    lookAndFeel_ = std::make_unique<MatchGEQLookAndFeel>();
    setLookAndFeel(lookAndFeel_.get());

    controlBar_ = std::make_unique<ControlBar>(model, outputGainParam);
    matchDrawer_ = std::make_unique<MatchDrawer>(status, controller);
    eqPanel_ = std::make_unique<EqPanel>(model);

    addAndMakeVisible(*controlBar_);
    addChildComponent(*matchDrawer_); // hidden initially
    addAndMakeVisible(*eqPanel_);

    controlBar_->onMatchToggled = [this]()
    {
        drawerVisible_ = !drawerVisible_;
        matchDrawer_->setVisible(drawerVisible_);
        resized();
    };

    controlBar_->onIrSizeChanged = [this](int irSize)
    {
        if (onIrSizeChanged) onIrSizeChanged(irSize);
    };

    juce::Component::SafePointer<MatchGEQEditor> safeThis(this);
    status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State state)
        {
            juce::MessageManager::callAsync(
                [safeThis, state]()
                {
                    if (safeThis == nullptr) return;
                    if (state == eq_core::IMatchingStatus::State::Ready)
                        safeThis->eqPanel_->updateSuggestedGains(safeThis->status_.getLastCorrection());
                    else
                        safeThis->eqPanel_->clearSuggestedGains();
                });
        });

    setSize(900, 500);
}

MatchGEQEditor::~MatchGEQEditor()
{
    setLookAndFeel(nullptr);
}

void MatchGEQEditor::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));
}

void MatchGEQEditor::resized()
{
    auto bounds = getLocalBounds();
    controlBar_->setBounds(bounds.removeFromTop(40));

    if (drawerVisible_)
    {
        matchDrawer_->setBounds(bounds.removeFromTop(130));
    }

    eqPanel_->setBounds(bounds);
}

} // namespace gui
