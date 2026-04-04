#pragma once

#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class MatchDrawer : public juce::Component, public juce::FileDragAndDropTarget
{
  public:
    MatchDrawer(eq_core::IMatchingStatus &status, eq_core::IMatchingController &controller);

    void resized() override;
    void paint(juce::Graphics &g) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;

  private:
    void updateStatusLabel();

    eq_core::IMatchingStatus &status_;
    eq_core::IMatchingController &controller_;

    juce::TextButton learnButton_{"LEARN"};
    juce::TextButton analyzeButton_{"Analyze"};
    juce::TextButton applyButton_{"Apply"};
    juce::TextButton clearRefButton_{"Clear Ref"};
    juce::TextButton clearCapButton_{"Clear Cap"};
    juce::Label statusLabel_;
    juce::Label refListLabel_;
};

} // namespace gui
