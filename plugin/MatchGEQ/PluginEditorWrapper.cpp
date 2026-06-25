#include "PluginEditorWrapper.hpp"

PluginEditorWrapper::PluginEditorWrapper(PluginProcessor& processor)
    : AudioProcessorEditor(processor)
    , editor_(
          processor.getEqModel(),
          processor.getMatchingStatus(),
          processor.getMatchingController(),
          processor.getOutputGainParam())
{
    editor_.onIrSizeChanged = [&processor](int size) { processor.setIrSize(size); };
    editor_.setInitialIrSize(processor.getIrSize());
    editor_.setDisplayRange(processor.getMaxCorrectionDb());
    addAndMakeVisible(editor_);
    setSize(editor_.getWidth(), editor_.getHeight());
    setResizable(true, true);
    setResizeLimits(getWidth() * 5 / 6, getHeight() * 5 / 6, getWidth() * 3 / 2, getHeight() * 3 / 2);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(getWidth()) / static_cast<double>(getHeight()));
}

void PluginEditorWrapper::resized()
{
    editor_.setBounds(getLocalBounds());
}
