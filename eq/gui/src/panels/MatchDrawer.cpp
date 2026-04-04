#include "MatchDrawer.hpp"

namespace gui
{

MatchDrawer::MatchDrawer(eq_core::IMatchingStatus &status, eq_core::IMatchingController &controller)
    : status_(status), controller_(controller)
{
    learnButton_.onClick = [this]() { controller_.toggleLearn(); };
    analyzeButton_.onClick = [this]() { controller_.analyze(); };
    applyButton_.onClick = [this]() { controller_.applyCorrection(); };
    clearRefButton_.onClick = [this]()
    {
        controller_.clearReferenceFiles();
        refListLabel_.setText("", juce::dontSendNotification);
    };
    clearCapButton_.onClick = [this]() { controller_.clearCapture(); };

    addAndMakeVisible(learnButton_);
    addAndMakeVisible(analyzeButton_);
    addAndMakeVisible(applyButton_);
    addAndMakeVisible(clearRefButton_);
    addAndMakeVisible(clearCapButton_);
    addAndMakeVisible(statusLabel_);
    addAndMakeVisible(refListLabel_);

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
        statusLabel_.setText(juce::String(status_.getCapturedDurationSeconds(), 1) + "s captured",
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
    for (const auto &f : files)
    {
        auto file = juce::File(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
        {
            controller_.addReferenceFile(file.getFullPathName().toStdString());
        }
    }
    refListLabel_.setText(juce::String(status_.getReferenceFileCount()) + " ref file(s)",
                          juce::dontSendNotification);
}

void MatchDrawer::paint(juce::Graphics &g)
{
    g.fillAll(getLookAndFeel().findColour(juce::ResizableWindow::backgroundColourId).darker(0.2f));
    g.setColour(juce::Colours::grey);
    g.drawRect(getLocalBounds());
}

void MatchDrawer::resized()
{
    auto bounds = getLocalBounds().reduced(8);
    auto topRow = bounds.removeFromTop(30);
    refListLabel_.setBounds(topRow.removeFromLeft(200));
    clearRefButton_.setBounds(topRow.removeFromRight(80));

    bounds.removeFromTop(4);
    auto midRow = bounds.removeFromTop(30);
    learnButton_.setBounds(midRow.removeFromLeft(80));
    statusLabel_.setBounds(midRow.removeFromLeft(150));
    clearCapButton_.setBounds(midRow.removeFromRight(80));

    bounds.removeFromTop(4);
    auto botRow = bounds.removeFromTop(30);
    analyzeButton_.setBounds(botRow.removeFromLeft(80));
    applyButton_.setBounds(botRow.removeFromLeft(80));
}

} // namespace gui
