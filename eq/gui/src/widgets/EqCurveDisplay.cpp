#include "EqCurveDisplay.hpp"

#include "eq_core/FrequencyTable.hpp"
#include "theme/Colors.hpp"

#include <cmath>
#include <vector>

static constexpr float kSpectrumMinHz = 20.0f;
static constexpr float kSpectrumMaxHz = 20000.0f;
static constexpr float kSpectrumMinDb = -90.0f;

namespace gui
{

void EqCurveDisplay::updateGains(std::span<const float> gains)
{
    for (int i = 0; i < eq_core::kNumBands && i < static_cast<int>(gains.size()); ++i)
        gains_[i] = gains[i];
    repaint();
}

void EqCurveDisplay::updateStrength(float strength)
{
    strength_ = strength;
    repaint();
}

void EqCurveDisplay::updateFreqRange(float lowBand, float highBand)
{
    freqLowBand_ = lowBand;
    freqHighBand_ = highBand;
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

void EqCurveDisplay::updateRefBands(std::span<const float> bands)
{
    for (int i = 0; i < eq_core::kNumBands && i < static_cast<int>(bands.size()); ++i)
        refBands_[i] = bands[i];
    hasRef_ = true;
    repaint();
}

void EqCurveDisplay::clearRefBands()
{
    hasRef_ = false;
    repaint();
}

void EqCurveDisplay::setDisplayRange(float maxDb)
{
    displayRange_ = maxDb;
    repaint();
}

void EqCurveDisplay::setTiltEnabled(bool enabled)
{
    tiltEnabled_ = enabled;
    repaint();
}

void EqCurveDisplay::setRealtimeSpectrum(eq_core::IRealtimeSpectrum* spectrum)
{
    spectrum_ = spectrum;
    if (spectrum_ != nullptr)
        startTimerHz(30);
    else
        stopTimer();
    repaint();
}

void EqCurveDisplay::timerCallback()
{
    repaint();
}

void EqCurveDisplay::paint(juce::Graphics& g)
{
    constexpr int kScaleW = 30;
    constexpr int kFreqLabelH = 14;

    auto bounds = getLocalBounds().toFloat();
    auto plotRect = bounds.withTrimmedLeft(kScaleW).withTrimmedRight(kScaleW);
    float centerY = bounds.getCentreY();
    float halfH = bounds.getHeight() * 0.45f;

    // --- Background gradient ---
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

    // --- Column geometry (aligned with EqPanel slider columns) ---
    float colW = plotRect.getWidth() / static_cast<float>(eq_core::kNumBands);
    auto bandX = [&](int i) { return plotRect.getX() + (i + 0.5f) * colW; };

    // Major frequency band indices: 100 Hz=7, 1 kHz=17, 10 kHz=27
    auto isMajorFreq = [](int i) { return i == 7 || i == 17 || i == 27; };

    // --- Vertical grid lines at band positions ---
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        g.setColour(isMajorFreq(i) ? juce::Colours::white.withAlpha(0.12f) : colors::kGridMajor);
        g.drawVerticalLine(static_cast<int>(bandX(i)), bounds.getY(), bounds.getBottom());
    }

    // --- Horizontal dB grid lines + dB labels ---
    float step = (displayRange_ >= 10.0f) ? 3.0f : 2.0f;
    g.setFont(juce::FontOptions(10.0f));

    for (float db = -displayRange_; db <= displayRange_ + 0.01f; db += step)
    {
        float y = centerY - (db / displayRange_) * halfH;
        bool isZero = (std::abs(db) < 0.01f);

        g.setColour(isZero ? juce::Colours::white.withAlpha(0.24f) : colors::kGridMajor);
        g.drawHorizontalLine(static_cast<int>(y), plotRect.getX(), plotRect.getRight());

        juce::String label = isZero ? "0" : (db > 0 ? "+" : "") + juce::String(static_cast<int>(db));
        g.setColour(colors::kTextSecondary);
        g.drawText(label, 0, static_cast<int>(y) - 7, kScaleW - 3, 14, juce::Justification::centredRight, false);
        g.drawText(
            label,
            static_cast<int>(bounds.getRight()) - kScaleW + 2,
            static_cast<int>(y) - 7,
            kScaleW - 3,
            14,
            juce::Justification::centredLeft,
            false);
    }

    // --- Freq labels at bottom of curve display (major frequencies only) ---
    auto drawFreqLabel = [&](int bandIdx, const juce::String& label)
    {
        float x = bandX(bandIdx);
        g.setColour(colors::kTextSecondary.withAlpha(0.78f));
        g.drawText(
            label,
            static_cast<int>(x) - 18,
            static_cast<int>(bounds.getBottom()) - kFreqLabelH,
            36,
            kFreqLabelH,
            juce::Justification::centred,
            false);
    };

    g.setFont(juce::FontOptions(10.0f));
    drawFreqLabel(0, "20");
    drawFreqLabel(7, "100");
    drawFreqLabel(17, "1k");
    drawFreqLabel(27, "10k");
    drawFreqLabel(30, "20k");

    // --- Catmull-Rom spline builder ---
    auto catmullRomPath = [](const std::vector<juce::Point<float>>& pts) -> juce::Path
    {
        juce::Path path;
        int n = static_cast<int>(pts.size());
        if (n == 0) return path;
        path.startNewSubPath(pts[0]);
        for (int i = 0; i < n - 1; ++i)
        {
            const auto& p0 = pts[std::max(i - 1, 0)];
            const auto& p1 = pts[i];
            const auto& p2 = pts[i + 1];
            const auto& p3 = pts[std::min(i + 2, n - 1)];
            juce::Point<float> cp1 = p1 + (p2 - p0) * (1.0f / 6.0f);
            juce::Point<float> cp2 = p2 - (p3 - p1) * (1.0f / 6.0f);
            path.cubicTo(cp1, cp2, p2);
        }
        return path;
    };

    // Reference curve: autoscaled independently of displayRange_, 3dB/oct tilt applied.
    auto collectPointsRef = [&](const std::array<float, eq_core::kNumBands>& arr)
    {
        std::array<float, eq_core::kNumBands> adjusted = arr;
        for (int i = 0; i < eq_core::kNumBands; ++i)
            adjusted[i] += 3.0f * std::log2f(eq_core::kIsoFrequencies[i] / 1000.0f);
        float maxAbs = 0.1f;
        for (float v : adjusted)
            maxAbs = std::max(maxAbs, std::abs(v));
        std::vector<juce::Point<float>> pts;
        pts.reserve(eq_core::kNumBands);
        for (int i = 0; i < eq_core::kNumBands; ++i)
        {
            float x = bandX(i);
            float y = centerY - (adjusted[i] / maxAbs) * halfH * 0.8f;
            pts.push_back({x, y});
        }
        return pts;
    };

    // --- Ref spectrum (purple, dashed) — background layer, drawn before spectrum fill ---
    if (hasRef_)
    {
        auto refPath = catmullRomPath(collectPointsRef(refBands_));
        float dashes[] = {5.0f, 3.0f};
        juce::Path dashedRef;
        juce::PathStrokeType(1.5f).createDashedStroke(dashedRef, refPath, dashes, 2);
        g.setColour(colors::kRefSpectrum.withAlpha(0.45f));
        g.fillPath(dashedRef);
    }

    // --- Real-time spectrum fill ---
    if (spectrum_ != nullptr)
    {
        int numBins = spectrum_->getNumBins();
        std::vector<float> bins(numBins);
        if (numBins > 0 && spectrum_->getSpectrum(bins.data(), numBins))
        {
            float sr = spectrum_->getSampleRate();
            juce::Path specPath;
            bool started = false;

            for (int k = 1; k < numBins; ++k)
            {
                float freq = k * sr / (2.0f * static_cast<float>(numBins));
                if (freq < kSpectrumMinHz || freq > kSpectrumMaxHz) continue;

                float xNorm = std::log(freq / kSpectrumMinHz) / std::log(kSpectrumMaxHz / kSpectrumMinHz);
                float x = plotRect.getX() + xNorm * plotRect.getWidth();

                float mag = 20.0f * std::log10(std::max(bins[k], 1e-10f));
                if (tiltEnabled_) mag += 3.0f * std::log2f(freq / 1000.0f);
                float yNorm = juce::jlimit(0.0f, 1.0f, 1.0f - (mag - kSpectrumMinDb) / (-kSpectrumMinDb));
                float y = bounds.getY() + yNorm * bounds.getHeight();

                if (!started)
                {
                    specPath.startNewSubPath(x, bounds.getBottom());
                    specPath.lineTo(x, y);
                    started = true;
                }
                else
                {
                    specPath.lineTo(x, y);
                }
            }

            if (started)
            {
                specPath.lineTo(plotRect.getRight(), bounds.getBottom());
                specPath.closeSubPath();
                g.setColour(colors::kSpectrumFill);
                g.fillPath(specPath);
            }
        }
    }

    // Column-based x positions (aligned with sliders)
    auto collectPoints = [&](const std::array<float, eq_core::kNumBands>& gainArr,
                             const std::array<float, eq_core::kNumBands>& perBandScale)
    {
        std::vector<juce::Point<float>> pts;
        pts.reserve(eq_core::kNumBands);
        for (int i = 0; i < eq_core::kNumBands; ++i)
        {
            float x = bandX(i);
            float y = centerY - (gainArr[i] * perBandScale[i] / displayRange_) * halfH;
            pts.push_back({x, y});
        }
        return pts;
    };

    // Per-band scale: globalStrength * frequency envelope
    const auto freqEnv = eq_core::computeFreqEnvelope(freqLowBand_, freqHighBand_);
    std::array<float, eq_core::kNumBands> perBandScale;
    std::array<float, eq_core::kNumBands> allOnes;
    allOnes.fill(1.0f);
    for (int i = 0; i < eq_core::kNumBands; ++i)
        perBandScale[i] = strength_ * freqEnv[i];

    auto makePath = [&](const std::array<float, eq_core::kNumBands>& scale) -> juce::Path
    { return catmullRomPath(collectPoints(gains_, scale)); };

    // --- Suggested gains curve (orange) ---
    if (hasSuggested_)
    {
        auto suggested = catmullRomPath(collectPoints(suggestedGains_, allOnes));
        g.setColour(colors::kCurveSuggested.withAlpha(0.7f));
        g.strokePath(suggested, juce::PathStrokeType(1.5f));
    }

    // --- Background curve (dim, full unscaled gains) ---
    const bool showBg = std::any_of(
        perBandScale.begin(), perBandScale.end(), [](float v) { return v < 0.99f; });
    if (showBg)
    {
        g.setColour(colors::kCurveActive.withAlpha(0.15f));
        g.strokePath(makePath(allOnes), juce::PathStrokeType(1.5f));
    }

    // --- Foreground curve (active, applied gains) ---
    g.setColour(colors::kCurveActive);
    g.strokePath(makePath(perBandScale), juce::PathStrokeType(2.25f));

    // --- Curve legend (top-right corner) ---
    struct LegendEntry
    {
        juce::Colour colour;
        bool dashed;
        juce::String label;
        bool visible;
    };
    LegendEntry entries[] = {
        {colors::kCurveActive, false, "EQ", true},
        {colors::kCurveSuggested, false, "Suggested", hasSuggested_},
        {colors::kRefSpectrum, true, "Reference", hasRef_},
    };

    constexpr float kLegW = 96.0f;
    constexpr float kEntryH = 16.0f;
    constexpr float kPadX = 6.0f;
    constexpr float kPadY = 5.0f;
    constexpr float kLineLen = 12.0f;
    constexpr float kGapX = 4.0f;

    int visibleCount = 0;
    for (auto& e : entries)
        if (e.visible) ++visibleCount;

    if (visibleCount > 0)
    {
        float legH = kPadY * 2.0f + static_cast<float>(visibleCount) * kEntryH;
        auto legBounds = juce::Rectangle<float>(plotRect.getRight() - kLegW - 4.0f, bounds.getY() + 4.0f, kLegW, legH);

        g.setColour(colors::kBackground.withAlpha(0.72f));
        g.fillRoundedRectangle(legBounds, 3.0f);
        g.setColour(colors::kGridMajor);
        g.drawRoundedRectangle(legBounds, 3.0f, 0.75f);

        g.setFont(juce::FontOptions(10.0f));
        float ey = legBounds.getY() + kPadY;
        for (auto& e : entries)
        {
            if (!e.visible) continue;
            float lineY = ey + kEntryH * 0.5f;
            if (e.dashed)
            {
                float dashes[] = {4.0f, 3.0f};
                juce::Path dp;
                dp.startNewSubPath(legBounds.getX() + kPadX, lineY);
                dp.lineTo(legBounds.getX() + kPadX + kLineLen, lineY);
                juce::Path dashed;
                juce::PathStrokeType(1.5f).createDashedStroke(dashed, dp, dashes, 2);
                g.setColour(e.colour);
                g.fillPath(dashed);
            }
            else
            {
                g.setColour(e.colour);
                g.drawHorizontalLine(
                    static_cast<int>(lineY), legBounds.getX() + kPadX, legBounds.getX() + kPadX + kLineLen);
            }
            g.setColour(colors::kTextSecondary);
            g.drawText(
                e.label,
                static_cast<int>(legBounds.getX() + kPadX + kLineLen + kGapX),
                static_cast<int>(ey),
                static_cast<int>(kLegW - kPadX - kLineLen - kGapX - 2.0f),
                static_cast<int>(kEntryH),
                juce::Justification::centredLeft,
                false);
            ey += kEntryH;
        }
    }
}

} // namespace gui
