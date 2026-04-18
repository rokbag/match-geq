#include "MatchGEQLookAndFeel.hpp"

#include "Colors.hpp"

#include <algorithm>

namespace gui
{

namespace
{
constexpr float kButtonFontSize = 14.0f;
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
        constexpr float trackWidth = 3.0f;
        g.setColour(colors::kSliderGroove);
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
                g.fillRoundedRectangle(
                    trackX - trackWidth * 0.5f, fillTop, trackWidth, fillBottom - fillTop, 1.5f);
            }
        }

        // Thumb
        constexpr float thumbW = 20.0f;
        constexpr float thumbH = 10.0f;
        auto thumbRect = juce::Rectangle<float>(thumbW, thumbH).withCentre({trackX, sliderPos});

        // Drop shadow
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(thumbRect.translated(0, 1).expanded(0.5f), 2.0f);

        // Body gradient — brighter on hover/drag
        bool hovered = slider.isMouseOverOrDragging();
        auto thumbTop = hovered ? colors::kSliderThumbTop.brighter(0.18f) : colors::kSliderThumbTop;
        auto thumbBot = hovered ? colors::kSliderThumbBot.brighter(0.13f) : colors::kSliderThumbBot;
        juce::ColourGradient bodyGrad(
            thumbTop, thumbRect.getX(), thumbRect.getY(), thumbBot, thumbRect.getX(), thumbRect.getBottom(), false);
        g.setGradientFill(bodyGrad);
        g.fillRoundedRectangle(thumbRect, 2.0f);

        // Border
        g.setColour(colors::kSliderBorder);
        g.drawRoundedRectangle(thumbRect, 2.0f, 1.0f);

        // Top highlight
        g.setColour(colors::kSliderHighlight);
        g.drawHorizontalLine(static_cast<int>(thumbRect.getY() + 1), thumbRect.getX() + 2, thumbRect.getRight() - 2);

        // Bottom shadow
        g.setColour(colors::kSliderShadow);
        g.drawHorizontalLine(
            static_cast<int>(thumbRect.getBottom() - 1), thumbRect.getX() + 2, thumbRect.getRight() - 2);

        // Groove texture — center line (prominent) + 2 flanking lines (subtle)
        float grooveCenterY = thumbRect.getCentreY();
        // Center line — brighter and slightly wider inner margin
        g.setColour(juce::Colours::white.withAlpha(0.32f));
        g.drawHorizontalLine(static_cast<int>(grooveCenterY), thumbRect.getX() + 3, thumbRect.getRight() - 3);
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.drawHorizontalLine(static_cast<int>(grooveCenterY) + 1, thumbRect.getX() + 3, thumbRect.getRight() - 3);
        // Flanking lines — dimmer
        for (int i = -1; i <= 1; i += 2)
        {
            float gy = grooveCenterY + static_cast<float>(i) * 2.5f;
            g.setColour(juce::Colours::white.withAlpha(0.10f));
            g.drawHorizontalLine(static_cast<int>(gy), thumbRect.getX() + 5, thumbRect.getRight() - 5);
            g.setColour(juce::Colours::black.withAlpha(0.15f));
            g.drawHorizontalLine(static_cast<int>(gy) + 1, thumbRect.getX() + 5, thumbRect.getRight() - 5);
        }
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
    auto bounds = button.getLocalBounds().toFloat().reduced(1.5f);
    auto baseColour = backgroundColour.withAlpha(1.0f);

    if (isDown)
        baseColour = baseColour.brighter(0.15f);
    else if (isHighlighted)
        baseColour = baseColour.brighter(0.08f);

    g.setColour(baseColour);
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(colors::kSliderBorder);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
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
    auto bounds = button.getLocalBounds().toFloat().reduced(2.0f);

    auto baseColour = button.getToggleState() ? colors::kBypassOn : colors::kButtonBackground;
    if (isDown)
        baseColour = baseColour.brighter(0.1f);
    else if (isHighlighted)
        baseColour = baseColour.brighter(0.05f);

    g.setColour(baseColour);
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(colors::kSliderBorder);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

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
    juce::ComboBox&)
{
    auto bounds = juce::Rectangle<float>(0, 0, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);

    g.setColour(colors::kButtonBackground);
    g.fillRoundedRectangle(bounds, 4.0f);

    g.setColour(colors::kSliderBorder);
    g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

    // Arrow
    auto arrowX = static_cast<float>(width) - 18.0f;
    auto arrowCY = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.addTriangle(arrowX, arrowCY - 3.0f, arrowX + 10.0f, arrowCY - 3.0f, arrowX + 5.0f, arrowCY + 3.0f);
    g.setColour(colors::kTextSecondary);
    g.fillPath(arrow);
}

juce::Font MatchGEQLookAndFeel::getLabelFont(juce::Label&)
{
    return juce::Font(juce::FontOptions(11.0f));
}

} // namespace gui
