#include "MatchDrawer.hpp"

namespace gui
{

MatchDrawer::MatchDrawer(eq_core::IMatchingStatus &status, eq_core::IMatchingController &controller)
    : status_(status), controller_(controller)
{
    // Reference files panel
    refTitleLabel_.setText("Reference Files", juce::dontSendNotification);
    refTitleLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    addAndMakeVisible(refTitleLabel_);

    refFilesLabel_.setFont(juce::FontOptions(10.0f));
    refFilesLabel_.setJustificationType(juce::Justification::topLeft);
    addAndMakeVisible(refFilesLabel_);

    analyzeRefsButton_.onClick = [this]() { controller_.analyzeReferences(); };
    addAndMakeVisible(analyzeRefsButton_);

    clearRefButton_.onClick = [this]()
    {
        controller_.clearReferenceFiles();
        refFilesLabel_.setText("", juce::dontSendNotification);
        refFileNames_.clear();
    };
    addAndMakeVisible(clearRefButton_);

    // Capture panel
    capTitleLabel_.setText("Capture", juce::dontSendNotification);
    capTitleLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    addAndMakeVisible(capTitleLabel_);

    learnButton_.onClick = [this]() { controller_.toggleLearn(); };
    addAndMakeVisible(learnButton_);

    addAndMakeVisible(statusLabel_);

    clearCapButton_.onClick = [this]() { controller_.clearCapture(); };
    addAndMakeVisible(clearCapButton_);

    applyButton_.onClick = [this]() { controller_.applyCorrection(); };
    addAndMakeVisible(applyButton_);

    updateStatusLabel();

    juce::Component::SafePointer<MatchDrawer> safeThis(this);
    status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis)
                        safeThis->updateStatusLabel();
                });
        });
}

void MatchDrawer::updateStatusLabel()
{
    using State = eq_core::IMatchingStatus::State;
    switch (status_.getState())
    {
    case State::Idle:
        statusLabel_.setText("Idle", juce::dontSendNotification);
        break;
    case State::Learning:
        statusLabel_.setText("Learning...", juce::dontSendNotification);
        break;
    case State::Captured:
        statusLabel_.setText(juce::String(status_.getCapturedDurationSeconds(), 1) + "s — add refs",
                             juce::dontSendNotification);
        break;
    case State::Analyzing:
        statusLabel_.setText("Analyzing...", juce::dontSendNotification);
        break;
    case State::Ready:
        statusLabel_.setText("Ready", juce::dontSendNotification);
        break;
    case State::Error:
        statusLabel_.setText("Error", juce::dontSendNotification);
        break;
    }
}

void MatchDrawer::fileDragEnter(const juce::StringArray &, int, int)
{
    isDragActive_ = true;
    setMouseCursor(juce::MouseCursor::CopyingCursor);
    repaint();
}

void MatchDrawer::fileDragExit(const juce::StringArray &)
{
    isDragActive_ = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

bool MatchDrawer::isInterestedInFileDrag(const juce::StringArray &files)
{
    for (const auto &f : files)
    {
        auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
            return true;
    }
    return false;
}

void MatchDrawer::filesDropped(const juce::StringArray &files, int, int)
{
    isDragActive_ = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();

    for (const auto &f : files)
    {
        auto file = juce::File(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
        {
            controller_.addReferenceFile(file.getFullPathName().toStdString());
            refFileNames_.add(file.getFileName());
        }
    }

    refFilesLabel_.setText(refFileNames_.joinIntoString("\n"), juce::dontSendNotification);
}

void MatchDrawer::paint(juce::Graphics &g)
{
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId).darker(0.2f));

    if (isDragActive_)
    {
        g.setColour(juce::Colours::cornflowerblue.withAlpha(0.4f));
        g.fillRect(getLocalBounds());
        g.setColour(juce::Colours::cornflowerblue);
        g.drawRect(getLocalBounds(), 2);
    }
    else
    {
        // Divider between panels
        g.setColour(juce::Colours::grey.withAlpha(0.4f));
        g.drawVerticalLine(getWidth() / 2, 4.0f, static_cast<float>(getHeight() - 4));
        g.setColour(juce::Colours::grey);
        g.drawRect(getLocalBounds());
    }
}

void MatchDrawer::resized()
{
    auto bounds = getLocalBounds().reduced(6);
    auto leftPanel = bounds.removeFromLeft(bounds.getWidth() / 2).reduced(2, 0);
    auto rightPanel = bounds.reduced(2, 0);

    // Left: Reference Files
    refTitleLabel_.setBounds(leftPanel.removeFromTop(18));
    leftPanel.removeFromTop(2);
    auto leftBottom = leftPanel.removeFromBottom(26);
    clearRefButton_.setBounds(leftBottom.removeFromRight(70));
    analyzeRefsButton_.setBounds(leftBottom.removeFromRight(90));
    refFilesLabel_.setBounds(leftPanel);

    // Right: Capture
    capTitleLabel_.setBounds(rightPanel.removeFromTop(18));
    rightPanel.removeFromTop(2);
    auto captureRow = rightPanel.removeFromTop(26);
    learnButton_.setBounds(captureRow.removeFromLeft(70));
    captureRow.removeFromLeft(4);
    clearCapButton_.setBounds(captureRow.removeFromRight(70));
    statusLabel_.setBounds(captureRow);
    rightPanel.removeFromTop(4);
    applyButton_.setBounds(rightPanel.removeFromTop(26).removeFromLeft(70));
}

} // namespace gui
