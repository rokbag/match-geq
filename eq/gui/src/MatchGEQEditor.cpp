#include "gui/MatchGEQEditor.hpp"

#include "panels/ControlBar.hpp"
#include "panels/EqPanel.hpp"
#include "panels/MatchDrawer.hpp"
#include "theme/Colors.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"
#include "widgets/EqCurveDisplay.hpp"
#include "widgets/FreqRangeSlider.hpp"
#include "widgets/FrequencyLabels.hpp"

#include "eq_core/FrequencyTable.hpp"

namespace gui
{

MatchGEQEditor::MatchGEQEditor(
    eq_core::IEqModel& model,
    eq_core::IMatchingStatus& status,
    eq_core::IMatchingController& controller,
    juce::AudioParameterFloat& outputGainParam,
    eq_core::IRealtimeSpectrum* spectrum)
    : model_(model), status_(status), controller_(controller)
{
    lookAndFeel_ = std::make_unique<MatchGEQLookAndFeel>();
    setLookAndFeel(lookAndFeel_.get());

    controlBar_ = std::make_unique<ControlBar>(model);
    curveDisplay_ = std::make_unique<EqCurveDisplay>();
    curveDisplay_->setRealtimeSpectrum(spectrum);
    freqLabels_ = std::make_unique<FrequencyLabels>();
    freqRangeSlider_ = std::make_unique<FreqRangeSlider>();
    eqPanel_ = std::make_unique<EqPanel>(model);
    matchDrawer_ = std::make_unique<MatchDrawer>(model, status, controller);

    addAndMakeVisible(*controlBar_);
    addAndMakeVisible(*curveDisplay_);
    addAndMakeVisible(*freqRangeSlider_);
    addAndMakeVisible(*freqLabels_);
    addAndMakeVisible(*eqPanel_);
    addChildComponent(*matchDrawer_); // hidden initially

    // Strength slider (vertical, 0-100%)
    strengthSlider_.setSliderStyle(juce::Slider::LinearVertical);
    strengthSlider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 44, 18);
    strengthSlider_.setRange(0.0, 100.0, 1.0);
    strengthSlider_.setValue(100.0, juce::dontSendNotification);
    strengthSlider_.setTextValueSuffix("%");
    strengthSlider_.setDoubleClickReturnValue(true, 100.0);
    strengthSlider_.setTooltip("Match strength");
    strengthSlider_.setLookAndFeel(lookAndFeel_.get());
    strengthSlider_.onValueChange = [this]()
    { model_.setStrength(static_cast<float>(strengthSlider_.getValue()) / 100.0f); };
    strengthSlider_.onDragStart = [this]() { model_.beginGesture(eq_core::IEqModel::StrengthControl); };
    strengthSlider_.onDragEnd = [this]() { model_.endGesture(eq_core::IEqModel::StrengthControl); };
    addAndMakeVisible(strengthSlider_);

    freqRangeSlider_->onLowChanged = [this](float band) { model_.setFreqLow(band); };
    freqRangeSlider_->onHighChanged = [this](float band) { model_.setFreqHigh(band); };
    freqRangeSlider_->onGestureStarted = [this](bool low)
    { model_.beginGesture(low ? eq_core::IEqModel::FreqLowControl : eq_core::IEqModel::FreqHighControl); };
    freqRangeSlider_->onGestureEnded = [this](bool low)
    { model_.endGesture(low ? eq_core::IEqModel::FreqLowControl : eq_core::IEqModel::FreqHighControl); };

    // Output gain slider (vertical, -12..+12 dB)
    outputGainSlider_.setSliderStyle(juce::Slider::LinearVertical);
    outputGainSlider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 18);
    outputGainSlider_.setDoubleClickReturnValue(true, 0.0);
    outputGainSlider_.setTooltip("Output gain");
    outputGainSlider_.setLookAndFeel(lookAndFeel_.get());
    addAndMakeVisible(outputGainSlider_);
    outputGainAttachment_ = std::make_unique<juce::SliderParameterAttachment>(outputGainParam, outputGainSlider_);

    // ControlBar callbacks
    controlBar_->onPanelToggled = [this]()
    {
        if (drawerVisible_)
            closeDrawer();
        else
            openDrawer();
    };

    controlBar_->onReset = [this]() { model_.resetAllBands(); };

    controlBar_->onRangeToggled = [this]()
    {
        float newMax = (correctionLimitDb_ == 6.0f) ? 12.0f : 6.0f;
        setDisplayRange(newMax);
    };

    matchDrawer_->onIrSizeChanged = [this](int size)
    {
        if (onIrSizeChanged) onIrSizeChanged(size);
    };

    // Model callbacks
    juce::Component::SafePointer<MatchGEQEditor> safeThis(this);

    subscriptions_[0] = model_.registerBandChangedCallback(
        [safeThis](int, float)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis == nullptr) return;
                    std::array<float, eq_core::kNumBands> gains;
                    for (int i = 0; i < eq_core::kNumBands; ++i)
                        gains[i] = safeThis->model_.getBandGain(i);
                    safeThis->curveDisplay_->setDisplayRange(safeThis->eqPanel_->getMaxDb());
                    safeThis->curveDisplay_->updateGains(gains);
                });
        });

    subscriptions_[1] = model_.registerAllBandsChangedCallback(
        [safeThis](std::span<const float> g)
        {
            juce::MessageManager::callAsync(
                [safeThis, gains = std::vector<float>(g.begin(), g.end())]()
                {
                    if (safeThis == nullptr) return;
                    safeThis->curveDisplay_->setDisplayRange(safeThis->eqPanel_->getMaxDb());
                    safeThis->curveDisplay_->updateGains(gains);
                });
        });

    subscriptions_[2] = model_.registerStrengthChangedCallback(
        [safeThis](float strength)
        {
            juce::MessageManager::callAsync(
                [safeThis, strength]()
                {
                    if (safeThis == nullptr) return;
                    safeThis->curveDisplay_->updateStrength(strength);
                    safeThis->strengthSlider_.setValue(
                        static_cast<double>(strength) * 100.0, juce::dontSendNotification);
                });
        });

    subscriptions_[3] = model_.registerFreqRangeChangedCallback(
        [safeThis](float low, float high)
        {
            juce::MessageManager::callAsync(
                [safeThis, low, high]()
                {
                    if (safeThis == nullptr) return;
                    safeThis->freqRangeSlider_->setValues(low, high);
                    safeThis->curveDisplay_->updateFreqRange(low, high);
                });
        });

    subscriptions_[4] = status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis == nullptr) return;
                    if (safeThis->status_.getState() == eq_core::IMatchingStatus::State::Ready)
                        safeThis->curveDisplay_->updateSuggestedGains(safeThis->status_.getLastCorrection());
                    else
                        safeThis->curveDisplay_->clearSuggestedGains();

                    if (safeThis->status_.hasRefSpectrum())
                        safeThis->curveDisplay_->updateRefBands(safeThis->status_.getRefSpectrumBands());
                    else
                        safeThis->curveDisplay_->clearRefBands();
                });
        });

    // Initial state
    std::array<float, eq_core::kNumBands> initGains;
    for (int i = 0; i < eq_core::kNumBands; ++i)
        initGains[i] = model_.getBandGain(i);
    curveDisplay_->setDisplayRange(eqPanel_->getMaxDb());
    curveDisplay_->updateGains(initGains);
    curveDisplay_->updateStrength(model_.getStrength());
    curveDisplay_->updateFreqRange(model_.getFreqLow(), model_.getFreqHigh());
    strengthSlider_.setValue(static_cast<double>(model_.getStrength()) * 100.0, juce::dontSendNotification);
    freqRangeSlider_->setValues(model_.getFreqLow(), model_.getFreqHigh());
    if (status_.getState() == eq_core::IMatchingStatus::State::Ready)
        curveDisplay_->updateSuggestedGains(status_.getLastCorrection());
    if (status_.hasRefSpectrum()) curveDisplay_->updateRefBands(status_.getRefSpectrumBands());

    setSize(1170, 586);
}

void MatchGEQEditor::setInitialIrSize(int size, bool pending)
{
    matchDrawer_->setInitialIrSize(size, pending);
}

void MatchGEQEditor::setDisplayRange(float maxDb)
{
    const float displayRange = maxDb >= 10.0f ? 12.0f : 6.0f;
    correctionLimitDb_ = displayRange;
    eqPanel_->setRange(displayRange);
    curveDisplay_->setDisplayRange(eqPanel_->getMaxDb());
    controller_.setMaxCorrectionDb(displayRange);
    controlBar_->setRangeText(displayRange == 6.0f ? "6 dB" : "12 dB");
}

MatchGEQEditor::~MatchGEQEditor()
{
    for (auto& subscription : subscriptions_)
        subscription.disconnect();
    setLookAndFeel(nullptr);
}

void MatchGEQEditor::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));

    constexpr int kControlBarH = 44;
    constexpr int kCurveH = 220;
    constexpr int kFreqRangeH = 20;
    constexpr int kFreqLabelsH = 16;
    constexpr int kRightColW = 48;

    // Paint gradient behind strength slider to match EqCurveDisplay background
    {
        juce::ColourGradient bg(
            colors::kBackground.darker(0.3f),
            0.0f,
            static_cast<float>(kControlBarH),
            colors::kBackground.brighter(0.05f),
            0.0f,
            static_cast<float>(kControlBarH + kCurveH),
            false);
        g.setGradientFill(bg);
        g.fillRect(getWidth() - kRightColW, kControlBarH, kRightColW, kCurveH);
    }

    float w = static_cast<float>(getWidth());
    g.setColour(juce::Colour(0x26FFFFFF));
    g.drawHorizontalLine(kControlBarH + kCurveH, 0.0f, w);
    g.drawHorizontalLine(kControlBarH + kCurveH + kFreqRangeH + kFreqLabelsH, 0.0f, w);
}

void MatchGEQEditor::resized()
{
    constexpr int kControlBarH = 44;
    constexpr int kCurveH = 220;
    constexpr int kFreqRangeH = 20;
    constexpr int kFreqLabelsH = 16;
    constexpr int kScaleW = 30;
    constexpr int kRightColW = 48;
    constexpr int kPanelW = 240;

    animator_.cancelAllAnimations(true);

    auto bounds = getLocalBounds().withTrimmedBottom(16);

    controlBar_->setBounds(bounds.removeFromTop(kControlBarH));

    auto rightCol = bounds.removeFromRight(kRightColW);
    strengthSlider_.setBounds(rightCol.removeFromTop(kCurveH));
    rightCol.removeFromTop(kFreqRangeH);
    rightCol.removeFromTop(kFreqLabelsH);
    outputGainSlider_.setBounds(rightCol);

    bounds.removeFromLeft(4);

    curveDisplay_->setBounds(bounds.removeFromTop(kCurveH));

    auto freqRangeRow = bounds.removeFromTop(kFreqRangeH);
    freqRangeSlider_->setBounds(freqRangeRow.withTrimmedLeft(kScaleW).withTrimmedRight(kScaleW));

    auto freqRow = bounds.removeFromTop(kFreqLabelsH);
    freqLabels_->setBounds(freqRow.withTrimmedLeft(kScaleW).withTrimmedRight(kScaleW));

    eqPanel_->setBounds(bounds);

    if (drawerVisible_) matchDrawer_->setBounds(0, kControlBarH, kPanelW, kCurveH + kFreqRangeH + kFreqLabelsH);
}

void MatchGEQEditor::openDrawer()
{
    constexpr int kControlBarH = 44;
    constexpr int kCurveH = 220;
    constexpr int kFreqRangeH = 20;
    constexpr int kFreqLabelsH = 16;
    constexpr int kPanelW = 240;
    constexpr int kPanelH = kCurveH + kFreqRangeH + kFreqLabelsH;

    drawerVisible_ = true;
    matchDrawer_->setVisible(true);

    juce::Rectangle<int> startPos(-kPanelW, kControlBarH, kPanelW, kPanelH);
    juce::Rectangle<int> endPos(0, kControlBarH, kPanelW, kPanelH);

    matchDrawer_->setBounds(startPos);
    matchDrawer_->setAlpha(0.0f);

    animator_.animateComponent(matchDrawer_.get(), endPos, 1.0f, 200, false, 0.85, 1.0);
}

void MatchGEQEditor::closeDrawer()
{
    constexpr int kControlBarH = 44;
    constexpr int kCurveH = 220;
    constexpr int kFreqRangeH = 20;
    constexpr int kFreqLabelsH = 16;
    constexpr int kPanelW = 240;
    constexpr int kPanelH = kCurveH + kFreqRangeH + kFreqLabelsH;

    juce::Rectangle<int> endPos(-kPanelW, kControlBarH, kPanelW, kPanelH);

    animator_.animateComponent(matchDrawer_.get(), endPos, 0.0f, 200, false, 0.85, 1.0);

    juce::Timer::callAfterDelay(
        210,
        [safeThis = juce::Component::SafePointer<MatchGEQEditor>(this)]()
        {
            if (safeThis)
            {
                safeThis->drawerVisible_ = false;
                safeThis->matchDrawer_->setVisible(false);
                safeThis->matchDrawer_->setAlpha(1.0f);
            }
        });
}

} // namespace gui
