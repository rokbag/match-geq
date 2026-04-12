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

} // namespace gui::colors
