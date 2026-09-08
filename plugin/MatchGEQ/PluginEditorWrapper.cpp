#include "PluginEditorWrapper.hpp"

PluginEditorWrapper::PluginEditorWrapper(PluginProcessor& processor)
    : AudioProcessorEditor(processor)
    , processor_(processor)
    , editor_(
          processor.getEqModel(),
          processor.getMatchingStatus(),
          processor.getMatchingController(),
          processor.getOutputGainParam())
{
    editor_.onIrSizeChanged = [&processor](int size) { processor.setIrSize(size); };
    editor_.setInitialIrSize(processor.getIrSize());
    editor_.setDisplayRange(processor.getMaxCorrectionDb());
    displayedLimitDb_ = processor.getMaxCorrectionDb();
    addAndMakeVisible(editor_);
    setSize(editor_.getWidth(), editor_.getHeight());
    setResizable(true, true);
    setResizeLimits(getWidth() * 5 / 6, getHeight() * 5 / 6, getWidth() * 3 / 2, getHeight() * 3 / 2);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(getWidth()) / static_cast<double>(getHeight()));
    startTimerHz(10);
}

PluginEditorWrapper::~PluginEditorWrapper()
{
    stopTimer();
}

void PluginEditorWrapper::timerCallback()
{
    processor_.refreshEditorState();
    editor_.setInitialIrSize(processor_.getIrSize(), processor_.getIrSize() != processor_.getActiveIrSize());
    if (displayedLimitDb_ != processor_.getMaxCorrectionDb())
    {
        displayedLimitDb_ = processor_.getMaxCorrectionDb();
        editor_.setDisplayRange(displayedLimitDb_);
    }
}

void PluginEditorWrapper::resized()
{
    editor_.setBounds(getLocalBounds());
}
