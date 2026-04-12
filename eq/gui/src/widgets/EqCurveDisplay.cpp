#include "EqCurveDisplay.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "theme/Colors.hpp"

#include <cmath>
#include <vector>

namespace gui
{

void EqCurveDisplay::updateGains(std::span<const float> gains)
{
    for (int i = 0; i < eq_core::kNumBands && i < static_cast<int>(gains.size()); ++i)
    {
        gains_[i] = gains[i];
    }
    repaint();
}

void EqCurveDisplay::updateStrength(float strength)
{
    strength_ = strength;
    repaint();
}

void EqCurveDisplay::updateSuggestedGains(std::span<const float> gains)
{
    for (int i = 0; i < eq_core::kNumBands && i < static_cast<int>(gains.size()); ++i)
        suggestedGains_[i] = gains[i];
    hasSuggested_ = true;
    repaint();
}

void EqCurveDisplay::clearSuggestedGains()
{
    hasSuggested_ = false;
    repaint();
}

void EqCurveDisplay::setDisplayRange(float maxDb)
{
    displayRange_ = maxDb;
    repaint();
}

void EqCurveDisplay::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Gradient background
    juce::ColourGradient bg(
        colors::kBackground.darker(0.3f),
        0,
        bounds.getY(),
        colors::kBackground.brighter(0.05f),
        0,
        bounds.getBottom(),
        false);
    g.setGradientFill(bg);
    g.fillRect(bounds);

    float centerY = bounds.getCentreY();
    g.setColour(juce::Colours::white.withAlpha(0.2f));
    g.drawHorizontalLine(static_cast<int>(centerY), bounds.getX(), bounds.getRight());

    float logMin = std::log10(20.0f);
    float logMax = std::log10(20000.0f);

    // Build a smooth Catmull-Rom spline through the given (x,y) points.
    auto catmullRomPath = [](const std::vector<juce::Point<float>>& pts) -> juce::Path
    {
        juce::Path path;
        int n = static_cast<int>(pts.size());
        if (n == 0) return path;
        path.startNewSubPath(pts[0]);
        for (int i = 0; i < n - 1; ++i)
        {
            // Clamp neighbours at endpoints
            const auto& p0 = pts[std::max(i - 1, 0)];
            const auto& p1 = pts[i];
            const auto& p2 = pts[i + 1];
            const auto& p3 = pts[std::min(i + 2, n - 1)];
            // Catmull-Rom → cubic Bezier control points
            juce::Point<float> cp1 = p1 + (p2 - p0) * (1.0f / 6.0f);
            juce::Point<float> cp2 = p2 - (p3 - p1) * (1.0f / 6.0f);
            path.cubicTo(cp1, cp2, p2);
        }
        return path;
    };

    auto collectPoints = [&](const std::array<float, eq_core::kNumBands>& g, float scale)
    {
        std::vector<juce::Point<float>> pts;
        pts.reserve(eq_core::kNumBands);
        for (int i = 0; i < eq_core::kNumBands; ++i)
        {
            float logFreq = std::log10(eq_core::kIsoFrequencies[i]);
            float x = bounds.getX() + (logFreq - logMin) / (logMax - logMin) * bounds.getWidth();
            float y = centerY - (g[i] * scale / displayRange_) * (bounds.getHeight() * 0.45f);
            pts.push_back({x, y});
        }
        return pts;
    };

    auto makePath = [&](float scale) -> juce::Path { return catmullRomPath(collectPoints(gains_, scale)); };

    // Suggested gains curve (from matching) — orange, drawn first
    if (hasSuggested_)
    {
        auto suggested = catmullRomPath(collectPoints(suggestedGains_, 1.0f));
        g.setColour(colors::kCurveSuggested.withAlpha(0.7f));
        g.strokePath(suggested, juce::PathStrokeType(1.5f));
    }

    // Background curve: full gains at 100% strength (dim)
    if (strength_ < 0.99f)
    {
        g.setColour(colors::kCurveActive.withAlpha(0.15f));
        g.strokePath(makePath(1.0f), juce::PathStrokeType(1.5f));
    }

    // Foreground curve: actual applied gains (gains * strength)
    g.setColour(colors::kCurveActive);
    g.strokePath(makePath(strength_), juce::PathStrokeType(2.0f));
}

} // namespace gui
