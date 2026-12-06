#include "PluginState.hpp"

#include <charconv>
#include <cmath>

namespace
{

constexpr int kSchemaVersion = 2;
constexpr int kAnalysisFftSize = 65536;
constexpr int kSpectrumBins = kAnalysisFftSize / 2 + 1;
constexpr std::array bassProfileAttributes{"subBassDb", "lowBassDb", "upperBassDb"};

std::optional<double> number(
    const juce::XmlElement& xml,
    const juce::String& name,
    double defaultValue,
    double minimum,
    double maximum,
    bool required = false)
{
    if (!xml.hasAttribute(name))
    {
        return required ? std::nullopt : std::optional<double>{defaultValue};
    }
    const auto text = xml.getStringAttribute(name).toStdString();
    double value = 0.0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !std::isfinite(value) ||
        value < minimum || value > maximum)
    {
        return std::nullopt;
    }
    return value;
}

juce::String encodeFloats(std::span<const float> values)
{
    juce::MemoryOutputStream stream;
    for (float value : values)
    {
        stream.writeFloat(value);
    }
    return juce::Base64::toBase64(stream.getData(), stream.getDataSize());
}

std::optional<std::vector<float>> decodeFloats(const juce::String& text, int count)
{
    const size_t bytes = static_cast<size_t>(count) * sizeof(float);
    if (text.length() != static_cast<int>((bytes + 2) / 3 * 4))
    {
        return std::nullopt;
    }
    juce::MemoryOutputStream decoded;
    if (!juce::Base64::convertFromBase64(decoded, text) || decoded.getDataSize() != bytes)
    {
        return std::nullopt;
    }
    juce::MemoryInputStream stream(decoded.getData(), decoded.getDataSize(), false);
    std::vector<float> values(static_cast<size_t>(count));
    for (float& value : values)
    {
        value = stream.readFloat();
        if (!std::isfinite(value) || std::abs(value) > 1000.0f)
        {
            return std::nullopt;
        }
    }
    return values;
}

void writeSpectrum(
    juce::XmlElement& parent,
    const juce::String& name,
    const std::shared_ptr<const spectrum_analyzer::StereoSpectrum>& spectrum)
{
    if (!spectrum)
    {
        return;
    }
    auto* xml = parent.createNewChildElement(name);
    xml->setAttribute("fftSize", spectrum->power.fftSize);
    xml->setAttribute("sampleRate", spectrum->power.sampleRate);
    xml->setAttribute("bins", encodeFloats(spectrum->power.magnitudeDb));
    if (spectrum->hasChannels())
    {
        xml->setAttribute("leftBins", encodeFloats(spectrum->channels[0].magnitudeDb));
        xml->setAttribute("rightBins", encodeFloats(spectrum->channels[1].magnitudeDb));
    }
}

std::optional<spectrum_analyzer::StereoSpectrum> readSpectrum(const juce::XmlElement& xml, bool supportsStereo)
{
    const auto fftSize = number(xml, "fftSize", 0, kAnalysisFftSize, kAnalysisFftSize, true);
    const auto rate = number(xml, "sampleRate", 0, 1, 768000, true);
    auto bins = decodeFloats(xml.getStringAttribute("bins"), kSpectrumBins);
    if (!fftSize || !rate || !bins)
    {
        return std::nullopt;
    }
    spectrum_analyzer::StereoSpectrum result;
    result.power = {std::move(*bins), *rate, kAnalysisFftSize};

    const bool hasLeft = xml.hasAttribute("leftBins");
    const bool hasRight = xml.hasAttribute("rightBins");
    if (hasLeft != hasRight || (hasLeft && !supportsStereo))
    {
        return std::nullopt;
    }
    if (hasLeft)
    {
        auto left = decodeFloats(xml.getStringAttribute("leftBins"), kSpectrumBins);
        auto right = decodeFloats(xml.getStringAttribute("rightBins"), kSpectrumBins);
        if (!left || !right)
        {
            return std::nullopt;
        }
        result.channels = {
            spectrum_analyzer::SpectrumData{std::move(*left), *rate, kAnalysisFftSize},
            spectrum_analyzer::SpectrumData{std::move(*right), *rate, kAnalysisFftSize}};
    }
    return result;
}

} // namespace

namespace matchgeq
{

std::unique_ptr<juce::XmlElement> serializeState(const PluginState& state)
{
    auto xml = std::make_unique<juce::XmlElement>("MatchGEQ");
    xml->setAttribute("schemaVersion", kSchemaVersion);
    for (int index = 0; index < HostParameterModel::kParameterCount; ++index)
    {
        xml->setAttribute(HostParameterModel::parameterId(index), static_cast<double>(state.parameters[index]));
    }
    xml->setAttribute("irSize", state.irSize);
    xml->setAttribute("displayRangeDb", state.correctionLimitDb);
    xml->setAttribute("matchMode", state.matchMode == eq_core::MatchMode::AverageLR ? "averageLR" : "stereoPower");
    xml->setAttribute(
        "normalization",
        state.normalization == eq_core::MatchNormalization::SpectralRms ? "spectralRms" : "bandMedian");
    auto* workflow = xml->createNewChildElement("Workflow");
    workflow->setAttribute("capturedDuration", state.capturedDuration);
    workflow->setAttribute("analysisFailed", state.analysisFailed ? 1 : 0);
    for (const auto& path : state.referenceFiles)
    {
        const auto utf8 = path.u8string();
        workflow->createNewChildElement("Reference")
            ->setAttribute(
                "path",
                juce::String::fromUTF8(reinterpret_cast<const char*>(utf8.data()), static_cast<int>(utf8.size())));
    }
    writeSpectrum(*workflow, "CaptureSpectrum", state.capturedSpectrum);
    writeSpectrum(*workflow, "ReferenceSpectrum", state.referenceSpectrum);
    if (auto* reference = workflow->getChildByName("ReferenceSpectrum"))
    {
        for (const auto& profile : state.referenceBassProfiles)
        {
            auto* bass = reference->createNewChildElement("BassProfile");
            for (size_t band = 0; band < profile.size(); ++band)
            {
                bass->setAttribute(bassProfileAttributes[band], profile[band]);
            }
        }
    }
    if (state.correction)
    {
        workflow->createNewChildElement("Correction")->setAttribute("gains", encodeFloats(*state.correction));
    }
    return xml;
}

std::optional<PluginState> parseState(const juce::XmlElement& xml)
{
    if (!xml.hasTagName("MatchGEQ"))
    {
        return std::nullopt;
    }
    const auto version = number(xml, "schemaVersion", 0, 0, kSchemaVersion);
    if (!version || (*version != 0 && *version != 1 && *version != kSchemaVersion))
    {
        return std::nullopt;
    }
    const bool legacy = !xml.hasAttribute("schemaVersion");
    if (!legacy && *version == 0)
    {
        return std::nullopt;
    }
    const bool supportsStereo = *version == kSchemaVersion;
    PluginState state;
    for (int index = 0; index < HostParameterModel::kParameterCount; ++index)
    {
        const double initial = index == HostParameterModel::kStrengthIndex
            ? 1.0
            : (index == HostParameterModel::kHighFrequencyIndex ? 30.0 : 0.0);
        const double minimum = index < HostParameterModel::kStrengthIndex ? -12.0 : 0.0;
        const double maximum = index < HostParameterModel::kStrengthIndex
            ? 12.0
            : ((index == HostParameterModel::kLowFrequencyIndex || index == HostParameterModel::kHighFrequencyIndex)
                   ? 30.0
                   : 1.0);
        const auto value = number(xml, HostParameterModel::parameterId(index), initial, minimum, maximum, !legacy);
        if (!value || (index == HostParameterModel::kBypassIndex && *value != 0.0 && *value != 1.0))
        {
            return std::nullopt;
        }
        state.parameters[index] = static_cast<float>(*value);
    }
    const auto irSize = number(xml, "irSize", 4096, 512, 8192, !legacy);
    const auto limit = number(xml, "displayRangeDb", 6, 6, 12, !legacy);
    if (!irSize || !limit ||
        (*irSize != 512 && *irSize != 1024 && *irSize != 2048 && *irSize != 4096 && *irSize != 8192) ||
        (*limit != 6 && *limit != 12))
    {
        return std::nullopt;
    }
    state.irSize = static_cast<int>(*irSize);
    state.correctionLimitDb = static_cast<float>(*limit);
    if (supportsStereo)
    {
        const auto mode = xml.getStringAttribute("matchMode");
        if (mode == "averageLR")
        {
            state.matchMode = eq_core::MatchMode::AverageLR;
        }
        else if (mode != "stereoPower")
        {
            return std::nullopt;
        }

        const auto normalization = xml.getStringAttribute("normalization", "bandMedian");
        if (normalization == "spectralRms")
        {
            state.normalization = eq_core::MatchNormalization::SpectralRms;
        }
        else if (normalization != "bandMedian")
        {
            return std::nullopt;
        }
    }
    if (legacy)
    {
        return state;
    }

    const auto* workflow = xml.getChildByName("Workflow");
    if (!workflow || workflow->getNextElementWithTagName("Workflow"))
    {
        return std::nullopt;
    }
    const auto duration = number(*workflow, "capturedDuration", 0, 0, 30, true);
    const auto failed = number(*workflow, "analysisFailed", 0, 0, 1, true);
    if (!duration || !failed || (*failed != 0 && *failed != 1))
    {
        return std::nullopt;
    }
    state.capturedDuration = static_cast<float>(*duration);
    state.analysisFailed = *failed != 0;
    for (const auto* child : workflow->getChildIterator())
    {
        if (child->hasTagName("Reference"))
        {
            const auto path = child->getStringAttribute("path");
            if (path.isEmpty() || path.length() > 4096 || state.referenceFiles.size() >= 5)
            {
                return std::nullopt;
            }
            const auto utf8 = path.toStdString();
            state.referenceFiles.emplace_back(
                std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
        }
        else if (child->hasTagName("CaptureSpectrum") || child->hasTagName("ReferenceSpectrum"))
        {
            auto spectrum = readSpectrum(*child, supportsStereo);
            if (!spectrum)
            {
                return std::nullopt;
            }
            auto& destination = child->hasTagName("CaptureSpectrum") ? state.capturedSpectrum : state.referenceSpectrum;
            if (destination)
            {
                return std::nullopt;
            }
            destination = std::make_shared<const spectrum_analyzer::StereoSpectrum>(std::move(*spectrum));
            if (child->hasTagName("ReferenceSpectrum"))
            {
                for (const auto* bass : child->getChildWithTagNameIterator("BassProfile"))
                {
                    if (state.referenceBassProfiles.size() >= 5)
                    {
                        return std::nullopt;
                    }
                    std::array<double, 3> profile{};
                    for (size_t band = 0; band < profile.size(); ++band)
                    {
                        const auto value = number(*bass, bassProfileAttributes[band], 0, -1000, 1000, true);
                        if (!value)
                        {
                            return std::nullopt;
                        }
                        profile[band] = *value;
                    }
                    state.referenceBassProfiles.push_back(profile);
                }
            }
        }
        else if (child->hasTagName("Correction"))
        {
            const auto gains = decodeFloats(child->getStringAttribute("gains"), eq_core::kNumBands);
            if (!gains || state.correction)
            {
                return std::nullopt;
            }
            state.correction.emplace();
            for (int band = 0; band < eq_core::kNumBands; ++band)
            {
                if (std::abs((*gains)[band]) > state.correctionLimitDb)
                {
                    return std::nullopt;
                }
                (*state.correction)[band] = (*gains)[band];
            }
        }
        else
        {
            return std::nullopt;
        }
    }
    if (state.referenceSpectrum && state.referenceFiles.empty())
    {
        return std::nullopt;
    }
    if (state.referenceBassProfiles.size() > state.referenceFiles.size())
    {
        return std::nullopt;
    }
    if (state.capturedSpectrum && state.referenceSpectrum &&
        state.capturedSpectrum->power.sampleRate != state.referenceSpectrum->power.sampleRate)
    {
        return std::nullopt;
    }
    if (state.correction && (!state.capturedSpectrum || !state.referenceSpectrum || state.analysisFailed))
    {
        return std::nullopt;
    }
    return state;
}

} // namespace matchgeq
