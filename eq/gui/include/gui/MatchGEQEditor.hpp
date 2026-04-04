#pragma once

#include "eq_core/IEqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>

namespace gui
{

class ControlBar;
class MatchDrawer;
class EqPanel;

class MatchGEQEditor : public juce::Component
{
  public:
    MatchGEQEditor(eq_core::IEqModel &model, eq_core::IMatchingStatus &status,
                   eq_core::IMatchingController &controller);
    ~MatchGEQEditor() override;

    void resized() override;

    std::function<void(int irSize)> onIrSizeChanged;

  private:
    std::unique_ptr<ControlBar> controlBar_;
    std::unique_ptr<MatchDrawer> matchDrawer_;
    std::unique_ptr<EqPanel> eqPanel_;
    bool drawerVisible_ = false;
};

} // namespace gui
