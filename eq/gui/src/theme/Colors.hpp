#pragma once

#include <juce_graphics/juce_graphics.h>

namespace gui::colors
{

// Backgrounds
inline const juce::Colour kBackground{0xFF1A1A1E};
inline const juce::Colour kPanelBackground{0xFF222228};
inline const juce::Colour kHeaderTop{0xFF16161A};
inline const juce::Colour kHeaderBottom{0xFF1E1E24};

// Slider
inline const juce::Colour kSliderGroove{0xFF2A2A30};
inline const juce::Colour kSliderActiveFill{0x8000B4D8};
inline const juce::Colour kSliderThumbTop{0xFF808090};
inline const juce::Colour kSliderThumbBot{0xFF505060};
inline const juce::Colour kSliderHighlight{0x99B0B0B8};
inline const juce::Colour kSliderShadow{0xFF202028};
inline const juce::Colour kSliderBorder{0xFF3A3A40};

// Curves
inline const juce::Colour kCurveActive{0xFFE0F7FF};
inline const juce::Colour kCurveSuggested{0xFFFF8C42};
inline const juce::Colour kRefSpectrum{0x669B72CF};
inline const juce::Colour kSpectrumFill{0x1F00B4D8};

// Grid
inline const juce::Colour kGridMajor{0x1AFFFFFF};

// Text
inline const juce::Colour kTextPrimary{0xFFD4D4DC};
inline const juce::Colour kTextSecondary{0xFF8888A0};

// Interactive
inline const juce::Colour kLearnActive{0xFFFF4444};
inline const juce::Colour kBypassOn{0xFFFFA500};
inline const juce::Colour kButtonBackground{0xFF2A2A34};

namespace graphite
{
inline constexpr float kPlotCornerRadius = 6.0f;
inline constexpr float kFrameOpacity = 0.67f;
inline constexpr int kRangeBottomInset = 5;
inline const juce::Colour kChassis{0xFF1E1F20};
inline const juce::Colour kEdge{0xFF626567};
inline const juce::Colour kGroove{0xFF080909};
inline const juce::Colour kAccent{0xFF61D8D2};
inline const juce::Colour kMetalLight{0xFF818588};
inline const juce::Colour kMetalDark{0xFF303234};
inline const juce::Colour kText{0xFFE7E6E2};
inline const juce::Colour kSecondary{0xFFBDBFBC};
inline const juce::Colour kPlot{0xFF08090A};
inline const juce::Colour kGrid{0x3BBDC4C6};
inline const juce::Colour kSuggestion{0xFFFF7828};
inline const juce::Colour kReference{0xFFD27BF4};
} // namespace graphite

} // namespace gui::colors
