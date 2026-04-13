#pragma once

#include "eq_core/IEqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gui
{

class MatchDrawer : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    MatchDrawer(eq_core::IEqModel& model, eq_core::IMatchingStatus& status, eq_core::IMatchingController& controller);

    void resized() override;
    void paint(juce::Graphics& g) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    void updateStatusLabel();

    bool isDragActive_ = false;
    juce::StringArray refFileNames_;
    eq_core::IEqModel& model_;
    eq_core::IMatchingStatus& status_;
    eq_core::IMatchingController& controller_;

    // Reference files panel (left)
    juce::Label refTitleLabel_;
    juce::Label refFilesLabel_;
    juce::TextButton analyzeRefsButton_{"Analyze Refs"};
    juce::TextButton clearRefButton_{"Clear Ref"};

    // Capture panel (right)
    juce::Label capTitleLabel_;
    juce::TextButton learnButton_{"LEARN"};
    juce::Label statusLabel_;
    juce::TextButton clearCapButton_{"Clear Cap"};
    juce::TextButton applyButton_{"Apply"};

    // Strength (bottom)
    juce::Label strengthLabel_;
    juce::Slider strengthSlider_;
};

} // namespace gui
