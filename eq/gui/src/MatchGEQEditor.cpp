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

#include <algorithm>
#include <array>
#include <cmath>

namespace gui
{
namespace
{

constexpr int kGraphiteWidth = 1280;
constexpr int kGraphiteHeight = 702;
constexpr int kDrawerWidth = 240;
constexpr int kReadoutBottomPadding = 8;
constexpr int kGraphiteSideReadoutWidth = 66;
constexpr int kGraphiteSideReadoutHeight = 24;

juce::Rectangle<int> drawerBounds(const juce::Component& header, const juce::Component& range, bool graphite)
{
    const int top = header.getBottom();
    return {0, top, kDrawerWidth, range.getBottom() - top + (graphite ? 0 : 16)};
}

juce::Image makeGraphiteTexture()
{
    constexpr int kWidth = 128;
    constexpr int kHeight = 112;
    constexpr auto encoded =
#include "theme/GraphiteTexture.inc"
        ;

    juce::Image tile(juce::Image::ARGB, kWidth * 2, kHeight * 2, true);
    juce::MemoryOutputStream compressed;
    if (!juce::Base64::convertFromBase64(compressed, encoded)) return tile;

    juce::MemoryInputStream source(compressed.getData(), compressed.getDataSize(), false);
    juce::GZIPDecompressorInputStream stream(&source, false, juce::GZIPDecompressorInputStream::gzipFormat);
    std::array<juce::uint8, kWidth * kHeight> samples{};
    if (stream.read(samples.data(), static_cast<int>(samples.size())) != static_cast<int>(samples.size())) return tile;

    // A brightness bias along a sampled edge would otherwise repeat as a vertical line.
    std::array<int, kWidth> columnTotals{};
    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
            columnTotals[x] += samples[y * kWidth + x];

    for (int y = 0; y < kHeight; ++y)
        for (int x = 0; x < kWidth; ++x)
        {
            const auto shade =
                static_cast<float>(samples[y * kWidth + x]) - static_cast<float>(columnTotals[x]) / kHeight;
            const auto tint = shade > 0 ? juce::Colours::white : juce::Colours::black;
            const auto opacity = std::min(0.35f, std::abs(shade) * (shade > 0 ? 0.0025f : 0.008f));
            const auto pixel = tint.withAlpha(opacity);
            const auto mirrorX = tile.getWidth() - 1 - x;
            const auto mirrorY = tile.getHeight() - 1 - y;
            tile.setPixelAt(x, y, pixel);
            tile.setPixelAt(mirrorX, y, pixel);
            tile.setPixelAt(x, mirrorY, pixel);
            tile.setPixelAt(mirrorX, mirrorY, pixel);
        }
    return tile;
}

void drawGraphiteFrame(juce::Graphics& g, juce::Rectangle<float> face, float radius)
{
    using namespace colors::graphite;
    const auto seam = face.expanded(1.25f).translated(0.0f, 0.45f);
    g.setGradientFill(
        {kGroove.withAlpha(0.42f * kFrameOpacity),
         0.0f,
         seam.getY(),
         kGroove.withAlpha(0.72f * kFrameOpacity),
         0.0f,
         seam.getBottom(),
         false});
    g.drawRoundedRectangle(seam, radius + 1.25f, 1.6f);

    juce::ColourGradient bevel(
        kSecondary.withAlpha(0.56f),
        face.getX(),
        face.getY(),
        kSecondary.withAlpha(0.47f),
        face.getX(),
        face.getBottom(),
        false);
    bevel.addColour(0.045, kEdge.withAlpha(0.55f));
    bevel.addColour(0.955, kEdge.withAlpha(0.50f));
    bevel.multiplyOpacity(kFrameOpacity);
    g.setGradientFill(bevel);
    g.drawRoundedRectangle(face, radius, 1.05f);

    const auto inset = face.reduced(1.4f);
    g.setGradientFill(
        {kGroove.withAlpha(0.68f * kFrameOpacity),
         0.0f,
         inset.getY(),
         kGroove.withAlpha(0.25f * kFrameOpacity),
         0.0f,
         inset.getBottom(),
         false});
    g.drawRoundedRectangle(inset, radius - 1.4f, 1.0f);
}

void drawGraphitePanel(
    juce::Graphics& g,
    juce::Rectangle<float> face,
    juce::Colour top,
    juce::Colour bottom,
    float radius)
{
    using namespace colors::graphite;
    const auto topY = face.getY();
    const auto bottomY = face.getBottom();
    g.setColour(kGroove.withAlpha(0.8f));
    g.fillRoundedRectangle(face.translated(0.0f, 1.8f), radius);
    g.setGradientFill({top, 0.0f, topY, bottom, 0.0f, bottomY, false});
    g.fillRoundedRectangle(face, radius);

    static const auto texture = makeGraphiteTexture();
    g.setTiledImageFill(texture, 0, 0, 1.0f);
    g.fillRoundedRectangle(face.reduced(0.6f), radius - 0.6f);
    drawGraphiteFrame(g, face, radius);
}

void drawGraphiteRangeTransition(juce::Graphics& g, juce::Rectangle<int> panel, juce::Rectangle<int> range)
{
    using namespace colors::graphite;
    const auto face = panel.toFloat()
                          .reduced(1.0f, 0.0f)
                          .withY(static_cast<float>(range.getY() - 0.5f))
                          .withBottom(static_cast<float>(range.getBottom()));
    constexpr float kReturnRadius = 6.5f;
    juce::Path trough;
    trough.addRoundedRectangle(
        face.getX(),
        face.getY(),
        face.getWidth(),
        face.getHeight(),
        kReturnRadius,
        kReturnRadius,
        false,
        false,
        true,
        true);
    juce::ColourGradient recess(kPlot, 0.0f, face.getY(), kChassis.darker(0.24f), 0.0f, face.getBottom(), false);
    const juce::Colour railSurface{0xFF15191B};
    recess.addColour(0.10, railSurface);
    recess.addColour(0.19, railSurface);
    recess.addColour(0.79, juce::Colour(0xCD111618));
    g.setGradientFill(recess);
    g.fillPath(trough);

    const auto bottom = face.getBottom() - 0.45f;
    juce::Path lowerEdge;
    lowerEdge.startNewSubPath(face.getX(), bottom - kReturnRadius);
    lowerEdge.quadraticTo(face.getX(), bottom, face.getX() + kReturnRadius, bottom);
    lowerEdge.lineTo(face.getRight() - kReturnRadius, bottom);
    lowerEdge.quadraticTo(face.getRight(), bottom, face.getRight(), bottom - kReturnRadius);
    g.setColour(kGroove.withAlpha(0.60f));
    g.strokePath(lowerEdge, juce::PathStrokeType(0.9f));

    const auto seam = face.reduced(7.0f, 0.0f);
    const auto seamY = range.getBottom() - kRangeBottomInset;
    juce::ColourGradient lip(
        kAccent.withAlpha(0.0f), seam.getX(), 0.0f, kAccent.withAlpha(0.0f), seam.getRight(), 0.0f, false);
    lip.addColour(0.025, kSecondary.withAlpha(0.23f));
    lip.addColour(0.11, kAccent.withAlpha(0.34f));
    lip.addColour(0.89, kAccent.withAlpha(0.34f));
    lip.addColour(0.975, kSecondary.withAlpha(0.23f));
    g.setGradientFill(lip);
    g.drawHorizontalLine(seamY, seam.getX(), seam.getRight());
}

void drawGraphiteChassis(
    juce::Graphics& g,
    juce::Rectangle<int> bounds,
    juce::Rectangle<int> plot,
    juce::Rectangle<int> range,
    juce::Rectangle<int> sidePanel,
    juce::Rectangle<int> bandPanel)
{
    using namespace colors::graphite;
    g.fillAll(kGroove);
    drawGraphitePanel(g, bounds.toFloat().reduced(0.9f), kChassis.brighter(0.08f), kChassis.darker(0.48f), 7.0f);
    for (auto panel : {sidePanel, bandPanel})
        drawGraphitePanel(g, panel.toFloat().reduced(0.5f), kChassis.brighter(0.04f), kChassis.darker(0.26f), 6.0f);

    drawGraphiteRangeTransition(g, bandPanel, range);

    constexpr float kPlotLip = 0.9f;
    const auto plotFrame = plot.toFloat().expanded(kPlotLip);
    const auto plotRadius = kPlotCornerRadius + kPlotLip;
    g.setColour(kGroove);
    g.fillRoundedRectangle(plotFrame, plotRadius);

    const auto divider = sidePanel.getCentreY();
    g.setColour(kSecondary.withAlpha(0.46f));
    g.drawHorizontalLine(
        divider, static_cast<float>(sidePanel.getX() + 10), static_cast<float>(sidePanel.getRight() - 10));
    g.setColour(kText);
    g.setFont(juce::Font(juce::FontOptions(15.0f)).withHorizontalScale(0.83f).withExtraKerningFactor(0.05f));
    constexpr int kSideCaptionInset = 17;
    for (auto y : {sidePanel.getY(), divider})
        g.drawText(
            y == divider ? "OUTPUT" : "STRENGTH",
            sidePanel.withY(y + kSideCaptionInset).withHeight(20),
            juce::Justification::centred,
            false);
}

} // namespace

MatchGEQEditor::MatchGEQEditor(
    eq_core::IEqModel& model,
    eq_core::IMatchingStatus& status,
    eq_core::IMatchingController& controller,
    juce::AudioParameterFloat& outputGainParam,
    eq_core::IRealtimeSpectrum* spectrum)
    : model_(model)
    , status_(status)
    , controller_(controller)
    , graphite_(juce::SystemStats::getEnvironmentVariable("MATCHGEQ_GRAPHITE", "1") != "0")
{
    lookAndFeel_ = MatchGEQLookAndFeel::create(graphite_);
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
    strengthSlider_.setTextBoxStyle(
        juce::Slider::TextBoxBelow,
        false,
        graphite_ ? kGraphiteSideReadoutWidth : 44,
        graphite_ ? kGraphiteSideReadoutHeight : 18);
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
    outputGainSlider_.setTextBoxStyle(
        juce::Slider::TextBoxBelow,
        false,
        graphite_ ? kGraphiteSideReadoutWidth : 54,
        graphite_ ? kGraphiteSideReadoutHeight : 18);
    if (graphite_) outputGainSlider_.setTextValueSuffix(" dB");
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

    setSize(graphite_ ? kGraphiteWidth : 1170, graphite_ ? kGraphiteHeight : 586);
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
    const auto sign = graphite_ ? juce::String::charToString(0xb1) : juce::String{};
    controlBar_->setRangeText(sign + (displayRange == 6.0f ? "6 dB" : "12 dB"));
}

MatchGEQEditor::~MatchGEQEditor()
{
    for (auto& subscription : subscriptions_)
        subscription.disconnect();
    setLookAndFeel(nullptr);
}

void MatchGEQEditor::paint(juce::Graphics& g)
{
    if (graphite_)
    {
        const auto bands = eqPanel_->getBounds()
                               .getUnion(freqLabels_->getBounds())
                               .getUnion(freqRangeSlider_->getBounds())
                               .withBottom(eqPanel_->getBottom() + kReadoutBottomPadding);
        const auto side = strengthSlider_.getBounds()
                              .getUnion(outputGainSlider_.getBounds())
                              .withTop(curveDisplay_->getY())
                              .withBottom(bands.getBottom())
                              .expanded(4, 0);
        drawGraphiteChassis(
            g, getLocalBounds(), curveDisplay_->getBounds(), freqRangeSlider_->getBounds(), side, bands);
        return;
    }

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
    constexpr int kRightColW = 48;
    const auto scaleWidth = lookAndFeel_->scaleGutter();
    animator_.cancelAllAnimations(true);

    if (graphite_)
    {
        constexpr int kMargin = 8;
        constexpr int kSideWidth = 96;
        constexpr int kRangeHeight = 42;
        constexpr int kLabelHeight = 32;
        auto bounds = getLocalBounds().reduced(kMargin).withTrimmedBottom(12);
        controlBar_->setBounds(bounds.removeFromTop(48));
        bounds.removeFromTop(4);
        auto side = bounds.removeFromRight(kSideWidth).reduced(4, 0);
        bounds.removeFromRight(kMargin);

        auto curve = bounds.removeFromTop(bounds.getHeight() * 44 / 100);
        curveDisplay_->setBounds(curve);
        freqRangeSlider_->setBounds(bounds.removeFromTop(kRangeHeight).reduced(scaleWidth, 0));
        freqLabels_->setBounds(bounds.removeFromTop(kLabelHeight).reduced(scaleWidth, 0));
        eqPanel_->setBounds(bounds.withTrimmedBottom(10));

        constexpr int kSideHeadingSpace = 39;
        constexpr int kSideBottomSpace = 27;
        side = side.withBottom(eqPanel_->getBottom() + kReadoutBottomPadding);
        const auto halfSideHeight = side.getHeight() / 2;
        for (auto* slider : {&strengthSlider_, &outputGainSlider_})
            slider->setBounds(side.removeFromTop(halfSideHeight)
                                  .withTrimmedTop(kSideHeadingSpace)
                                  .withTrimmedBottom(kSideBottomSpace));

        if (drawerVisible_) matchDrawer_->setBounds(drawerBounds(*controlBar_, *freqRangeSlider_, true));
        return;
    }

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
    freqRangeSlider_->setBounds(freqRangeRow.reduced(scaleWidth, 0));

    auto freqRow = bounds.removeFromTop(kFreqLabelsH);
    freqLabels_->setBounds(freqRow.reduced(scaleWidth, 0));

    eqPanel_->setBounds(bounds);

    if (drawerVisible_) matchDrawer_->setBounds(drawerBounds(*controlBar_, *freqRangeSlider_, false));
}

void MatchGEQEditor::openDrawer()
{
    drawerVisible_ = true;
    matchDrawer_->setVisible(true);

    const auto endPos = drawerBounds(*controlBar_, *freqRangeSlider_, graphite_);
    const auto startPos = endPos.translated(-kDrawerWidth, 0);

    matchDrawer_->setBounds(startPos);
    matchDrawer_->setAlpha(0.0f);

    animator_.animateComponent(matchDrawer_.get(), endPos, 1.0f, 200, false, 0.85, 1.0);
}

void MatchGEQEditor::closeDrawer()
{
    const auto endPos = drawerBounds(*controlBar_, *freqRangeSlider_, graphite_).translated(-kDrawerWidth, 0);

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
