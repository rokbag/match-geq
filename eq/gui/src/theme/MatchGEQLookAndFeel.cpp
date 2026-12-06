#include "MatchGEQLookAndFeel.hpp"

#include "Colors.hpp"
#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>

namespace gui
{

namespace
{
constexpr float kButtonFontSize = 14.0f;

juce::Font graphiteFont(float height, float spacing = 0.035f)
{
    return juce::Font(juce::FontOptions(height)).withHorizontalScale(0.82f).withExtraKerningFactor(spacing);
}

juce::Rectangle<float> graphiteButtonFace(const juce::Button& button)
{
    return button.getLocalBounds().toFloat().reduced(1.5f, 1.0f).withTrimmedBottom(4.0f);
}

void drawGraphiteButtonFace(
    juce::Graphics& g,
    juce::Rectangle<float> face,
    juce::Colour base,
    juce::Colour accent,
    bool highlighted,
    bool down)
{
    using namespace colors::graphite;
    if (face.isEmpty())
    {
        return;
    }

    constexpr float kCorner = 5.7f;
    const auto shadow = face.translated(0.0f, down ? 1.0f : 2.4f);
    for (int layer = 3; layer > 0; --layer)
    {
        const auto spread = static_cast<float>(layer) * 0.75f;
        g.setColour(juce::Colours::black.withAlpha(0.21f));
        g.fillRoundedRectangle(shadow.expanded(spread), kCorner + spread);
    }

    const auto tone = down ? base.darker(0.23f) : (highlighted ? base.brighter(0.045f) : base);
    juce::ColourGradient satin(
        tone.brighter(0.038f), 0.0f, face.getY(), tone.darker(0.015f), 0.0f, face.getBottom(), false);
    satin.addColour(0.56, tone.darker(0.20f));
    g.setGradientFill(satin);
    g.fillRoundedRectangle(face, kCorner);

    const auto inner = face.reduced(1.3f);
    juce::ColourGradient softSides(
        juce::Colours::black.withAlpha(0.28f),
        inner.getX(),
        0.0f,
        juce::Colours::black.withAlpha(0.29f),
        inner.getRight(),
        0.0f,
        false);
    softSides.addColour(0.23, juce::Colours::transparentBlack);
    softSides.addColour(0.77, juce::Colours::transparentBlack);
    g.setGradientFill(softSides);
    g.fillRoundedRectangle(inner, kCorner - 1.0f);

    const auto edge = face.reduced(0.55f);
    juce::ColourGradient bevel(
        kSecondary.withAlpha(0.8f), 0.0f, edge.getY(), kEdge.withAlpha(0.85f), 0.0f, edge.getBottom(), false);
    bevel.addColour(0.64, kEdge.darker(0.32f));
    g.setGradientFill(bevel);
    g.drawRoundedRectangle(edge, kCorner - 0.4f, 1.0f);

    if (!accent.isTransparent())
    {
        g.setColour(accent.withAlpha(highlighted ? 1.0f : 0.93f));
        g.drawRoundedRectangle(edge, kCorner - 0.4f, 1.15f);
    }
}

void drawGraphiteButtonCaption(
    juce::Graphics& g,
    const juce::Button& button,
    juce::Colour colour,
    juce::Rectangle<int> bounds,
    juce::Justification alignment = juce::Justification::centred)
{
    // Keep unit symbols such as dB in their conventional case.
    const auto text = button.getButtonText();
    const auto label = text.endsWith(" dB") ? text : text.toUpperCase();
    const auto captionHeight = std::min(19.5f, static_cast<float>(bounds.getHeight()));
    g.setFont(juce::Font(juce::FontOptions(captionHeight)).withHorizontalScale(0.73f).withExtraKerningFactor(0.09f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawFittedText(label, bounds.translated(0, 1), alignment, 1);
    g.setColour(colour);
    g.drawFittedText(label, bounds, alignment, 1);
}

juce::Image makeGraphiteTexture()
{
    constexpr int kWidth = 128;
    constexpr int kHeight = 112;
    constexpr auto encoded =
#include "GraphiteTexture.inc"
        ;

    juce::Image tile(juce::Image::ARGB, kWidth * 2, kHeight * 2, true);
    juce::MemoryOutputStream compressed;
    if (!juce::Base64::convertFromBase64(compressed, encoded))
    {
        return tile;
    }

    juce::MemoryInputStream source(compressed.getData(), compressed.getDataSize(), false);
    juce::GZIPDecompressorInputStream stream(&source, false, juce::GZIPDecompressorInputStream::gzipFormat);
    std::array<juce::uint8, kWidth * kHeight> samples{};
    if (stream.read(samples.data(), static_cast<int>(samples.size())) != static_cast<int>(samples.size()))
    {
        return tile;
    }

    // A brightness bias along a sampled edge would otherwise repeat as a vertical line.
    std::array<int, kWidth> columnTotals{};
    for (int y = 0; y < kHeight; ++y)
    {
        for (int x = 0; x < kWidth; ++x)
        {
            columnTotals[x] += samples[y * kWidth + x];
        }
    }

    for (int y = 0; y < kHeight; ++y)
    {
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

void drawGraphiteMetalCap(juce::Graphics& g, juce::Rectangle<float> face, juce::Colour mark, bool active)
{
    using namespace colors::graphite;
    if (face.isEmpty())
    {
        return;
    }

    constexpr float kCorner = 3.2f;
    for (int layer = 3; layer > 0; --layer)
    {
        const auto spread = static_cast<float>(layer) * 0.6f;
        g.setColour(juce::Colours::black.withAlpha(0.24f));
        g.fillRoundedRectangle(face.expanded(spread).translated(0.0f, 1.7f), kCorner + spread);
    }

    const auto centre = active ? kMetalLight.brighter(0.16f) : kMetalLight;
    const auto low = active ? kMetalDark.brighter(0.09f) : kMetalDark;
    juce::ColourGradient body(
        centre.brighter(0.12f), 0.0f, face.getY(), low.brighter(0.05f), 0.0f, face.getBottom(), false);
    body.addColour(0.2, centre);
    body.addColour(0.56, low);
    body.addColour(0.8, low.darker(0.19f));
    g.setGradientFill(body);
    g.fillRoundedRectangle(face, kCorner);

    const auto inner = face.reduced(0.7f);
    juce::ColourGradient shade(
        juce::Colours::black.withAlpha(0.32f),
        inner.getX(),
        0.0f,
        juce::Colours::black.withAlpha(0.27f),
        inner.getRight(),
        0.0f,
        false);
    shade.addColour(0.29, juce::Colours::transparentBlack);
    shade.addColour(0.74, juce::Colours::transparentBlack);
    g.setGradientFill(shade);
    g.fillRoundedRectangle(inner, kCorner - 0.5f);

    const auto rim = face.reduced(0.45f);
    juce::ColourGradient bevel(
        kText.withAlpha(0.72f), 0.0f, rim.getY(), kSecondary.withAlpha(0.44f), 0.0f, rim.getBottom(), false);
    bevel.addColour(0.67, juce::Colours::black.withAlpha(0.54f));
    g.setGradientFill(bevel);
    g.drawRoundedRectangle(rim, kCorner - 0.3f, 0.9f);

    const auto markWidth = face.getWidth() * 0.58f;
    const auto markFace = juce::Rectangle<float>(markWidth, 1.25f).withCentre(face.getCentre().translated(0.0f, 0.2f));
    g.setColour(kGroove.withAlpha(0.85f));
    g.fillRoundedRectangle(markFace.expanded(0.6f).translated(0.0f, 0.35f), 0.8f);
    g.setColour(mark);
    g.fillRoundedRectangle(markFace, 0.6f);
}

void drawGraphiteFader(juce::Graphics& g, juce::Slider& slider, float x, float position)
{
    using namespace colors::graphite;
    const bool sideFader = slider.getComponentID() != "eq-band-fader";
    const float slotWidth = sideFader ? 6.0f : 4.2f;
    constexpr float kTickSpacing = 9.0f;
    const float top = slider.getPositionOfValue(slider.getMaximum());
    const float bottom = slider.getPositionOfValue(slider.getMinimum());
    const float rest = slider.getMinimum() < 0.0 ? slider.getPositionOfValue(0.0) : bottom;
    const juce::Rectangle<float> slot(x - slotWidth / 2.0f, top, slotWidth, bottom - top);

    g.setColour(kSecondary.withAlpha(0.24f));
    g.fillRoundedRectangle(slot.translated(0.55f, 0.9f), 2.0f);
    g.setColour(kGroove);
    g.fillRoundedRectangle(slot, 2.0f);
    const auto active = juce::Rectangle<float>(x - 0.75f, std::min(rest, position), 1.5f, std::abs(rest - position));
    const auto halo = active.expanded(1.45f, 0.0f);
    juce::ColourGradient glow(
        kAccent.withAlpha(0.0f), halo.getX(), 0.0f, kAccent.withAlpha(0.0f), halo.getRight(), 0.0f, false);
    glow.addColour(0.5, kAccent.withAlpha(0.28f));
    g.setGradientFill(glow);
    g.fillRoundedRectangle(halo, 1.8f);

    g.setColour(kAccent.interpolatedWith(juce::Colours::white, 0.27f));
    g.fillRoundedRectangle(active, 0.75f);

    if (sideFader)
    {
        g.setColour(kSecondary.withAlpha(0.6f));
        for (auto tick = top + 2.0f; tick <= bottom; tick += kTickSpacing)
        {
            g.drawHorizontalLine(juce::roundToInt(tick), x + 9.0f, x + 18.0f);
        }
    }

    const auto capWidth = std::min(sideFader ? 39.0f : 28.0f, static_cast<float>(slider.getWidth()) - 4.0f);
    const auto face = juce::Rectangle<float>(capWidth, sideFader ? 20.0f : 14.0f).withCentre({x, position});
    drawGraphiteMetalCap(
        g, face, sideFader ? kAccent.interpolatedWith(kText, 0.3f) : kText, slider.isMouseOverOrDragging());
}

class HardwareGraphiteLookAndFeel final : public MatchGEQLookAndFeel
{
public:
    HardwareGraphiteLookAndFeel();

    void drawLinearSlider(
        juce::Graphics&,
        int x,
        int y,
        int width,
        int height,
        float sliderPos,
        float minSliderPos,
        float maxSliderPos,
        juce::Slider::SliderStyle,
        juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down)
        override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawHeader(juce::Graphics&, juce::Rectangle<int>, int leftButtonEnd, int rightButtonStart) const override;
    std::array<int, 4> headerButtonWidths() const override;
    juce::BorderSize<int> headerButtonInsets() const override;
    juce::Font panelFont(float height) const override;
    juce::Font scaleFont() const override;
    juce::Font frequencyFont() const override;
    int scaleGutter() const override;
    float plotCornerRadius() const override;
    void drawPlotRim(juce::Graphics&, juce::Rectangle<float>) const override;
    juce::Rectangle<float> plotGridBounds(juce::Rectangle<float>) const override;
    juce::Rectangle<float> plotScaleBounds(juce::Rectangle<float>) const override;
    juce::Font plotAxisFont() const override;
    void drawPlotLegend(
        juce::Graphics&,
        juce::Rectangle<float> bounds,
        float plotRight,
        bool showSuggestion,
        bool showReference) const override;
    int scaleTextGap() const override;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
    void drawFrequencyRange(
        juce::Graphics&,
        juce::Rectangle<int>,
        float lowX,
        float highX,
        float lowFadeX,
        float highFadeX,
        float lowBand,
        float highBand,
        bool lowActive,
        bool highActive) const override;
    void drawBandGridLine(juce::Graphics&, int y, float left, float right, bool isZero) const override;
    void drawBandMinorTick(juce::Graphics&, int y, float left, float right) const override;
    juce::String formatBandFrequency(float hz) const override;
};

} // namespace

void MatchGEQLookAndFeel::drawGraphitePanel(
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

void MatchGEQLookAndFeel::drawGraphitePanel(juce::Graphics& g, juce::Rectangle<int> bounds)
{
    using namespace colors::graphite;
    drawGraphitePanel(g, bounds.toFloat().reduced(0.5f), kChassis.brighter(0.04f), kChassis.darker(0.26f), 6.0f);
}

MatchGEQLookAndFeel::MatchGEQLookAndFeel()
{
    setColour(juce::ResizableWindow::backgroundColourId, colors::kBackground);

    setColour(juce::Slider::backgroundColourId, colors::kSliderGroove);
    setColour(juce::Slider::thumbColourId, colors::kSliderThumbTop);
    setColour(juce::Slider::trackColourId, colors::kSliderActiveFill);
    setColour(juce::Slider::textBoxTextColourId, colors::kTextPrimary);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);

    setColour(juce::Label::textColourId, colors::kTextPrimary);
    setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);

    setColour(juce::TextButton::buttonColourId, colors::kButtonBackground);
    setColour(juce::TextButton::textColourOffId, colors::kTextPrimary);
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);

    setColour(juce::ComboBox::backgroundColourId, colors::kButtonBackground);
    setColour(juce::ComboBox::textColourId, colors::kTextPrimary);
    setColour(juce::ComboBox::outlineColourId, colors::kSliderBorder);
    setColour(juce::ComboBox::arrowColourId, colors::kTextSecondary);

    setColour(juce::PopupMenu::backgroundColourId, colors::kPanelBackground);
    setColour(juce::PopupMenu::textColourId, colors::kTextPrimary);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colors::kSliderActiveFill);
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

    setColour(plotTopColourId, colors::kBackground.darker(0.3f));
    setColour(plotBottomColourId, colors::kBackground.brighter(0.05f));
    setColour(plotGridColourId, colors::kGridMajor);
    setColour(plotMajorGridColourId, juce::Colours::white.withAlpha(0.12f));
    setColour(secondaryTextColourId, colors::kTextSecondary);
    setColour(activeCurveColourId, colors::kCurveActive);
    setColour(suggestedCurveColourId, colors::kCurveSuggested);
    setColour(referenceCurveColourId, colors::kRefSpectrum);
    setColour(legendBackgroundColourId, colors::kBackground.withAlpha(0.72f));
}

std::unique_ptr<MatchGEQLookAndFeel> MatchGEQLookAndFeel::create(bool graphite)
{
    if (graphite)
    {
        return std::make_unique<HardwareGraphiteLookAndFeel>();
    }
    return std::make_unique<MatchGEQLookAndFeel>();
}

const MatchGEQLookAndFeel& MatchGEQLookAndFeel::forComponent(const juce::Component& component)
{
    if (const auto* theme = dynamic_cast<const MatchGEQLookAndFeel*>(&component.getLookAndFeel()))
    {
        return *theme;
    }
    static const MatchGEQLookAndFeel fallback;
    return fallback;
}

HardwareGraphiteLookAndFeel::HardwareGraphiteLookAndFeel()
{
    using namespace colors::graphite;
    setColour(juce::ResizableWindow::backgroundColourId, kChassis);
    setColour(juce::Slider::textBoxTextColourId, kText);
    setColour(juce::TextButton::buttonColourId, kMetalDark);
    setColour(juce::TextButton::textColourOffId, kText);
    setColour(plotTopColourId, kPlot.darker(0.25f));
    setColour(plotBottomColourId, kPlot);
    setColour(plotGridColourId, kGrid);
    setColour(plotMajorGridColourId, kSecondary.withAlpha(0.36f));
    setColour(secondaryTextColourId, kText.withAlpha(0.90f));
    setColour(activeCurveColourId, kText);
    setColour(suggestedCurveColourId, kSuggestion);
    setColour(referenceCurveColourId, kReference);
    setColour(legendBackgroundColourId, kPlot.withAlpha(0.92f));
}

void HardwareGraphiteLookAndFeel::drawLinearSlider(
    juce::Graphics& g,
    int x,
    int y,
    int width,
    int height,
    float sliderPos,
    float minSliderPos,
    float maxSliderPos,
    juce::Slider::SliderStyle style,
    juce::Slider& slider)
{
    if (style == juce::Slider::LinearVertical)
    {
        drawGraphiteFader(g, slider, static_cast<float>(x + width / 2), sliderPos);
    }
    else
    {
        MatchGEQLookAndFeel::drawLinearSlider(
            g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
    }
}

void HardwareGraphiteLookAndFeel::drawButtonBackground(
    juce::Graphics& g,
    juce::Button& button,
    const juce::Colour& background,
    bool highlighted,
    bool down)
{
    using namespace colors::graphite;
    const auto& id = button.getComponentID();
    const bool emphasized =
        button.isEnabled() && (id == "match-apply" || (id == "match-option" && button.getToggleState()));
    const auto accent = emphasized ? kAccent : juce::Colours::transparentBlack;
    const auto tone = emphasized ? background.darker(0.11f) : background;
    drawGraphiteButtonFace(g, graphiteButtonFace(button), tone, accent, highlighted, down);
}

void HardwareGraphiteLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto colourId =
        button.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId;
    const auto colour = button.findColour(colourId).withMultipliedAlpha(button.isEnabled() ? 1.0f : 0.43f);
    const auto& id = button.getComponentID();
    const auto face = graphiteButtonFace(button).toNearestInt();
    if (id == "match-settings" || id == "match-references")
    {
        auto textBounds = face.withTrimmedLeft(13).withTrimmedRight(22);
        const bool references = id == "match-references";
        if (references)
        {
            textBounds = textBounds.withHeight(19);
        }
        drawGraphiteButtonCaption(
            g,
            button,
            colour,
            textBounds,
            references ? juce::Justification::centredLeft : juce::Justification::centred);
        g.setColour(colour);
        const auto x = static_cast<float>(face.getRight() - 13);
        const auto y = static_cast<float>(face.getCentreY());
        juce::Path chevron;
        chevron.startNewSubPath(x - 4.0f, y - 2.0f);
        chevron.lineTo(x, y + 2.0f);
        chevron.lineTo(x + 4.0f, y - 2.0f);
        g.strokePath(chevron, juce::PathStrokeType(1.25f));
        return;
    }
    drawGraphiteButtonCaption(g, button, colour, face.reduced(4, 0));
}

void HardwareGraphiteLookAndFeel::drawLabel(juce::Graphics& g, juce::Label& label)
{
    if (label.getComponentID() == "match-popup")
    {
        drawGraphitePanel(g, label.getLocalBounds().withTrimmedBottom(2));
    }
    else
    {
        MatchGEQLookAndFeel::drawLabel(g, label);
    }
}

void HardwareGraphiteLookAndFeel::drawToggleButton(
    juce::Graphics& g,
    juce::ToggleButton& button,
    bool highlighted,
    bool down)
{
    using namespace colors::graphite;
    const auto accent = button.getToggleState() ? colors::kBypassOn : juce::Colours::transparentBlack;
    drawGraphiteButtonFace(g, graphiteButtonFace(button), kMetalDark, accent, highlighted, down);
    drawGraphiteButtonCaption(g, button, kText, graphiteButtonFace(button).toNearestInt().reduced(4, 0));
}

void MatchGEQLookAndFeel::drawLinearSlider(
    juce::Graphics& g,
    int x,
    int y,
    int width,
    int height,
    float sliderPos,
    float minSliderPos,
    float maxSliderPos,
    juce::Slider::SliderStyle style,
    juce::Slider& slider)
{
    if (style == juce::Slider::LinearVertical)
    {
        auto trackX = static_cast<float>(x + width / 2);
        auto trackTop = static_cast<float>(y);
        auto trackBottom = static_cast<float>(y + height);
        auto centerY = (trackTop + trackBottom) * 0.5f;

        // Track groove
        constexpr float trackWidth = 2.0f;
        g.setColour(slider.getMinimum() < 0.0 ? colors::kSliderGroove.withAlpha(0.38f) : colors::kSliderGroove);
        g.fillRoundedRectangle(trackX - trackWidth * 0.5f, trackTop, trackWidth, trackBottom - trackTop, 1.5f);

        // Active fill: unipolar (min>=0) → bottom to thumb; bipolar → center to thumb
        if (slider.getMinimum() >= 0.0)
        {
            if (trackBottom - sliderPos > 1.0f)
            {
                g.setColour(colors::kSliderActiveFill);
                g.fillRoundedRectangle(
                    trackX - trackWidth * 0.5f, sliderPos, trackWidth, trackBottom - sliderPos, 1.5f);
            }
        }
        else
        {
            float fillTop = std::min(sliderPos, centerY);
            float fillBottom = std::max(sliderPos, centerY);
            if (fillBottom - fillTop > 1.0f)
            {
                g.setColour(colors::kSliderActiveFill);
                g.fillRoundedRectangle(trackX - trackWidth * 0.5f, fillTop, trackWidth, fillBottom - fillTop, 1.5f);
            }
        }

        // Thumb
        constexpr float thumbW = 19.0f;
        constexpr float thumbH = 8.0f;
        auto thumbRect = juce::Rectangle<float>(thumbW, thumbH).withCentre({trackX, sliderPos});

        // Drop shadow
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRoundedRectangle(thumbRect.translated(0, 1).expanded(0.25f), 2.0f);

        // Body gradient — brighter on hover/drag
        bool hovered = slider.isMouseOverOrDragging();
        auto thumbTop = hovered ? colors::kSliderThumbTop.brighter(0.18f) : colors::kSliderThumbTop;
        auto thumbBot = hovered ? colors::kSliderThumbBot.brighter(0.13f) : colors::kSliderThumbBot;
        juce::ColourGradient bodyGrad(
            thumbTop, thumbRect.getX(), thumbRect.getY(), thumbBot, thumbRect.getX(), thumbRect.getBottom(), false);
        g.setGradientFill(bodyGrad);
        g.fillRoundedRectangle(thumbRect, 2.0f);

        // Border
        g.setColour(colors::kSliderBorder.withAlpha(0.85f));
        g.drawRoundedRectangle(thumbRect, 2.0f, 1.0f);
    }
    else if (style == juce::Slider::LinearHorizontal)
    {
        float trackY = static_cast<float>(y + height / 2);
        float trackLeft = static_cast<float>(x);
        float trackRight = static_cast<float>(x + width);

        // Track
        g.setColour(colors::kSliderGroove);
        g.fillRoundedRectangle(trackLeft, trackY - 1.5f, trackRight - trackLeft, 3.0f, 1.5f);

        // Active fill
        g.setColour(colors::kSliderActiveFill);
        g.fillRoundedRectangle(trackLeft, trackY - 1.5f, sliderPos - trackLeft, 3.0f, 1.5f);

        // Thumb — round
        constexpr float thumbSize = 14.0f;
        auto thumbBounds = juce::Rectangle<float>(thumbSize, thumbSize).withCentre({sliderPos, trackY});

        juce::ColourGradient thumbGrad(
            colors::kSliderThumbTop,
            thumbBounds.getX(),
            thumbBounds.getY(),
            colors::kSliderThumbBot,
            thumbBounds.getX(),
            thumbBounds.getBottom(),
            false);
        g.setGradientFill(thumbGrad);
        g.fillEllipse(thumbBounds);

        g.setColour(colors::kSliderBorder);
        g.drawEllipse(thumbBounds, 1.0f);
    }
    else
    {
        LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
    }
}

void MatchGEQLookAndFeel::drawButtonBackground(
    juce::Graphics& g,
    juce::Button& button,
    const juce::Colour& backgroundColour,
    bool isHighlighted,
    bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    auto baseColour = backgroundColour.withAlpha(1.0f);
    const bool isMatchButton = button.getButtonText() == "Match";
    if (isMatchButton)
    {
        baseColour = colors::kButtonBackground.brighter(0.04f);
    }

    if (isDown)
    {
        baseColour = baseColour.brighter(0.08f);
    }
    else if (isHighlighted)
    {
        baseColour = baseColour.brighter(0.04f);
    }

    g.setColour(baseColour);
    g.fillRoundedRectangle(bounds, 5.0f);

    auto border = isMatchButton ? colors::kSliderActiveFill.withAlpha(0.58f) : colors::kSliderBorder.withAlpha(0.45f);
    g.setColour(border);
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);

    if (isMatchButton)
    {
        g.setColour(colors::kSliderActiveFill.withAlpha(0.78f));
        g.fillRoundedRectangle(bounds.withTrimmedRight(bounds.getWidth() - 3.0f), 2.5f);
    }
}

void MatchGEQLookAndFeel::drawButtonText(
    juce::Graphics& g,
    juce::TextButton& button,
    bool /*isHighlighted*/,
    bool /*isDown*/)
{
    g.setFont(juce::FontOptions(kButtonFontSize));
    auto colourId = button.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId;
    g.setColour(button.findColour(colourId));
    g.drawText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
}

void MatchGEQLookAndFeel::drawToggleButton(
    juce::Graphics& g,
    juce::ToggleButton& button,
    bool isHighlighted,
    bool isDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);

    auto baseColour = button.getToggleState()
        ? colors::kBypassOn.withAlpha(0.20f).overlaidWith(colors::kButtonBackground)
        : colors::kButtonBackground;
    if (isDown)
    {
        baseColour = baseColour.brighter(0.08f);
    }
    else if (isHighlighted)
    {
        baseColour = baseColour.brighter(0.04f);
    }

    g.setColour(baseColour);
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(button.getToggleState() ? colors::kBypassOn.withAlpha(0.70f) : colors::kSliderBorder.withAlpha(0.45f));
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);

    g.setFont(juce::FontOptions(kButtonFontSize));
    g.setColour(button.getToggleState() ? juce::Colours::white : colors::kTextPrimary);
    g.drawText(button.getButtonText(), bounds, juce::Justification::centred);
}

void MatchGEQLookAndFeel::drawComboBox(
    juce::Graphics& g,
    int width,
    int height,
    bool,
    int,
    int,
    int,
    int,
    juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0, 0, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);

    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

    // Arrow
    auto arrowX = static_cast<float>(width) - 18.0f;
    auto arrowCY = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.addTriangle(arrowX, arrowCY - 3.0f, arrowX + 10.0f, arrowCY - 3.0f, arrowX + 5.0f, arrowCY + 3.0f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.fillPath(arrow);
}

juce::Font MatchGEQLookAndFeel::getLabelFont(juce::Label&)
{
    return juce::Font(juce::FontOptions(12.0f));
}

void MatchGEQLookAndFeel::drawHeader(juce::Graphics& g, juce::Rectangle<int> bounds, int, int) const
{
    juce::ColourGradient grad(
        colors::kHeaderTop, 0.0f, 0.0f, colors::kHeaderBottom, 0.0f, static_cast<float>(bounds.getHeight()), false);
    g.setGradientFill(grad);
    g.fillRect(bounds);

    g.setColour(juce::Colours::black.withAlpha(0.25f));
    g.drawHorizontalLine(bounds.getHeight() - 1, 0.0f, static_cast<float>(bounds.getWidth()));

    g.setColour(colors::kTextPrimary.withAlpha(0.92f));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("MatchGEQ", bounds, juce::Justification::centred, false);
}

void HardwareGraphiteLookAndFeel::drawHeader(
    juce::Graphics& g,
    juce::Rectangle<int> bounds,
    int leftButtonEnd,
    int rightButtonStart) const
{
    const auto middle = bounds.getWidth() / 2;
    const auto y = bounds.getHeight() / 2;
    constexpr int kTitleHalfWidth = 116;
    g.setColour(colors::graphite::kEdge);
    g.drawHorizontalLine(y, static_cast<float>(leftButtonEnd + 16), static_cast<float>(middle - kTitleHalfWidth));
    g.drawHorizontalLine(y, static_cast<float>(middle + kTitleHalfWidth), static_cast<float>(rightButtonStart - 16));
    g.setFont(graphiteFont(32.0f, 0.19f));
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.drawText("MATCHGEQ", bounds.translated(0, 1), juce::Justification::centred, false);
    g.setColour(colors::graphite::kText);
    g.drawText("MATCHGEQ", bounds, juce::Justification::centred, false);
}

std::array<int, 4> MatchGEQLookAndFeel::headerButtonWidths() const
{
    return {82, 66, 62, 74};
}

std::array<int, 4> HardwareGraphiteLookAndFeel::headerButtonWidths() const
{
    return {114, 88, 85, 92};
}

juce::BorderSize<int> MatchGEQLookAndFeel::headerButtonInsets() const
{
    return {6, 8, 6, 8};
}

juce::BorderSize<int> HardwareGraphiteLookAndFeel::headerButtonInsets() const
{
    return {3, 8, 3, 1};
}

juce::Font MatchGEQLookAndFeel::panelFont(float height) const
{
    return juce::Font(juce::FontOptions(height));
}

juce::Font HardwareGraphiteLookAndFeel::panelFont(float height) const
{
    return graphiteFont(height + 2.5f);
}

juce::Font MatchGEQLookAndFeel::scaleFont() const
{
    return panelFont(10.0f);
}

juce::Font HardwareGraphiteLookAndFeel::scaleFont() const
{
    return graphiteFont(17.0f);
}

juce::Font MatchGEQLookAndFeel::frequencyFont() const
{
    return panelFont(13.0f);
}

juce::Font HardwareGraphiteLookAndFeel::frequencyFont() const
{
    return graphiteFont(17.0f, 0.025f);
}

int MatchGEQLookAndFeel::scaleGutter() const
{
    return 30;
}

int HardwareGraphiteLookAndFeel::scaleGutter() const
{
    return 51;
}

float MatchGEQLookAndFeel::plotCornerRadius() const
{
    return 0.0f;
}

float HardwareGraphiteLookAndFeel::plotCornerRadius() const
{
    return colors::graphite::kPlotCornerRadius;
}

void MatchGEQLookAndFeel::drawPlotRim(juce::Graphics&, juce::Rectangle<float>) const {}

void HardwareGraphiteLookAndFeel::drawPlotRim(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    using namespace colors::graphite;
    const auto rim = bounds.reduced(0.7f);
    g.setColour(juce::Colours::black.withAlpha(0.64f * kFrameOpacity));
    g.drawRoundedRectangle(rim.reduced(1.0f), kPlotCornerRadius - 1.7f, 1.2f);

    juce::ColourGradient bevel(
        kSecondary.withAlpha(0.68f), 0.0f, rim.getY(), kSecondary.withAlpha(0.67f), 0.0f, rim.getBottom(), false);
    bevel.addColour(0.045, kEdge.withAlpha(0.59f));
    bevel.addColour(0.955, kEdge.withAlpha(0.59f));
    bevel.multiplyOpacity(kFrameOpacity);
    g.setGradientFill(bevel);
    g.drawRoundedRectangle(rim, kPlotCornerRadius - 0.7f, 1.15f);
}

juce::Rectangle<float> MatchGEQLookAndFeel::plotGridBounds(juce::Rectangle<float> bounds) const
{
    return bounds;
}

juce::Rectangle<float> MatchGEQLookAndFeel::plotScaleBounds(juce::Rectangle<float> bounds) const
{
    return bounds.reduced(0.0f, bounds.getHeight() * 0.05f);
}

juce::Rectangle<float> HardwareGraphiteLookAndFeel::plotGridBounds(juce::Rectangle<float> bounds) const
{
    return plotScaleBounds(bounds);
}

juce::Rectangle<float> HardwareGraphiteLookAndFeel::plotScaleBounds(juce::Rectangle<float> bounds) const
{
    constexpr float kAxisMargin = 28.0f;
    return bounds.reduced(0.0f, kAxisMargin);
}

juce::Font MatchGEQLookAndFeel::plotAxisFont() const
{
    return panelFont(10.0f);
}

juce::Font HardwareGraphiteLookAndFeel::plotAxisFont() const
{
    return graphiteFont(16.0f, 0.02f);
}

namespace
{

struct PlotLegendEntry
{
    const char* text;
    juce::Colour colour;
    bool visible;
    bool dashed;
};

void drawPlotSwatch(
    juce::Graphics& g,
    const PlotLegendEntry& entry,
    juce::Point<float> start,
    float length,
    float thickness)
{
    const auto end = start.translated(length, 0.0f);
    g.setColour(entry.colour);
    if (entry.dashed)
    {
        constexpr float kDashes[] = {4.0f, 3.0f};
        juce::Path line;
        line.startNewSubPath(start);
        line.lineTo(end);
        juce::Path dashed;
        juce::PathStrokeType(thickness).createDashedStroke(dashed, line, kDashes, 2);
        g.fillPath(dashed);
    }
    else
    {
        g.drawLine({start, end}, thickness);
    }
}

} // namespace

void MatchGEQLookAndFeel::drawPlotLegend(
    juce::Graphics& g,
    juce::Rectangle<float> bounds,
    float plotRight,
    bool showSuggestion,
    bool showReference) const
{
    const PlotLegendEntry entries[] = {
        {"EQ", findColour(activeCurveColourId), true, false},
        {"Suggested", findColour(suggestedCurveColourId), showSuggestion, false},
        {"Reference", findColour(referenceCurveColourId), showReference, true},
    };
    constexpr float kWidth = 96.0f;
    constexpr float kRowHeight = 16.0f;
    constexpr float kPaddingX = 6.0f;
    constexpr float kPaddingY = 5.0f;
    constexpr float kSwatchWidth = 12.0f;
    constexpr float kSwatchGap = 4.0f;
    const auto rowCount = 1 + static_cast<int>(showSuggestion) + static_cast<int>(showReference);
    const auto height = kPaddingY * 2.0f + static_cast<float>(rowCount) * kRowHeight;
    const juce::Rectangle<float> legend(plotRight - kWidth - 4.0f, bounds.getY() + 4.0f, kWidth, height);

    g.setColour(findColour(legendBackgroundColourId));
    g.fillRoundedRectangle(legend, 3.0f);
    g.setColour(findColour(plotGridColourId));
    g.drawRoundedRectangle(legend, 3.0f, 0.75f);
    g.setFont(panelFont(10.0f));

    auto row = legend.reduced(kPaddingX, kPaddingY);
    for (const auto& entry : entries)
    {
        if (!entry.visible)
        {
            continue;
        }
        const auto item = row.removeFromTop(kRowHeight);
        drawPlotSwatch(g, entry, {item.getX(), item.getCentreY()}, kSwatchWidth, entry.dashed ? 1.5f : 1.0f);
        g.setColour(findColour(secondaryTextColourId));
        g.drawText(entry.text, item.withTrimmedLeft(kSwatchWidth + kSwatchGap), juce::Justification::centredLeft);
    }
}

void HardwareGraphiteLookAndFeel::drawPlotLegend(
    juce::Graphics& g,
    juce::Rectangle<float> bounds,
    float,
    bool showSuggestion,
    bool showReference) const
{
    const PlotLegendEntry entries[] = {
        {"Effective EQ", findColour(activeCurveColourId), true, false},
        {"Suggestion", findColour(suggestedCurveColourId), showSuggestion, false},
        {"Reference", findColour(referenceCurveColourId), showReference, true},
    };
    constexpr float kSwatchWidth = 23.0f;
    constexpr float kSwatchGap = 8.0f;
    constexpr float kItemGap = 24.0f;
    const auto font = graphiteFont(15.0f, 0.025f);
    const auto headerHeight = plotGridBounds(bounds).getY() - bounds.getY();
    const auto header = bounds.withHeight(headerHeight);
    const auto itemWidth = [&](const PlotLegendEntry& entry)
    { return kSwatchWidth + kSwatchGap + juce::GlyphArrangement::getStringWidth(font, entry.text); };

    float width = -kItemGap;
    for (const auto& entry : entries)
    {
        if (entry.visible)
        {
            width += itemWidth(entry) + kItemGap;
        }
    }

    auto row = header.withSizeKeepingCentre(width, headerHeight);
    g.setFont(font);
    for (const auto& entry : entries)
    {
        if (!entry.visible)
        {
            continue;
        }
        const auto item = row.removeFromLeft(itemWidth(entry));
        drawPlotSwatch(g, entry, {item.getX(), item.getCentreY()}, kSwatchWidth, 1.7f);
        g.setColour(findColour(secondaryTextColourId));
        g.drawText(
            entry.text,
            item.withTrimmedLeft(kSwatchWidth + kSwatchGap).withTrimmedRight(-1.0f),
            juce::Justification::centredLeft,
            false);
        row.removeFromLeft(kItemGap);
    }
}

int MatchGEQLookAndFeel::scaleTextGap() const
{
    return 3;
}

int HardwareGraphiteLookAndFeel::scaleTextGap() const
{
    return 20;
}

juce::Font HardwareGraphiteLookAndFeel::getLabelFont(juce::Label& label)
{
    const auto* slider = dynamic_cast<const juce::Slider*>(label.getParentComponent());
    if (slider != nullptr && slider->getSliderStyle() == juce::Slider::LinearVertical)
    {
        return graphiteFont(slider->getComponentID() == "eq-band-fader" ? 14.5f : 18.5f);
    }
    return MatchGEQLookAndFeel::getLabelFont(label);
}

juce::Label* HardwareGraphiteLookAndFeel::createSliderTextBox(juce::Slider& slider)
{
    auto* label = MatchGEQLookAndFeel::createSliderTextBox(slider);
    if (slider.getComponentID() == "eq-band-fader")
    {
        label->setColour(juce::Label::textColourId, colors::graphite::kSecondary);
    }
    return label;
}

juce::Slider::SliderLayout HardwareGraphiteLookAndFeel::getSliderLayout(juce::Slider& slider)
{
    auto layout = MatchGEQLookAndFeel::getSliderLayout(slider);
    if (slider.getComponentID() == "eq-band-fader")
    {
        constexpr int kBandReadoutLift = 6;
        constexpr int kBandReadoutGap = 10;
        layout.textBoxBounds.translate(0, -kBandReadoutLift);
        layout.sliderBounds.removeFromBottom(kBandReadoutGap);
    }
    return layout;
}

void MatchGEQLookAndFeel::drawBandGridLine(juce::Graphics& g, int y, float left, float right, bool isZero) const
{
    g.setColour(isZero ? juce::Colours::white.withAlpha(0.20f) : colors::kGridMajor);
    g.drawHorizontalLine(y, left, right);
}

void MatchGEQLookAndFeel::drawBandMinorTick(juce::Graphics&, int, float, float) const {}

namespace
{

void drawScaleTicks(juce::Graphics& g, int y, float left, float right, float length)
{
    constexpr float kGap = 2.5f;
    g.drawHorizontalLine(y, left - kGap - length, left - kGap);
    g.drawHorizontalLine(y, right + kGap, right + kGap + length);
}

} // namespace

juce::String MatchGEQLookAndFeel::formatBandFrequency(float hz) const
{
    return hz >= 1000.0f ? juce::String(hz / 1000.0f, 1) + "k" : juce::String(static_cast<int>(hz));
}

juce::String HardwareGraphiteLookAndFeel::formatBandFrequency(float hz) const
{
    const bool isKilohertz = hz >= 1000.0f;
    auto label = juce::String(isKilohertz ? hz / 1000.0f : hz, 2).trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    return isKilohertz ? label + "k" : label;
}

void HardwareGraphiteLookAndFeel::drawBandGridLine(juce::Graphics& g, int y, float left, float right, bool isZero) const
{
    g.setColour(colors::graphite::kSecondary.withAlpha(0.7f));
    drawScaleTicks(g, y, left, right, 10.0f);
    if (isZero)
    {
        g.setColour(colors::graphite::kEdge);
        g.drawHorizontalLine(y, left, right);
    }
}

void HardwareGraphiteLookAndFeel::drawBandMinorTick(juce::Graphics& g, int y, float left, float right) const
{
    g.setColour(colors::graphite::kSecondary.withAlpha(0.53f));
    drawScaleTicks(g, y, left, right, 4.5f);
}

namespace
{

juce::Path rangeEnvelope(float width, float top, float bottom, float lowX, float highX, float lowFadeX, float highFadeX)
{
    juce::Path path;
    path.startNewSubPath(0.0f, bottom);
    path.lineTo(lowFadeX, bottom);
    path.lineTo(lowX, top);
    path.lineTo(highX, top);
    path.lineTo(highFadeX, bottom);
    path.lineTo(width, bottom);
    path.closeSubPath();
    return path;
}

} // namespace

void MatchGEQLookAndFeel::drawFrequencyRange(
    juce::Graphics& g,
    juce::Rectangle<int> bounds,
    float lowX,
    float highX,
    float lowFadeX,
    float highFadeX,
    float,
    float,
    bool lowActive,
    bool highActive) const
{
    constexpr float kTrackH = 2.0f;
    constexpr float kHandleR = 5.0f;
    const auto w = static_cast<float>(bounds.getWidth());
    const auto h = static_cast<float>(bounds.getHeight());
    const auto trackY = h * 0.5f;
    const auto trap = rangeEnvelope(w, 0.0f, h, lowX, highX, lowFadeX, highFadeX);
    g.setColour(colors::kCurveActive.withAlpha(0.08f));
    g.fillPath(trap);

    // Track: inactive portions
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.fillRect(0.0f, trackY - kTrackH * 0.5f, w, kTrackH);

    // Track: active segment between handles
    g.setColour(colors::kSliderActiveFill);
    g.fillRect(lowX, trackY - kTrackH * 0.5f, highX - lowX, kTrackH);

    // Handles
    auto drawHandle = [&](float x, bool active)
    {
        juce::Colour fill =
            active ? colors::kSliderActiveFill.withAlpha(1.0f) : colors::kSliderActiveFill.withAlpha(0.75f);
        g.setColour(fill);
        g.fillEllipse(x - kHandleR, trackY - kHandleR, kHandleR * 2.0f, kHandleR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.drawEllipse(x - kHandleR, trackY - kHandleR, kHandleR * 2.0f, kHandleR * 2.0f, 1.0f);
    };

    drawHandle(lowX, lowActive);
    drawHandle(highX, highActive);
}

void HardwareGraphiteLookAndFeel::drawFrequencyRange(
    juce::Graphics& g,
    juce::Rectangle<int> bounds,
    float lowX,
    float highX,
    float lowFadeX,
    float highFadeX,
    float lowBand,
    float highBand,
    bool lowActive,
    bool highActive) const
{
    using namespace colors::graphite;
    const auto w = static_cast<float>(bounds.getWidth());
    const auto h = static_cast<float>(bounds.getHeight());
    const auto trackY = h * 0.5f;
    constexpr float kEnvelopeTop = 12.0f;
    const auto envelopeBottom = h - kRangeBottomInset;
    const auto trap = rangeEnvelope(w, kEnvelopeTop, envelopeBottom, lowX, highX, lowFadeX, highFadeX);
    g.setGradientFill(
        {kAccent.withAlpha(0.24f), 0.0f, kEnvelopeTop, kAccent.withAlpha(0.09f), 0.0f, envelopeBottom, false});
    g.fillPath(trap);

    juce::Path contour;
    contour.startNewSubPath(lowFadeX, envelopeBottom);
    contour.lineTo(lowX, kEnvelopeTop);
    contour.lineTo(highX, kEnvelopeTop);
    contour.lineTo(highFadeX, envelopeBottom);
    g.setGradientFill(
        {kAccent.withAlpha(0.90f), 0.0f, kEnvelopeTop, kAccent.withAlpha(0.29f), 0.0f, envelopeBottom, false});
    g.strokePath(contour, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved));
    g.setColour(kAccent.withAlpha(0.2f));
    g.fillRect(lowX, kEnvelopeTop - 1.0f, highX - lowX, 2.6f);
    g.setColour(kAccent.interpolatedWith(juce::Colours::white, 0.32f));
    g.drawHorizontalLine(juce::roundToInt(kEnvelopeTop), lowX, highX);

    auto frequencyLabel = [](float band)
    {
        const auto lower = static_cast<int>(band);
        const auto upper = std::min(lower + 1, static_cast<int>(eq_core::kIsoFrequencies.size()) - 1);
        const auto lowerHz = eq_core::kIsoFrequencies[lower];
        const auto upperHz = eq_core::kIsoFrequencies[upper];
        const auto hz = lowerHz * std::pow(upperHz / lowerHz, band - static_cast<float>(lower));
        if (hz < 1000.0f)
        {
            return juce::String(juce::roundToInt(hz)) + " Hz";
        }
        return juce::String(hz / 1000.0f, 2).trimCharactersAtEnd("0").trimCharactersAtEnd(".") + " kHz";
    };
    constexpr int kReadoutWidth = 66;
    constexpr int kReadoutInset = 24;
    g.setFont(graphiteFont(16.0f));
    const auto drawReadout = [&](float band, juce::Rectangle<int> area, juce::Justification placement)
    {
        const auto text = frequencyLabel(band);
        g.setColour(kGroove);
        g.drawText(text, area.translated(0, 1), placement);
        g.setColour(kText);
        g.drawText(text, area, placement);
    };
    const auto readoutRow = bounds.translated(0, -2);
    drawReadout(
        lowBand, readoutRow.withTrimmedLeft(kReadoutInset).withWidth(kReadoutWidth), juce::Justification::centredLeft);
    drawReadout(
        highBand,
        readoutRow.withTrimmedRight(kReadoutInset).removeFromRight(kReadoutWidth),
        juce::Justification::centredRight);

    auto handle = [&](float x, bool active)
    {
        const auto face = juce::Rectangle<float>(12.0f, h - 8.0f).withCentre({x, trackY});
        g.setColour(juce::Colours::black.withAlpha(0.62f));
        g.fillRoundedRectangle(face.expanded(0.8f).translated(0.0f, 1.4f), 2.7f);
        const auto top = active ? kMetalLight.brighter(0.78f) : kMetalLight.brighter(0.56f);
        juce::ColourGradient body(top, x, face.getY(), kMetalDark, x, face.getBottom(), false);
        body.addColour(0.40, kMetalLight.brighter(0.16f));
        body.addColour(0.82, kMetalDark.brighter(0.15f));
        g.setGradientFill(body);
        g.fillRoundedRectangle(face, 2.3f);

        const auto rim = face.reduced(0.45f);
        g.setGradientFill({kText.withAlpha(0.75f), x, rim.getY(), kGroove.withAlpha(0.8f), x, rim.getBottom(), false});
        g.drawRoundedRectangle(rim, 1.9f, 0.8f);
        const auto index = face.reduced(5.2f, 5.0f);
        g.setColour(kGroove.withAlpha(0.75f));
        g.fillRoundedRectangle(index.expanded(0.5f, 0.6f), 0.65f);
        g.setColour(kAccent.interpolatedWith(juce::Colours::white, 0.2f));
        g.fillRoundedRectangle(index, 0.55f);
    };
    handle(lowX, lowActive);
    handle(highX, highActive);
}

} // namespace gui
