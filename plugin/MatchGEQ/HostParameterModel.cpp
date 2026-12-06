#include "HostParameterModel.hpp"

#include "eq_core/FreqEnvelope.hpp"
#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <cmath>

namespace
{

constexpr int kLastBand = eq_core::kNumBands - 1;
constexpr float kLastBandPosition = static_cast<float>(kLastBand);
constexpr float kPercentScale = 100.0f;

float bandToHz(float band)
{
    const auto& frequencies = eq_core::kIsoFrequencies;
    const float bounded = std::clamp(band, 0.0f, kLastBandPosition);
    const int low = static_cast<int>(bounded);
    const int high = std::min(low + 1, kLastBand);
    return frequencies[low] * std::pow(frequencies[high] / frequencies[low], bounded - low);
}

float hzToBand(float hz)
{
    const auto& frequencies = eq_core::kIsoFrequencies;
    if (hz <= frequencies.front())
    {
        return 0.0f;
    }
    for (int high = 1; high < eq_core::kNumBands; ++high)
    {
        if (hz <= frequencies[high])
        {
            return static_cast<float>(high - 1) +
                std::log(hz / frequencies[high - 1]) / std::log(frequencies[high] / frequencies[high - 1]);
        }
    }
    return kLastBandPosition;
}

} // namespace

namespace matchgeq
{

HostParameterModel::HostParameterModel(juce::AudioProcessor& processor)
{
    auto addFloat = [&](int index,
                        const juce::String& id,
                        const juce::String& name,
                        juce::NormalisableRange<float> range,
                        float initial,
                        juce::AudioParameterFloatAttributes attributes,
                        int version)
    {
        auto parameter = std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID{id, version}, name, range, initial, attributes);
        parameters_[index] = parameter.get();
        processor.addParameter(parameter.release());
    };
    const auto dbAttributes = juce::AudioParameterFloatAttributes{}.withLabel("dB");
    addFloat(
        kOutputGainIndex,
        parameterId(kOutputGainIndex),
        "Output Gain",
        {eq_core::kMinGainDb, eq_core::kMaxGainDb, eq_core::kGainStepDb},
        0.0f,
        dbAttributes,
        0);
    for (int band = 0; band < eq_core::kNumBands; ++band)
    {
        addFloat(
            band + kFirstBandIndex,
            parameterId(band + kFirstBandIndex),
            juce::String(eq_core::kIsoFrequencies[band]) + " Hz Gain",
            {eq_core::kMinGainDb, eq_core::kMaxGainDb, eq_core::kGainStepDb},
            0.0f,
            dbAttributes,
            1);
    }
    addFloat(
        kStrengthIndex,
        parameterId(kStrengthIndex),
        "Strength",
        {0.0f, 1.0f},
        1.0f,
        juce::AudioParameterFloatAttributes{}
            .withLabel("%")
            .withStringFromValueFunction([](float strength, int) { return juce::String(strength * kPercentScale, 1); })
            .withValueFromStringFunction([](const juce::String& text) { return text.getFloatValue() / kPercentScale; }),
        1);
    const auto frequencyAttributes =
        juce::AudioParameterFloatAttributes{}
            .withLabel("Hz")
            .withStringFromValueFunction([](float band, int) { return juce::String(bandToHz(band), 1); })
            .withValueFromStringFunction([](const juce::String& text) { return hzToBand(text.getFloatValue()); });
    addFloat(
        kLowFrequencyIndex,
        parameterId(kLowFrequencyIndex),
        "Low Frequency",
        {0.0f, kLastBandPosition},
        0.0f,
        frequencyAttributes,
        1);
    addFloat(
        kHighFrequencyIndex,
        parameterId(kHighFrequencyIndex),
        "High Frequency",
        {0.0f, kLastBandPosition},
        kLastBandPosition,
        frequencyAttributes,
        1);
    auto bypass =
        std::make_unique<juce::AudioParameterBool>(juce::ParameterID{parameterId(kBypassIndex), 1}, "Bypass EQ", false);
    parameters_[kBypassIndex] = bypass.get();
    processor.addParameter(bypass.release());
}

juce::String HostParameterModel::parameterId(int index)
{
    if (index == kOutputGainIndex)
    {
        return "outputGain";
    }
    if (index >= kFirstBandIndex && index < kStrengthIndex)
    {
        return "band" + juce::String(index - kFirstBandIndex);
    }
    if (index == kStrengthIndex)
    {
        return "strength";
    }
    if (index == kLowFrequencyIndex)
    {
        return "freqLowBand";
    }
    if (index == kHighFrequencyIndex)
    {
        return "freqHighBand";
    }
    if (index == kBypassIndex)
    {
        return "bypass";
    }
    return {};
}

float HostParameterModel::value(int index) const
{
    const auto& parameter = *parameters_[index];
    const float current = parameter.getValue();
    return parameter.convertFrom0to1(std::isfinite(current) ? current : parameter.getDefaultValue());
}

HostParameterModel::Values HostParameterModel::values() const
{
    Values result;
    for (int index = 0; index < kParameterCount; ++index)
    {
        result[index] = value(index);
    }
    return result;
}

void HostParameterModel::restore(const Values& values)
{
    for (int index = 0; index < kParameterCount; ++index)
    {
        parameters_[index]->setValueNotifyingHost(parameters_[index]->convertTo0to1(values[index]));
    }
}

void HostParameterModel::setValue(int index, float newValue)
{
    if (!std::isfinite(newValue))
    {
        return;
    }
    auto& parameter = *parameters_[index];
    const float normalised = parameter.convertTo0to1(newValue);
    if (normalised == parameter.getValue())
    {
        return;
    }
    const bool completeGesture = gestureDepth_[index] == 0;
    if (completeGesture)
    {
        parameter.beginChangeGesture();
    }
    parameter.setValueNotifyingHost(normalised);
    if (completeGesture)
    {
        parameter.endChangeGesture();
    }
}

void HostParameterModel::beginGesture(int control)
{
    if (control < 0 || control >= kParameterCount - 1)
    {
        return;
    }
    if (gestureDepth_[control + kFirstBandIndex]++ == 0)
    {
        parameters_[control + kFirstBandIndex]->beginChangeGesture();
    }
}

void HostParameterModel::endGesture(int control)
{
    if (control < 0 || control >= kParameterCount - 1 || gestureDepth_[control + kFirstBandIndex] == 0)
    {
        return;
    }
    if (--gestureDepth_[control + kFirstBandIndex] == 0)
    {
        parameters_[control + kFirstBandIndex]->endChangeGesture();
    }
}

void HostParameterModel::setBandGain(int band, float gain, SubscriberId exclude)
{
    if (band < 0 || band >= eq_core::kNumBands)
    {
        return;
    }
    setValue(band + kFirstBandIndex, gain);
    presentation_.setBandGain(band, getBandGain(band), exclude);
}

float HostParameterModel::getBandGain(int band) const
{
    return band >= 0 && band < eq_core::kNumBands ? value(band + kFirstBandIndex) : 0.0f;
}

void HostParameterModel::setAllBandGains(std::span<const float> gains, SubscriberId exclude)
{
    std::array<float, eq_core::kNumBands> applied;
    for (int band = 0; band < eq_core::kNumBands; ++band)
    {
        if (band < static_cast<int>(gains.size()))
        {
            setValue(band + kFirstBandIndex, gains[band]);
        }
        applied[band] = getBandGain(band);
    }
    presentation_.setAllBandGains(applied, exclude);
}

void HostParameterModel::setStrength(float strength)
{
    setValue(kStrengthIndex, strength);
    presentation_.setStrength(getStrength());
}
float HostParameterModel::getStrength() const
{
    return value(kStrengthIndex);
}
void HostParameterModel::setFreqLow(float band)
{
    setValue(kLowFrequencyIndex, band);
    presentation_.setFreqLow(getFreqLow());
}
float HostParameterModel::getFreqLow() const
{
    return value(kLowFrequencyIndex);
}
void HostParameterModel::setFreqHigh(float band)
{
    setValue(kHighFrequencyIndex, band);
    presentation_.setFreqHigh(getFreqHigh());
}
float HostParameterModel::getFreqHigh() const
{
    return value(kHighFrequencyIndex);
}
void HostParameterModel::setBypassed(bool bypassed)
{
    setValue(kBypassIndex, bypassed ? 1.0f : 0.0f);
    presentation_.setBypassed(isBypassed());
}
bool HostParameterModel::isBypassed() const
{
    return value(kBypassIndex) >= 0.5f;
}
void HostParameterModel::resetAllBands()
{
    setAllBandGains(std::array<float, eq_core::kNumBands>{});
}

void HostParameterModel::refreshPresentation()
{
    for (int band = 0; band < eq_core::kNumBands; ++band)
    {
        presentation_.setBandGain(band, getBandGain(band));
    }
    presentation_.setStrength(getStrength());
    presentation_.setFreqLow(getFreqLow());
    presentation_.setFreqHigh(getFreqHigh());
    presentation_.setBypassed(isBypassed());
}

juce::AudioParameterFloat& HostParameterModel::outputGain() const
{
    return *static_cast<juce::AudioParameterFloat*>(parameters_[kOutputGainIndex]);
}

std::array<float, eq_core::kNumBands> HostParameterModel::effectiveGains() const
{
    const auto snapshot = values();
    auto gains = eq_core::computeFreqEnvelope(snapshot[kLowFrequencyIndex], snapshot[kHighFrequencyIndex]);
    for (int band = 0; band < eq_core::kNumBands; ++band)
    {
        gains[band] *= snapshot[band + kFirstBandIndex] * snapshot[kStrengthIndex];
    }
    return gains;
}

eq_core::Subscription HostParameterModel::registerBandChangedCallback(BandCallback callback)
{
    return presentation_.registerBandChangedCallback(std::move(callback));
}
eq_core::Subscription HostParameterModel::registerAllBandsChangedCallback(AllBandsCallback callback)
{
    return presentation_.registerAllBandsChangedCallback(std::move(callback));
}
eq_core::Subscription HostParameterModel::registerStrengthChangedCallback(StrengthCallback callback)
{
    return presentation_.registerStrengthChangedCallback(std::move(callback));
}
eq_core::Subscription HostParameterModel::registerBypassChangedCallback(BypassCallback callback)
{
    return presentation_.registerBypassChangedCallback(std::move(callback));
}
eq_core::Subscription HostParameterModel::registerFreqRangeChangedCallback(FreqRangeCallback callback)
{
    return presentation_.registerFreqRangeChangedCallback(std::move(callback));
}

std::size_t HostParameterModel::subscriberCount() const
{
    return presentation_.subscriberCount();
}

} // namespace matchgeq
