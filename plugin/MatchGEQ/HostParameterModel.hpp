#pragma once

#include "eq_core/EqModel.hpp"

#include <array>
#include <juce_audio_processors/juce_audio_processors.h>

namespace matchgeq
{

class HostParameterModel : public eq_core::IEqModel
{
public:
    static constexpr int kOutputGainIndex = 0;
    static constexpr int kFirstBandIndex = 1;
    static constexpr int kStrengthIndex = kFirstBandIndex + eq_core::kNumBands;
    static constexpr int kLowFrequencyIndex = kStrengthIndex + 1;
    static constexpr int kHighFrequencyIndex = kLowFrequencyIndex + 1;
    static constexpr int kBypassIndex = kHighFrequencyIndex + 1;
    static constexpr int kParameterCount = kBypassIndex + 1;
    using Values = std::array<float, kParameterCount>;

    explicit HostParameterModel(juce::AudioProcessor&);
    static juce::String parameterId(int index);
    Values values() const;
    std::size_t subscriberCount() const override;
    void restore(const Values&);
    void refreshPresentation(); // Message thread only; never called by a parameter listener.
    juce::AudioParameterFloat& outputGain() const;
    juce::AudioProcessorParameter& bypassParameter() const;
    std::array<float, eq_core::kNumBands> effectiveGains() const;

    void setBandGain(int bandIndex, float gainDb, SubscriberId excludeSubscriber = NoSubscriber) override;
    float getBandGain(int bandIndex) const override;
    void setAllBandGains(std::span<const float>, SubscriberId excludeSubscriber = NoSubscriber) override;
    void setStrength(float strength) override;
    float getStrength() const override;
    void setFreqLow(float band) override;
    float getFreqLow() const override;
    void setFreqHigh(float band) override;
    float getFreqHigh() const override;
    void setBypassed(bool bypassed) override;
    bool isBypassed() const override;
    void resetAllBands() override;
    void beginGesture(int control) override;
    void endGesture(int control) override;
    eq_core::Subscription registerBandChangedCallback(BandCallback) override;
    eq_core::Subscription registerAllBandsChangedCallback(AllBandsCallback) override;
    eq_core::Subscription registerStrengthChangedCallback(StrengthCallback) override;
    eq_core::Subscription registerBypassChangedCallback(BypassCallback) override;
    eq_core::Subscription registerFreqRangeChangedCallback(FreqRangeCallback) override;

private:
    float value(int index) const;
    void setValue(int index, float value);

    std::array<juce::RangedAudioParameter*, kParameterCount> parameters_{};
    std::array<int, kParameterCount> gestureDepth_{};
    eq_core::EqModel presentation_;
};

} // namespace matchgeq
