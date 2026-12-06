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
    refreshIrSize();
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
    refreshIrSize();
    const auto warnings = processor_.matchingStatus_.takeReferenceWarnings();
    if (!warnings.isEmpty())
    {
        referenceWarning_ = juce::AlertWindow::showScopedAsync(
            juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::WarningIcon)
                .withTitle("Skipped references")
                .withMessage(warnings.joinIntoString("\n\n"))
                .withButton("OK")
                .withAssociatedComponent(this),
            nullptr);
    }
    if (displayedLimitDb_ != processor_.getMaxCorrectionDb())
    {
        displayedLimitDb_ = processor_.getMaxCorrectionDb();
        editor_.setDisplayRange(displayedLimitDb_);
    }
}

void PluginEditorWrapper::refreshIrSize()
{
    const auto requested = processor_.getIrSize();
    const auto active = processor_.getActiveIrSize();
    if (requested == displayedIrSize_ && active == displayedActiveIrSize_)
    {
        return;
    }

    displayedIrSize_ = requested;
    displayedActiveIrSize_ = active;
    editor_.setInitialIrSize(active);
    if (requested != active)
    {
        editor_.setInitialIrSize(requested, true);
    }
}

void PluginEditorWrapper::resized()
{
    editor_.setBounds(getLocalBounds());
}
