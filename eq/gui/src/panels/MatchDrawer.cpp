#include "MatchDrawer.hpp"

#include "theme/Colors.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"

namespace gui
{

static constexpr int kIrSizes[] = {512, 1024, 2048, 4096, 8192};
static constexpr int kBtnW = 60;
static constexpr int kRowH = 18;
static constexpr int kRowGap = 2;
static constexpr int kXBtnW = 16;
static constexpr int kStereoPowerId = 1;
static constexpr int kAverageLRId = 2;
static constexpr int kMaxReferenceFiles = 5;
static constexpr int kPopupPadding = 8;
static constexpr int kGraphiteRowHeight = 27;

static juce::String truncateName(const juce::String& name, int maxChars)
{
    if (name.length() <= maxChars)
    {
        return name;
    }
    return name.substring(0, maxChars - 1) + juce::String(juce::CharPointer_UTF8("\u2026"));
}

MatchDrawer::MatchDrawer(
    eq_core::IEqModel&,
    eq_core::IMatchingStatus& status,
    eq_core::IMatchingController& controller,
    bool graphite)
    : status_(status), controller_(controller), graphite_(graphite)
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
        if (id == kStereoPowerId)
        {
            controller_.setMatchMode(eq_core::MatchMode::StereoPower);
        }
        if (id == kAverageLRId)
        {
            controller_.setMatchMode(eq_core::MatchMode::AverageLR);
        }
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
    {
        irSizeCombo_.addItem(juce::String(kIrSizes[i]), i + 1);
    }
    irSizeCombo_.setSelectedId(4, juce::dontSendNotification); // default 4096
    irSizeCombo_.onChange = [this]()
    {
        int id = irSizeCombo_.getSelectedId();
        if (id >= 1 && id <= 5 && onIrSizeChanged)
        {
            onIrSizeChanged(kIrSizes[id - 1]);
        }
    };
    addAndMakeVisible(irSizeCombo_);

    if (graphite_)
    {
        configureGraphite();
    }

    // --- Restore state ---
    syncReferenceFiles();
    updateRefTitle();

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

void MatchDrawer::configureGraphite()
{
    using namespace colors::graphite;
    setWantsKeyboardFocus(true);
    addAndMakeVisible(referencesButton_);
    referencesButton_.setComponentID("match-references");
    referencesButton_.onClick = [this]() { setPopup(popup_ == Popup::References ? Popup::None : Popup::References); };

    referenceHint_.setFont(juce::FontOptions(14.0f, juce::Font::italic));
    referenceCount_.setFont(juce::FontOptions(17.0f));
    referenceCount_.setJustificationType(juce::Justification::centredRight);
    for (auto* label : {&referenceHint_, &referenceCount_})
    {
        label->setColour(juce::Label::textColourId, kSecondary);
        label->setInterceptsMouseClicks(false, false);
        referencesButton_.addAndMakeVisible(*label);
    }

    for (auto* popup : {&referencesPopup_, &settingsPopup_})
    {
        popup->setComponentID("match-popup");
        addChildComponent(*popup);
    }
    referencesPopup_.addAndMakeVisible(emptyReferences_);
    emptyReferences_.setText("Drop audio files on References", juce::dontSendNotification);
    emptyReferences_.setColour(juce::Label::textColourId, kSecondary);
    emptyReferences_.setFont(juce::FontOptions(13.0f));

    matchModeCombo_.setVisible(false);
    normalizationButton_.setVisible(false);
    refTitleLabel_.setVisible(false);
    capTitleLabel_.setVisible(false);
    matchModeLabel_.setText("Stereo match", juce::dontSendNotification);
    levelReferenceLabel_.setText("Level reference", juce::dontSendNotification);
    for (auto* label : {&matchModeLabel_, &levelReferenceLabel_, &irSizeLabel_, &irSizeState_})
    {
        settingsPopup_.addAndMakeVisible(*label);
        label->setFont(juce::FontOptions(13.0f));
        label->setColour(juce::Label::textColourId, kSecondary);
    }
    irSizeState_.setVisible(false);
    irSizeState_.setJustificationType(juce::Justification::centredRight);
    settingsPopup_.addAndMakeVisible(irSizeCombo_);
    irSizeCombo_.setColour(juce::ComboBox::backgroundColourId, kMetalDark);
    irSizeCombo_.setColour(juce::ComboBox::outlineColourId, kEdge);
    irSizeCombo_.setColour(juce::ComboBox::textColourId, kText);
    irSizeCombo_.setColour(juce::ComboBox::arrowColourId, kSecondary);

    for (auto* button : {&combineLevelsButton_, &averageEqButton_, &typicalBandButton_, &overallEnergyButton_})
    {
        settingsPopup_.addAndMakeVisible(*button);
        button->setComponentID("match-option");
        button->setColour(juce::TextButton::buttonOnColourId, kMetalDark);
        button->setColour(juce::TextButton::textColourOnId, kText);
    }
    combineLevelsButton_.onClick = [this]()
    {
        controller_.setMatchMode(eq_core::MatchMode::StereoPower);
        updateStatusLabel();
    };
    averageEqButton_.onClick = [this]()
    {
        controller_.setMatchMode(eq_core::MatchMode::AverageLR);
        updateStatusLabel();
    };
    typicalBandButton_.onClick = [this]()
    {
        controller_.setMatchNormalization(eq_core::MatchNormalization::BandMedian);
        updateStatusLabel();
    };
    overallEnergyButton_.onClick = [this]()
    {
        controller_.setMatchNormalization(eq_core::MatchNormalization::SpectralRms);
        updateStatusLabel();
    };

    applyButton_.setComponentID("match-apply");
    clearCapButton_.removeColour(juce::TextButton::textColourOffId);
    applyButton_.removeColour(juce::TextButton::buttonColourId);
    applyButton_.removeColour(juce::TextButton::textColourOffId);
    statusLabel_.setFont(juce::FontOptions(17.0f));
    statusLabel_.setColour(juce::Label::textColourId, kText);
}

void MatchDrawer::setPopup(Popup popup)
{
    popup_ = popup;
    referencesPopup_.setVisible(popup == Popup::References);
    settingsPopup_.setVisible(popup == Popup::Settings);
    if (popup == Popup::None)
    {
        return;
    }

    auto& surface = popup == Popup::References ? referencesPopup_ : settingsPopup_;
    surface.toFront(false);
    if (isShowing())
    {
        grabKeyboardFocus();
    }
}

void MatchDrawer::toggleSettings()
{
    setPopup(popup_ == Popup::Settings ? Popup::None : Popup::Settings);
}

bool MatchDrawer::hitTest(int x, int y)
{
    return !graphite_ || stripBounds_.contains(x, y) ||
        (popup_ == Popup::References && referencesPopup_.getBounds().contains(x, y)) ||
        (popup_ == Popup::Settings && settingsPopup_.getBounds().contains(x, y));
}

void MatchDrawer::mouseDown(const juce::MouseEvent& event)
{
    if (popup_ == Popup::None || event.eventComponent->getComponentID() == "match-settings")
    {
        return;
    }
    const auto position = event.getEventRelativeTo(this).getPosition();
    const auto& surface = popup_ == Popup::References ? referencesPopup_ : settingsPopup_;
    if (!surface.getBounds().contains(position) && !dropZoneBounds_.contains(position))
    {
        setPopup(Popup::None);
    }
}

bool MatchDrawer::keyPressed(const juce::KeyPress& key)
{
    if (popup_ == Popup::None || key != juce::KeyPress::escapeKey)
    {
        return false;
    }
    setPopup(Popup::None);
    return true;
}

void MatchDrawer::layoutGraphite()
{
    stripBounds_ = getLocalBounds().removeFromTop(kGraphiteStripHeight);
    auto row = stripBounds_.reduced(12, 8);
    const int width = row.getWidth();
    constexpr int kControlGap = 9;
    constexpr int kGroupGap = 22;
    referencesButton_.setBounds(row.removeFromLeft(width * 32 / 100));
    dropZoneBounds_ = referencesButton_.getBounds();
    auto referenceContent = referencesButton_.getLocalBounds().reduced(12, 0).withTrimmedRight(20).translated(0, -1);
    referenceCount_.setBounds(referenceContent.removeFromRight(56));
    referenceHint_.setBounds(referenceContent.withTrimmedTop(18).withTrimmedBottom(3));
    row.removeFromLeft(kControlGap);
    analyzeRefsButton_.setBounds(row.removeFromLeft(width * 9 / 100));
    row.removeFromLeft(kGroupGap);
    learnButton_.setBounds(row.removeFromLeft(width * 9 / 100));
    applyButton_.setBounds(row.removeFromRight(width * 18 / 100));
    row.removeFromRight(kGroupGap);
    clearCapButton_.setBounds(row.removeFromRight(width * 8 / 100));
    statusLabel_.setBounds(row.withTrimmedLeft(23).withTrimmedRight(kControlGap).translated(0, -1));

    referencesPopup_.setBounds(
        dropZoneBounds_.getX(),
        stripBounds_.getBottom(),
        dropZoneBounds_.getWidth(),
        2 * kPopupPadding + kMaxReferenceFiles * kGraphiteRowHeight);
    auto fileRows = referencesPopup_.getLocalBounds().reduced(kPopupPadding);
    emptyReferences_.setBounds(fileRows.withHeight(kGraphiteRowHeight));
    for (auto& file : refFileRows_)
    {
        auto fileRow = fileRows.removeFromTop(kGraphiteRowHeight);
        file.removeBtn->setBounds(fileRow.removeFromRight(kGraphiteRowHeight));
        file.label->setBounds(fileRow);
    }

    constexpr int kSettingsWidth = 454;
    constexpr int kSettingsRowHeight = 32;
    settingsPopup_.setBounds(8, stripBounds_.getBottom(), kSettingsWidth, 2 * kPopupPadding + 3 * kSettingsRowHeight);
    auto settings = settingsPopup_.getLocalBounds().reduced(kPopupPadding);
    auto stereo = settings.removeFromTop(kSettingsRowHeight);
    auto level = settings.removeFromTop(kSettingsRowHeight);
    constexpr int kSettingsLabelWidth = 107;
    matchModeLabel_.setBounds(stereo.removeFromLeft(kSettingsLabelWidth));
    combineLevelsButton_.setBounds(stereo.removeFromLeft(stereo.getWidth() / 2));
    averageEqButton_.setBounds(stereo);
    levelReferenceLabel_.setBounds(level.removeFromLeft(kSettingsLabelWidth));
    typicalBandButton_.setBounds(level.removeFromLeft(level.getWidth() / 2));
    overallEnergyButton_.setBounds(level);
    irSizeLabel_.setBounds(settings.removeFromLeft(kSettingsLabelWidth));
    irSizeCombo_.setBounds(settings.removeFromLeft(86).reduced(2, 5));
    irSizeState_.setBounds(settings);
}

void MatchDrawer::paintGraphite(juce::Graphics& g)
{
    using namespace colors::graphite;
    MatchGEQLookAndFeel::drawGraphitePanel(g, stripBounds_.withTrimmedBottom(2));

    const auto separator = stripBounds_.reduced(0, 11).toFloat();
    g.setColour(kSecondary.withAlpha(0.46f));
    for (auto* button : {&learnButton_, &applyButton_})
    {
        g.drawVerticalLine(button->getX() - 11, separator.getY(), separator.getBottom());
    }

    const auto state = status_.getState();
    using State = eq_core::IMatchingStatus::State;
    g.setColour(
        state == State::Learning || state == State::Error ? colors::kLearnActive.darker(0.27f)
            : state == State::Idle                        ? kSecondary.withAlpha(0.5f)
                                                          : kAccent);
    const auto& label = statusLabel_.getBounds();
    g.fillEllipse(static_cast<float>(label.getX() - 12), static_cast<float>(label.getCentreY() - 4), 7.0f, 7.0f);
}

void MatchDrawer::updateRefTitle()
{
    const auto count = refFileNames_.size();
    if (graphite_)
    {
        const auto capacity = juce::String(count) + "/" + juce::String(kMaxReferenceFiles);
        const bool full = count >= kMaxReferenceFiles;
        referenceCount_.setText(capacity, juce::dontSendNotification);
        referenceHint_.setText(full ? "Reference limit reached" : "Drop audio files here", juce::dontSendNotification);
        referencesButton_.setTooltip(
            capacity + (full ? " files. Remove a file to make room." : " files. Drop WAV, AIFF or FLAC audio here."));
        emptyReferences_.setVisible(count == 0);
        return;
    }

    refTitleLabel_.setTooltip("Up to five reference files. Each needs at least 65536 samples of non-silent audio.");
    int n = refFileNames_.size();
    if (n == 0)
    {
        refTitleLabel_.setText("REFERENCE FILES", juce::dontSendNotification);
    }
    else
    {
        refTitleLabel_.setText("REFERENCE FILES (" + juce::String(n) + "/5)", juce::dontSendNotification);
    }
}

void MatchDrawer::syncReferenceFiles()
{
    juce::StringArray names;
    for (const auto& name : status_.getReferenceFileNames())
    {
        names.add(juce::String(name));
    }
    if (names == refFileNames_)
    {
        return;
    }
    refFileNames_ = std::move(names);
    updateRefTitle();
    rebuildRefFileRows();
    resized();
    repaint();
}

void MatchDrawer::rebuildRefFileRows()
{
    refFileRows_.clear();

    for (int i = 0; i < refFileNames_.size(); ++i)
    {
        RefFileRow row;

        row.label = std::make_unique<juce::Label>();
        row.label->setText(truncateName(refFileNames_[i], 28), juce::dontSendNotification);
        row.label->setFont(juce::FontOptions(10.0f));
        row.label->setColour(juce::Label::textColourId, colors::kTextPrimary);
        row.label->setJustificationType(juce::Justification::centredLeft);
        row.label->setTooltip(refFileNames_[i]);
        if (graphite_)
        {
            row.label->setText(refFileNames_[i], juce::dontSendNotification);
            row.label->setFont(juce::FontOptions(13.0f));
            row.label->setMinimumHorizontalScale(1.0f);
            row.label->setColour(juce::Label::textColourId, colors::graphite::kText);
        }
        auto& parent = graphite_ ? referencesPopup_ : static_cast<juce::Component&>(*this);
        parent.addAndMakeVisible(*row.label);

        row.removeBtn = std::make_unique<juce::TextButton>();
        row.removeBtn->setButtonText(juce::String(juce::CharPointer_UTF8("\xc3\x97")));
        row.removeBtn->setTooltip("Remove this file");
        row.removeBtn->setColour(juce::TextButton::textColourOffId, colors::kTextSecondary);

        row.removeBtn->onClick = [this, i]() { removeRefFile(i); };
        parent.addAndMakeVisible(*row.removeBtn);

        refFileRows_.push_back(std::move(row));
    }
}

void MatchDrawer::removeRefFile(int index)
{
    if (index < 0 || index >= refFileNames_.size())
    {
        return;
    }
    controller_.removeReferenceFile(index);
    syncReferenceFiles();
    updateStatusLabel();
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
    const bool ready = state == State::Ready;
    const bool learning = state == State::Learning;
    const bool analyzing = state == State::Analyzing;
    applyButton_.setEnabled(ready);
    analyzeRefsButton_.setEnabled(status_.getReferenceFileCount() > 0 && !learning && !analyzing);
    if (graphite_)
    {
        const bool averageEq = controller_.getMatchMode() == eq_core::MatchMode::AverageLR;
        const bool overallEnergy = controller_.getMatchNormalization() == eq_core::MatchNormalization::SpectralRms;
        combineLevelsButton_.setToggleState(!averageEq, juce::dontSendNotification);
        averageEqButton_.setToggleState(averageEq, juce::dontSendNotification);
        typicalBandButton_.setToggleState(!overallEnergy, juce::dontSendNotification);
        overallEnergyButton_.setToggleState(overallEnergy, juce::dontSendNotification);
        const float duration = status_.getCapturedDurationSeconds();
        const bool hasCapture = !learning && (duration > 0.0f || ready || state == State::Captured);
        clearCapButton_.setEnabled(hasCapture);
        learnButton_.setEnabled(!analyzing);
        learnButton_.setButtonText(learning ? "Stop" : "Learn");

        juce::String message;
        switch (state)
        {
            case State::Idle:
                message = status_.hasRefSpectrum() ? "Ready to learn" : "Add references or learn";
                break;
            case State::Learning:
                message = juce::String::fromUTF8("Capturing\xe2\x80\xa6");
                break;
            case State::Captured:
                if (controller_.needsStereoCapture())
                {
                    message = "Mono capture. Learn again";
                }
                else
                {
                    message = juce::String(duration, 1) + " s captured";
                }
                break;
            case State::Analyzing:
                message = juce::String::fromUTF8("Analyzing\xe2\x80\xa6");
                break;
            case State::Ready:
                message = "Ready to apply";
                break;
            case State::Error:
                message = status_.hasRefSpectrum() || refFileNames_.isEmpty() ? "Input too short or quiet"
                                                                              : "Check audio, then retry";
                break;
        }
        statusLabel_.setText(message, juce::dontSendNotification);
        statusLabel_.setTooltip(
            state == State::Error
                ? "Matching needs a capture and at least one usable reference of 65536 non-silent samples or more. "
                  "Learn again for short or quiet input, or add a usable reference and select Analyze."
                : message);
        repaint(stripBounds_);
        return;
    }
    statusLabel_.setTooltip(
        state == State::Error ? "Matching needs a capture and at least one usable reference of 65536 non-silent "
                                "samples or more. Check short, silent or unreadable audio, then analyze again."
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
            {
                statusLabel_.setText(
                    juce::String(status_.getCapturedDurationSeconds(), 1) + "s captured", juce::dontSendNotification);
            }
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
        if (!isTimerRunning())
        {
            startTimer(500);
        }
    }
    else
    {
        stopTimer();
        learnPulseOn_ = false;
        learnButton_.removeColour(juce::TextButton::buttonColourId);
    }
    repaint();
}

void MatchDrawer::timerCallback()
{
    learnPulseOn_ = !learnPulseOn_;
    const auto active = graphite_ ? juce::Colour(0xff713b38) : colors::kLearnActive;
    learnButton_.setColour(juce::TextButton::buttonColourId, learnPulseOn_ ? active : active.darker(0.4f));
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
    if (graphite_)
    {
        paintGraphite(g);
        return;
    }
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
    if (graphite_)
    {
        layoutGraphite();
        return;
    }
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
        if (rowArea.getHeight() < kRowH)
        {
            break;
        }
        auto rowBounds = rowArea.removeFromTop(kRowH);
        rowArea.removeFromTop(kRowGap);
        row.removeBtn->setBounds(rowBounds.removeFromRight(kXBtnW));
        rowBounds.removeFromRight(2);
        row.label->setBounds(rowBounds);
    }
}

void MatchDrawer::setInitialIrSize(int size, bool pending)
{
    if (!pending)
    {
        activeIrSize_ = size;
    }
    irSizeState_.setText(
        pending ? juce::String(size) + juce::String::fromUTF8(" pending \xc2\xb7 ") + juce::String(activeIrSize_) +
                " active"
                : juce::String{},
        juce::dontSendNotification);
    irSizeState_.setVisible(graphite_ && pending);
    irSizeLabel_.setText(pending ? "IR*:" : "IR:", juce::dontSendNotification);
    if (graphite_)
    {
        irSizeLabel_.setText("IR size", juce::dontSendNotification);
    }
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
        if (ext == ".wav" || ext == ".aiff" || ext == ".aif" || ext == ".flac")
        {
            return true;
        }
    }
    return false;
}

void MatchDrawer::fileDragEnter(const juce::StringArray& files, int x, int y)
{
    fileDragMove(files, x, y);
}

void MatchDrawer::fileDragMove(const juce::StringArray&, int x, int y)
{
    const bool active = !graphite_ || dropZoneBounds_.contains(x, y) ||
        (popup_ == Popup::References && referencesPopup_.getBounds().contains(x, y));
    if (isDragActive_ == active)
    {
        return;
    }
    isDragActive_ = active;
    if (graphite_)
    {
        referencesButton_.setColour(
            juce::TextButton::buttonColourId,
            active ? colors::graphite::kMetalDark.interpolatedWith(colors::graphite::kAccent, 0.2f)
                   : colors::graphite::kMetalDark);
    }
    setMouseCursor(active ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void MatchDrawer::fileDragExit(const juce::StringArray&)
{
    isDragActive_ = false;
    if (graphite_)
    {
        referencesButton_.removeColour(juce::TextButton::buttonColourId);
    }
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

void MatchDrawer::filesDropped(const juce::StringArray& files, int x, int y)
{
    fileDragExit(files);
    if (graphite_ && !dropZoneBounds_.contains(x, y) &&
        !(popup_ == Popup::References && referencesPopup_.getBounds().contains(x, y)))
    {
        return;
    }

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
    if (rejected && !graphite_)
    {
        refTitleLabel_.setText("REFERENCE FILES (5/5 - LIMIT)", juce::dontSendNotification);
        refTitleLabel_.setTooltip(
            "Maximum five reference files. Extra files were not added; remove a file to make room.");
    }
    repaint();
}

} // namespace gui
