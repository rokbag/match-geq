#include "gui/MatchGEQEditor.hpp"

#include "panels/ControlBar.hpp"
#include "panels/EqPanel.hpp"
#include "panels/MatchDrawer.hpp"

namespace gui
{

MatchGEQEditor::MatchGEQEditor(eq_core::IEqModel &model, eq_core::IMatchingStatus &status,
                               eq_core::IMatchingController &controller)
{
    controlBar_ = std::make_unique<ControlBar>(model);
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
        if (onIrSizeChanged)
            onIrSizeChanged(irSize);
    };

    setSize(900, 500);
}

MatchGEQEditor::~MatchGEQEditor() = default;

void MatchGEQEditor::resized()
{
    auto bounds = getLocalBounds();
    controlBar_->setBounds(bounds.removeFromTop(40));

    if (drawerVisible_)
    {
        matchDrawer_->setBounds(bounds.removeFromTop(110));
    }

    eqPanel_->setBounds(bounds);
}

} // namespace gui
