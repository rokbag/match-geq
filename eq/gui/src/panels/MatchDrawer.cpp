#include "MatchDrawer.hpp"

#include "theme/Colors.hpp"

namespace gui
{

static constexpr int kIrSizes[] = {512, 1024, 2048, 4096, 8192};

static juce::String truncateName(const juce::String& name, int maxChars)
{
    if (name.length() <= maxChars) return name;
    return name.substring(0, maxChars - 1) + juce::String(juce::CharPointer_UTF8("\u2026"));
}

MatchDrawer::MatchDrawer(
    eq_core::IEqModel& model,
    eq_core::IMatchingStatus& status,
    eq_core::IMatchingController& controller)
    : model_(model), status_(status), controller_(controller)
{
    // --- Reference panel ---
    refTitleLabel_.setText("REFERENCE FILES", juce::dontSendNotification);
    refTitleLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    refTitleLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(refTitleLabel_);

    refFilesLabel_.setFont(juce::FontOptions(8.5f));
    refFilesLabel_.setJustificationType(juce::Justification::topLeft);
    refFilesLabel_.setColour(juce::Label::textColourId, colors::kTextPrimary);
    addAndMakeVisible(refFilesLabel_);

    analyzeRefsButton_.onClick = [this]() { controller_.analyzeReferences(); };
    analyzeRefsButton_.setTooltip("Analyze loaded reference files");
    addAndMakeVisible(analyzeRefsButton_);

    clearRefButton_.onClick = [this]()
    {
        controller_.clearReferenceFiles();
        refFilesLabel_.setText("", juce::dontSendNotification);
        refFileNames_.clear();
        updateRefTitle();
        resized();
        repaint();
    };
    clearRefButton_.setTooltip("Clear reference files");
    clearRefButton_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFD45050));
    addAndMakeVisible(clearRefButton_);

    // --- Capture panel ---
    capTitleLabel_.setText("CAPTURE", juce::dontSendNotification);
    capTitleLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    capTitleLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(capTitleLabel_);

    learnButton_.onClick = [this]() { controller_.toggleLearn(); };
    learnButton_.setTooltip("Start / stop capturing audio for analysis");
    addAndMakeVisible(learnButton_);

    statusLabel_.setFont(juce::FontOptions(9.5f));
    statusLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(statusLabel_);

    clearCapButton_.onClick = [this]() { controller_.clearCapture(); };
    clearCapButton_.setTooltip("Clear captured audio");
    clearCapButton_.setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFD45050));
    addAndMakeVisible(clearCapButton_);

    applyButton_.onClick = [this]() { controller_.applyCorrection(); };
    applyButton_.setTooltip("Apply EQ correction based on match result");
    applyButton_.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF0090B0));
    applyButton_.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    addAndMakeVisible(applyButton_);

    // --- IR size ---
    irSizeLabel_.setText("IR:", juce::dontSendNotification);
    irSizeLabel_.setFont(juce::FontOptions(9.5f));
    irSizeLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(irSizeLabel_);

    for (int i = 0; i < 5; ++i)
        irSizeCombo_.addItem(juce::String(kIrSizes[i]), i + 1);
    irSizeCombo_.setSelectedId(4, juce::dontSendNotification); // default 4096
    irSizeCombo_.onChange = [this]()
    {
        int id = irSizeCombo_.getSelectedId();
        if (id >= 1 && id <= 5 && onIrSizeChanged) onIrSizeChanged(kIrSizes[id - 1]);
    };
    addAndMakeVisible(irSizeCombo_);

    // --- Restore state ---
    for (const auto& name : status_.getReferenceFileNames())
        refFileNames_.add(juce::String(name));
    if (!refFileNames_.isEmpty())
    {
        juce::StringArray truncated;
        for (const auto& name : refFileNames_)
            truncated.add(truncateName(name, 35));
        refFilesLabel_.setText(truncated.joinIntoString("\n"), juce::dontSendNotification);
        updateRefTitle();
    }

    // --- Callbacks ---
    updateStatusLabel();
    updateLearnButton();

    juce::Component::SafePointer<MatchDrawer> safeThis(this);

    status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis)
                    {
                        safeThis->updateStatusLabel();
                        safeThis->updateLearnButton();
                    }
                });
        });
}

MatchDrawer::~MatchDrawer()
{
    stopTimer();
}

void MatchDrawer::updateRefTitle()
{
    int n = refFileNames_.size();
    if (n == 0)
        refTitleLabel_.setText("REFERENCE FILES", juce::dontSendNotification);
    else
        refTitleLabel_.setText("REFERENCE FILES (" + juce::String(n) + ")", juce::dontSendNotification);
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
            statusLabel_.setText(
                juce::String(status_.getCapturedDurationSeconds(), 1) + "s captured", juce::dontSendNotification);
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

void MatchDrawer::updateLearnButton()
{
    bool learning = status_.getState() == eq_core::IMatchingStatus::State::Learning;
    if (learning)
    {
        if (!isTimerRunning()) startTimer(500);
    }
    else
    {
        stopTimer();
        learnPulseOn_ = false;
        learnButton_.setColour(juce::TextButton::buttonColourId, colors::kButtonBackground);
    }
    repaint();
}

void MatchDrawer::timerCallback()
{
    learnPulseOn_ = !learnPulseOn_;
    learnButton_.setColour(
        juce::TextButton::buttonColourId, learnPulseOn_ ? colors::kLearnActive : colors::kLearnActive.darker(0.4f));
}

void MatchDrawer::paintDropZone(juce::Graphics& g)
{
    auto b = dropZoneBounds_.toFloat();

    if (isDragActive_)
    {
        g.setColour(colors::kSliderActiveFill.withAlpha(0.25f));
        g.fillRoundedRectangle(b, 4.0f);
        g.setColour(juce::Colour(0xFF00B4D8));
        g.drawRoundedRectangle(b, 4.0f, 1.5f);
        return;
    }

    if (!refFileNames_.isEmpty())
    {
        // Files present — subtle border only
        g.setColour(colors::kSliderBorder);
        g.drawRoundedRectangle(b.reduced(0.5f), 4.0f, 1.0f);
        return;
    }

    // Empty — dashed border + hint text
    auto inner = b.reduced(1.0f);
    float dash[2] = {5.0f, 4.0f};
    g.setColour(colors::kTextSecondary.withAlpha(0.4f));
    g.drawDashedLine({inner.getX(), inner.getY(), inner.getRight(), inner.getY()}, dash, 2, 1.0f);
    g.drawDashedLine({inner.getRight(), inner.getY(), inner.getRight(), inner.getBottom()}, dash, 2, 1.0f);
    g.drawDashedLine({inner.getRight(), inner.getBottom(), inner.getX(), inner.getBottom()}, dash, 2, 1.0f);
    g.drawDashedLine({inner.getX(), inner.getBottom(), inner.getX(), inner.getY()}, dash, 2, 1.0f);

    g.setColour(colors::kTextSecondary.withAlpha(0.5f));
    g.setFont(juce::FontOptions(9.5f));
    g.drawText("Drop audio files here", dropZoneBounds_, juce::Justification::centred);
}

void MatchDrawer::paint(juce::Graphics& g)
{
    // Background gradient
    juce::ColourGradient grad(
        colors::kHeaderTop, 0.0f, 0.0f, colors::kHeaderBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(grad);
    g.fillRect(getLocalBounds());

    // Right border (edge against visualizer)
    g.setColour(colors::kSliderBorder);
    g.drawVerticalLine(getWidth() - 1, 0.0f, static_cast<float>(getHeight()));

    // Section separators
    auto sepColor = colors::kSliderBorder.withAlpha(0.6f);
    float sepL = 10.0f;
    float sepR = static_cast<float>(getWidth() - 10);
    if (separatorY1_ > 0)
    {
        g.setColour(sepColor);
        g.drawHorizontalLine(separatorY1_, sepL, sepR);
    }
    if (separatorY2_ > 0)
    {
        g.setColour(sepColor);
        g.drawHorizontalLine(separatorY2_, sepL, sepR);
    }

    paintDropZone(g);
}

void MatchDrawer::resized()
{
    auto b = getLocalBounds().reduced(10, 8);

    // Build from the bottom up so the reference drop zone gets flex space.

    // --- IR row ---
    auto irRow = b.removeFromBottom(18);
    irSizeCombo_.setBounds(irRow.removeFromRight(72));
    irRow.removeFromRight(4);
    irSizeLabel_.setBounds(irRow.removeFromRight(22));
    b.removeFromBottom(4);

    // --- Apply Match ---
    applyButton_.setBounds(b.removeFromBottom(26));
    b.removeFromBottom(3);

    // --- Section separator 2 ---
    separatorY2_ = b.getBottom();
    b.removeFromBottom(6);

    // --- LEARN | status | Clear — single row ---
    auto learnRow = b.removeFromBottom(22);
    learnButton_.setBounds(learnRow.removeFromLeft(56));
    learnRow.removeFromLeft(4);
    clearCapButton_.setBounds(learnRow.removeFromRight(46));
    learnRow.removeFromRight(4);
    statusLabel_.setBounds(learnRow);
    b.removeFromBottom(3);

    // --- CAPTURE title ---
    capTitleLabel_.setBounds(b.removeFromBottom(14));
    b.removeFromBottom(3);

    // --- Section separator 1 ---
    separatorY1_ = b.getBottom();
    b.removeFromBottom(6);

    // --- Reference section (top down, drop zone gets remaining space) ---
    refTitleLabel_.setBounds(b.removeFromTop(14));
    b.removeFromTop(3);

    // Analyze | Clear — single row at bottom of reference section
    auto refButtons = b.removeFromBottom(22);
    clearRefButton_.setBounds(refButtons.removeFromRight(50));
    refButtons.removeFromRight(4);
    analyzeRefsButton_.setBounds(refButtons.removeFromLeft(70));
    b.removeFromBottom(3);

    dropZoneBounds_ = b;
    refFilesLabel_.setBounds(refFileNames_.isEmpty() ? juce::Rectangle<int>{} : b.reduced(4));
}

void MatchDrawer::setInitialIrSize(int size)
{
    for (int i = 0; i < 5; ++i)
    {
        if (kIrSizes[i] == size)
        {
            irSizeCombo_.setSelectedId(i + 1, juce::dontSendNotification);
            break;
        }
    }
}

// --- Drag and drop ---

bool MatchDrawer::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        auto ext = juce::File(f).getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac") return true;
    }
    return false;
}

void MatchDrawer::fileDragEnter(const juce::StringArray&, int, int)
{
    isDragActive_ = true;
    setMouseCursor(juce::MouseCursor::CopyingCursor);
    repaint();
}

void MatchDrawer::fileDragExit(const juce::StringArray&)
{
    isDragActive_ = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

void MatchDrawer::filesDropped(const juce::StringArray& files, int, int)
{
    isDragActive_ = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);

    for (const auto& f : files)
    {
        auto file = juce::File(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
        {
            controller_.addReferenceFile(file.getFullPathName().toStdString());
            refFileNames_.add(file.getFileName());
        }
    }

    if (!refFileNames_.isEmpty())
    {
        juce::StringArray truncated;
        for (const auto& name : refFileNames_)
            truncated.add(truncateName(name, 35));
        refFilesLabel_.setText(truncated.joinIntoString("\n"), juce::dontSendNotification);
        updateRefTitle();
    }

    resized(); // update drop zone / file list visibility
    repaint();
}

} // namespace gui
