#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace gui
{

class MatchGEQLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MatchGEQLookAndFeel();

    static std::unique_ptr<MatchGEQLookAndFeel> create(bool graphite);
    static const MatchGEQLookAndFeel& forComponent(const juce::Component&);
    static void drawGraphitePanel(juce::Graphics&, juce::Rectangle<int>);
    static void drawGraphitePanel(
        juce::Graphics&,
        juce::Rectangle<float>,
        juce::Colour top,
        juce::Colour bottom,
        float radius);

    enum ColourIds
    {
        plotTopColourId = 0x2460000,
        plotBottomColourId,
        plotGridColourId,
        plotMajorGridColourId,
        secondaryTextColourId,
        activeCurveColourId,
        suggestedCurveColourId,
        referenceCurveColourId,
        legendBackgroundColourId,
    };

    virtual void drawHeader(juce::Graphics&, juce::Rectangle<int>, int leftButtonEnd, int rightButtonStart) const;
    virtual std::array<int, 4> headerButtonWidths() const;
    virtual juce::BorderSize<int> headerButtonInsets() const;
    virtual juce::Font panelFont(float height) const;
    virtual juce::Font scaleFont() const;
    virtual juce::Font frequencyFont() const;
    virtual int scaleGutter() const;
    virtual float plotCornerRadius() const;
    virtual void drawPlotRim(juce::Graphics&, juce::Rectangle<float>) const;
    virtual juce::Rectangle<float> plotGridBounds(juce::Rectangle<float>) const;
    virtual juce::Rectangle<float> plotScaleBounds(juce::Rectangle<float>) const;
    virtual juce::Font plotAxisFont() const;
    virtual void drawPlotLegend(
        juce::Graphics&,
        juce::Rectangle<float> bounds,
        float plotRight,
        bool showSuggestion,
        bool showReference) const;
    virtual int scaleTextGap() const;
    virtual void drawFrequencyRange(
        juce::Graphics&,
        juce::Rectangle<int>,
        float lowX,
        float highX,
        float lowFadeX,
        float highFadeX,
        float lowBand,
        float highBand,
        bool lowActive,
        bool highActive) const;
    virtual void drawBandGridLine(juce::Graphics&, int y, float left, float right, bool isZero) const;
    virtual void drawBandMinorTick(juce::Graphics&, int y, float left, float right) const;
    virtual juce::String formatBandFrequency(float hz) const;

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

    void drawButtonBackground(
        juce::Graphics&,
        juce::Button&,
        const juce::Colour& backgroundColour,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawButtonText(
        juce::Graphics&,
        juce::TextButton&,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawToggleButton(
        juce::Graphics&,
        juce::ToggleButton&,
        bool shouldDrawButtonAsHighlighted,
        bool shouldDrawButtonAsDown) override;

    void drawComboBox(
        juce::Graphics&,
        int width,
        int height,
        bool isButtonDown,
        int buttonX,
        int buttonY,
        int buttonW,
        int buttonH,
        juce::ComboBox&) override;

    juce::Font getLabelFont(juce::Label&) override;
};

} // namespace gui
