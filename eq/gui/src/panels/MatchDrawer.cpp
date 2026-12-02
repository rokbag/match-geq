#include "MatchDrawer.hpp"

#include "theme/Colors.hpp"

namespace gui
{

static constexpr int kIrSizes[] = {512, 1024, 2048, 4096, 8192};
static constexpr int kBtnW = 60;
static constexpr int kRowH = 18;
static constexpr int kRowGap = 2;
static constexpr int kXBtnW = 16;
static constexpr int kStereoPowerId = 1;
static constexpr int kAverageLRId = 2;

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
    refTitleLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    refTitleLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(refTitleLabel_);

    analyzeRefsButton_.onClick = [this]() { controller_.analyzeReferences(); };
    analyzeRefsButton_.setTooltip("Analyze loaded reference files");
    addAndMakeVisible(analyzeRefsButton_);

    // --- Capture panel ---
    capTitleLabel_.setText("CAPTURE", juce::dontSendNotification);
    capTitleLabel_.setFont(juce::FontOptions(11.0f, juce::Font::bold));
    capTitleLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(capTitleLabel_);

    learnButton_.onClick = [this]() { controller_.toggleLearn(); };
    learnButton_.setTooltip(
        "Start / stop capture. Minimum 65536 samples (1.49s at 44.1kHz); silence cannot be matched.");
    addAndMakeVisible(learnButton_);

    statusLabel_.setFont(juce::FontOptions(11.0f));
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

    matchModeLabel_.setText("Analysis", juce::dontSendNotification);
    matchModeLabel_.setFont(juce::FontOptions(11.0f));
    matchModeLabel_.setColour(juce::Label::textColourId, colors::kTextSecondary);
    addAndMakeVisible(matchModeLabel_);
    matchModeCombo_.addItem("Stereo Power", kStereoPowerId);
    matchModeCombo_.addItem("Average L/R", kAverageLRId);
    matchModeCombo_.setTooltip(
        "Stereo Power averages channel power before matching. Average L/R averages the two corrections. "
        "Apply Match commits the selected result. Older captures need a new Learn to change modes.");
    matchModeCombo_.onChange = [this]()
    {
        const auto id = matchModeCombo_.getSelectedId();
        if (id == kStereoPowerId) controller_.setMatchMode(eq_core::MatchMode::StereoPower);
        if (id == kAverageLRId) controller_.setMatchMode(eq_core::MatchMode::AverageLR);
    };
    addAndMakeVisible(matchModeCombo_);

    normalizationButton_.setTooltip(
        "Zero reference: Band Median gives each band one vote. Spectral RMS uses total spectral energy.");
    normalizationButton_.onClick = [this]()
    {
        using Method = eq_core::MatchNormalization;
        controller_.setMatchNormalization(
            controller_.getMatchNormalization() == Method::BandMedian ? Method::SpectralRms : Method::BandMedian);
        updateStatusLabel();
    };
    addAndMakeVisible(normalizationButton_);

    // --- IR size ---
    irSizeLabel_.setText("IR:", juce::dontSendNotification);
    irSizeLabel_.setFont(juce::FontOptions(11.0f));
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
    syncReferenceFiles();

    // --- Callbacks ---
    updateStatusLabel();
    updateLearnButton();

    juce::Component::SafePointer<MatchDrawer> safeThis(this);

    statusSubscription_ = status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis)
                    {
                        safeThis->syncReferenceFiles();
                        safeThis->updateStatusLabel();
                        safeThis->updateLearnButton();
                    }
                });
        });
}

MatchDrawer::~MatchDrawer()
{
    statusSubscription_.disconnect();
    stopTimer();
}

void MatchDrawer::updateRefTitle()
{
    refTitleLabel_.setTooltip("Up to five reference files. Each needs at least 65536 samples of non-silent audio.");
    int n = refFileNames_.size();
    if (n == 0)
        refTitleLabel_.setText("REFERENCE FILES", juce::dontSendNotification);
    else
        refTitleLabel_.setText("REFERENCE FILES (" + juce::String(n) + "/5)", juce::dontSendNotification);
}

void MatchDrawer::syncReferenceFiles()
{
    juce::StringArray names;
    for (const auto& name : status_.getReferenceFileNames())
        names.add(juce::String(name));
    if (names == refFileNames_) return;
    refFileNames_ = std::move(names);
    updateRefTitle();
    rebuildRefFileRows();
    resized();
    repaint();
}

void MatchDrawer::rebuildRefFileRows()
{
    for (auto& row : refFileRows_)
    {
        removeChildComponent(row.label.get());
        removeChildComponent(row.removeBtn.get());
    }
    refFileRows_.clear();

    for (int i = 0; i < refFileNames_.size(); ++i)
    {
        RefFileRow row;

        row.label = std::make_unique<juce::Label>();
        row.label->setText(truncateName(refFileNames_[i], 28), juce::dontSendNotification);
        row.label->setFont(juce::FontOptions(10.0f));
        row.label->setColour(juce::Label::textColourId, colors::kTextPrimary);
        row.label->setJustificationType(juce::Justification::centredLeft);
        addAndMakeVisible(*row.label);

        row.removeBtn = std::make_unique<juce::TextButton>();
        row.removeBtn->setButtonText(juce::String(juce::CharPointer_UTF8("\xc3\x97")));
        row.removeBtn->setTooltip("Remove this file");
        row.removeBtn->setColour(juce::TextButton::textColourOffId, colors::kTextSecondary);

        juce::Component::SafePointer<MatchDrawer> safeThis(this);
        row.removeBtn->onClick = [safeThis, i]()
        {
            juce::MessageManager::callAsync(
                [safeThis, i]()
                {
                    if (safeThis) safeThis->removeRefFile(i);
                });
        };
        addAndMakeVisible(*row.removeBtn);

        refFileRows_.push_back(std::move(row));
    }
}

void MatchDrawer::removeRefFile(int index)
{
    if (index < 0 || index >= refFileNames_.size()) return;
    controller_.removeReferenceFile(index);
    syncReferenceFiles();
}

void MatchDrawer::updateStatusLabel()
{
    using State = eq_core::IMatchingStatus::State;
    const auto state = status_.getState();
    matchModeCombo_.setSelectedId(
        controller_.getMatchMode() == eq_core::MatchMode::AverageLR ? kAverageLRId : kStereoPowerId,
        juce::dontSendNotification);
    normalizationButton_.setButtonText(
        controller_.getMatchNormalization() == eq_core::MatchNormalization::SpectralRms ? "Zero: RMS" : "Zero: Median");
    applyButton_.setEnabled(state == State::Ready);
    analyzeRefsButton_.setEnabled(
        status_.getReferenceFileCount() > 0 && state != State::Learning && state != State::Analyzing);
    statusLabel_.setTooltip(
        state == State::Error ? "Capture and every reference need at least 65536 samples of non-silent audio. Check "
                                "short, silent or unreadable files, then analyze again."
                              : "");
    switch (state)
    {
        case State::Idle:
            statusLabel_.setText("Idle", juce::dontSendNotification);
            break;
        case State::Learning:
            statusLabel_.setText("Learning...", juce::dontSendNotification);
            break;
        case State::Captured:
            if (controller_.needsStereoCapture())
            {
                statusLabel_.setText("Learn again", juce::dontSendNotification);
                statusLabel_.setTooltip(
                    "This session saved a mono spectrum. Capture the target again to use stereo matching.");
            }
            else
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
            statusLabel_.setText("Check audio", juce::dontSendNotification);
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
    g.setFont(juce::FontOptions(11.0f));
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
    irRow.removeFromRight(8);
    normalizationButton_.setBounds(irRow);
    b.removeFromBottom(4);

    // --- Apply Match ---
    applyButton_.setBounds(b.removeFromBottom(26));
    b.removeFromBottom(3);

    auto matchModeRow = b.removeFromBottom(22);
    matchModeLabel_.setBounds(matchModeRow.removeFromLeft(55));
    matchModeCombo_.setBounds(matchModeRow);
    b.removeFromBottom(3);

    // --- Section separator 2 ---
    separatorY2_ = b.getBottom();
    b.removeFromBottom(6);

    // --- LEARN | status | Clear — single row, uniform button widths ---
    auto learnRow = b.removeFromBottom(22);
    learnButton_.setBounds(learnRow.removeFromLeft(kBtnW));
    learnRow.removeFromLeft(4);
    clearCapButton_.setBounds(learnRow.removeFromRight(kBtnW));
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

    // Analyze — single button at bottom of reference section
    auto refButtons = b.removeFromBottom(22);
    analyzeRefsButton_.setBounds(refButtons.removeFromLeft(kBtnW));
    b.removeFromBottom(3);

    dropZoneBounds_ = b;

    // Lay out per-file rows inside drop zone
    auto rowArea = b.reduced(4, 2);
    for (auto& row : refFileRows_)
    {
        if (rowArea.getHeight() < kRowH) break;
        auto rowBounds = rowArea.removeFromTop(kRowH);
        rowArea.removeFromTop(kRowGap);
        row.removeBtn->setBounds(rowBounds.removeFromRight(kXBtnW));
        rowBounds.removeFromRight(2);
        row.label->setBounds(rowBounds);
    }
}

void MatchDrawer::setInitialIrSize(int size, bool pending)
{
    irSizeLabel_.setText(pending ? "IR*:" : "IR:", juce::dontSendNotification);
    irSizeCombo_.setTooltip(
        pending ? "IR change pending: stop playback or reprepare the plugin to apply the new latency."
                : "IR partition size and latency in samples; not automatable during playback.");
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

    bool rejected = false;
    for (const auto& f : files)
    {
        auto file = juce::File(f);
        auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
        {
            const int previousCount = status_.getReferenceFileCount();
            controller_.addReferenceFile(file.getFullPathName().toStdString());
            rejected = rejected || status_.getReferenceFileCount() == previousCount;
        }
    }

    syncReferenceFiles();
    updateStatusLabel();
    if (rejected)
    {
        refTitleLabel_.setText("REFERENCE FILES (5/5 - LIMIT)", juce::dontSendNotification);
        refTitleLabel_.setTooltip(
            "Maximum five reference files. Extra files were not added; remove a file to make room.");
    }
    repaint();
}

} // namespace gui
