#include "gui/MatchGEQEditor.hpp"

#include "panels/BottomStrip.hpp"
#include "panels/ControlBar.hpp"
#include "panels/EqPanel.hpp"
#include "panels/MatchDrawer.hpp"
#include "theme/MatchGEQLookAndFeel.hpp"
#include "widgets/DbValueStrip.hpp"
#include "widgets/EqCurveDisplay.hpp"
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
    : model_(model), status_(status)
{
    lookAndFeel_ = std::make_unique<MatchGEQLookAndFeel>();
    setLookAndFeel(lookAndFeel_.get());

    controlBar_ = std::make_unique<ControlBar>(model, outputGainParam);
    curveDisplay_ = std::make_unique<EqCurveDisplay>();
    curveDisplay_->setRealtimeSpectrum(spectrum);
    freqLabels_ = std::make_unique<FrequencyLabels>();
    eqPanel_ = std::make_unique<EqPanel>(model);
    dbStrip_ = std::make_unique<DbValueStrip>();
    bottomStrip_ = std::make_unique<BottomStrip>();
    matchDrawer_ = std::make_unique<MatchDrawer>(model, status, controller);

    addAndMakeVisible(*controlBar_);
    addAndMakeVisible(*curveDisplay_);
    addAndMakeVisible(*freqLabels_);
    addAndMakeVisible(*eqPanel_);
    addAndMakeVisible(*dbStrip_);
    addAndMakeVisible(*bottomStrip_);
    addChildComponent(*matchDrawer_); // hidden initially

    // Bottom strip callbacks
    bottomStrip_->onReset = [this]() { model_.resetAllBands(); };

    bottomStrip_->onRangeToggled = [this]()
    {
        float newMax = (eqPanel_->getMaxDb() == 6.0f) ? 12.0f : 6.0f;
        eqPanel_->setRange(newMax);
        curveDisplay_->setDisplayRange(newMax);
        bottomStrip_->setRangeText(
            newMax == 6.0f ? juce::String(juce::CharPointer_UTF8("\u00b16 dB"))
                           : juce::String(juce::CharPointer_UTF8("\u00b112 dB")));
    };

    bottomStrip_->onMatchToggled = [this]()
    {
        if (drawerVisible_)
            closeDrawer();
        else
            openDrawer();
    };

    matchDrawer_->onIrSizeChanged = [this](int size)
    {
        if (onIrSizeChanged) onIrSizeChanged(size);
    };

    // Model callbacks — update curveDisplay_ and dbStrip_
    juce::Component::SafePointer<MatchGEQEditor> safeThis(this);

    model_.registerBandChangedCallback(
        [safeThis](int, float)
        {
            juce::MessageManager::callAsync(
                [safeThis]()
                {
                    if (safeThis == nullptr) return;
                    std::array<float, eq_core::kNumBands> gains;
                    for (int i = 0; i < eq_core::kNumBands; ++i)
                        gains[i] = safeThis->model_.getBandGain(i);
                    safeThis->curveDisplay_->updateGains(gains);
                    safeThis->dbStrip_->updateGains(gains);
                });
        });

    model_.registerAllBandsChangedCallback(
        [safeThis](std::span<const float> g)
        {
            juce::MessageManager::callAsync(
                [safeThis, gains = std::vector<float>(g.begin(), g.end())]()
                {
                    if (safeThis == nullptr) return;
                    safeThis->curveDisplay_->updateGains(gains);
                    safeThis->dbStrip_->updateGains(gains);
                });
        });

    model_.registerStrengthChangedCallback(
        [safeThis](float strength)
        {
            juce::MessageManager::callAsync(
                [safeThis, strength]()
                {
                    if (safeThis == nullptr) return;
                    safeThis->curveDisplay_->updateStrength(strength);
                });
        });

    status_.onStatusChanged(
        [safeThis](eq_core::IMatchingStatus::State state)
        {
            juce::MessageManager::callAsync(
                [safeThis, state]()
                {
                    if (safeThis == nullptr) return;
                    if (state == eq_core::IMatchingStatus::State::Ready)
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
    dbStrip_->updateGains(initGains);
    if (status_.hasRefSpectrum()) curveDisplay_->updateRefBands(status_.getRefSpectrumBands());

    setSize(1100, 620);
}

MatchGEQEditor::~MatchGEQEditor()
{
    setLookAndFeel(nullptr);
}

void MatchGEQEditor::paint(juce::Graphics& g)
{
    g.fillAll(findColour(juce::ResizableWindow::backgroundColourId));

    // Section separators
    constexpr int kControlBarH = 36;
    constexpr int kCurveH = 220;
    constexpr int kFreqLabelsH = 16;
    constexpr int kDbStripH = 14;
    constexpr int kBottomStripH = 34;
    float w = static_cast<float>(getWidth());
    g.setColour(juce::Colour(0x26FFFFFF)); // ~15% white

    g.drawHorizontalLine(kControlBarH, 0.0f, w);
    g.drawHorizontalLine(kControlBarH + kCurveH, 0.0f, w);
    g.drawHorizontalLine(kControlBarH + kCurveH + kFreqLabelsH, 0.0f, w);
    g.drawHorizontalLine(getHeight() - kBottomStripH - kDbStripH, 0.0f, w);
    g.drawHorizontalLine(getHeight() - kBottomStripH, 0.0f, w);
}

void MatchGEQEditor::resized()
{
    constexpr int kControlBarH = 36;
    constexpr int kCurveH = 220;
    constexpr int kFreqLabelsH = 16;
    constexpr int kDbStripH = 14;
    constexpr int kBottomStripH = 34;
    constexpr int kDrawerH = 140;
    constexpr int kScaleW = 24;

    animator_.cancelAllAnimations(true);

    auto bounds = getLocalBounds();

    controlBar_->setBounds(bounds.removeFromTop(kControlBarH));
    curveDisplay_->setBounds(bounds.removeFromTop(kCurveH));

    auto freqRow = bounds.removeFromTop(kFreqLabelsH);
    freqLabels_->setBounds(freqRow.withTrimmedLeft(kScaleW));

    auto dbRow = bounds.removeFromBottom(kDbStripH);
    auto bottomRow = bounds.removeFromBottom(kBottomStripH);

    if (drawerVisible_) matchDrawer_->setBounds(bounds.removeFromBottom(kDrawerH));

    eqPanel_->setBounds(bounds);

    dbStrip_->setBounds(dbRow.withTrimmedLeft(kScaleW));
    bottomStrip_->setBounds(bottomRow);
}

void MatchGEQEditor::openDrawer()
{
    constexpr int kControlBarH = 36;
    constexpr int kCurveH = 220;
    constexpr int kFreqLabelsH = 16;
    constexpr int kDbStripH = 14;
    constexpr int kBottomStripH = 34;
    constexpr int kDrawerH = 140;

    drawerVisible_ = true;
    matchDrawer_->setVisible(true);

    // Compute the area below fixed top sections and above fixed bottom sections
    auto area = getLocalBounds();
    area.removeFromTop(kControlBarH + kCurveH + kFreqLabelsH);
    area.removeFromBottom(kDbStripH + kBottomStripH);
    // area = full slider+drawer area (e.g. y=272, h=300 for 620px editor)

    auto drawerFinal = area.removeFromBottom(kDrawerH); // e.g. y=432, h=140
    auto eqFinal = area; // e.g. y=272, h=160

    // Drawer starts off-screen below (just below the dbStrip start)
    matchDrawer_->setBounds(drawerFinal.translated(0, kDrawerH));
    matchDrawer_->setAlpha(0.0f);

    animator_.animateComponent(matchDrawer_.get(), drawerFinal, 1.0f, 200, false, 0.85, 1.0);
    animator_.animateComponent(eqPanel_.get(), eqFinal, 1.0f, 200, false, 0.85, 1.0);
}

void MatchGEQEditor::closeDrawer()
{
    constexpr int kControlBarH = 36;
    constexpr int kCurveH = 220;
    constexpr int kFreqLabelsH = 16;
    constexpr int kDbStripH = 14;
    constexpr int kBottomStripH = 34;
    constexpr int kDrawerH = 140;

    // Compute the full slider area (closed state)
    auto area = getLocalBounds();
    area.removeFromTop(kControlBarH + kCurveH + kFreqLabelsH);
    area.removeFromBottom(kDbStripH + kBottomStripH);
    auto eqFinal = area; // full height, no drawer

    // Drawer slides down and fades out
    auto drawerOff = matchDrawer_->getBounds().translated(0, kDrawerH);

    animator_.animateComponent(matchDrawer_.get(), drawerOff, 0.0f, 200, false, 0.85, 1.0);
    animator_.animateComponent(eqPanel_.get(), eqFinal, 1.0f, 200, false, 0.85, 1.0);

    juce::Timer::callAfterDelay(
        210,
        [safeThis = juce::Component::SafePointer<MatchGEQEditor>(this)]()
        {
            if (safeThis)
            {
                safeThis->drawerVisible_ = false;
                safeThis->matchDrawer_->setVisible(false);
                safeThis->matchDrawer_->setAlpha(1.0f);
                safeThis->resized();
            }
        });
}

} // namespace gui
