#pragma once

#include "eq_core/IEqModel.hpp"
#include "eq_core/IMatchingController.hpp"
#include "eq_core/IMatchingStatus.hpp"

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace gui
{

class MatchDrawer : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    MatchDrawer(eq_core::IEqModel& model, eq_core::IMatchingStatus& status, eq_core::IMatchingController& controller);
    ~MatchDrawer() override;

    void resized() override;
    void paint(juce::Graphics& g) override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray& files, int x, int y) override;
    void fileDragExit(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    std::function<void(int irSize)> onIrSizeChanged;

    void setInitialIrSize(int size, bool pending = false);

private:
    void syncReferenceFiles();
    void updateStatusLabel();
    void updateLearnButton();
    void updateRefTitle();
    void paintDropZone(juce::Graphics& g);
    void timerCallback() override;

    void rebuildRefFileRows();
    void removeRefFile(int index);

    struct RefFileRow
    {
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::TextButton> removeBtn;
    };

    bool isDragActive_ = false;
    bool learnPulseOn_ = false;
    int separatorY1_ = 0;
    int separatorY2_ = 0;
    juce::Rectangle<int> dropZoneBounds_;
    juce::StringArray refFileNames_;
    std::vector<RefFileRow> refFileRows_;

    eq_core::IEqModel& model_;
    eq_core::IMatchingStatus& status_;
    eq_core::IMatchingController& controller_;

    // Reference panel
    juce::Label refTitleLabel_;
    juce::TextButton analyzeRefsButton_{"Analyze"};

    // Capture panel
    juce::Label capTitleLabel_;
    juce::TextButton learnButton_{"LEARN"};
    juce::Label statusLabel_;
    juce::TextButton clearCapButton_{"Clear"};
    juce::TextButton applyButton_{"Apply Match"};

    // Controls
    juce::Label irSizeLabel_;
    juce::ComboBox irSizeCombo_;
    juce::Label matchModeLabel_;
    juce::ComboBox matchModeCombo_;
    juce::TextButton normalizationButton_;
    eq_core::Subscription statusSubscription_;
};

} // namespace gui
