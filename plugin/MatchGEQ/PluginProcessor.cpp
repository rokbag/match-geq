#include "PluginProcessor.hpp"

#include "PluginEditorWrapper.hpp"
#include "eq_core/BandParameters.hpp"
#include "eq_core/FreqEnvelope.hpp"
#include "eq_core/FrequencyTable.hpp"

void PluginProcessor::MatchingStatus::setState(State s)
{
    state_ = s;
    for (auto& cb : callbacks_)
        cb(state_);
}

PluginProcessor::PluginProcessor()
    : AudioProcessor(
          BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    addParameter(
        outputGainParam_ = new juce::AudioParameterFloat(
            "outputGain",
            "Output Gain",
            juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes{}.withLabel("dB")));
    // Band gain changes → update FftEq gains
    auto updateFftGains = [this](auto&&...)
    {
        std::array<float, eq_core::kNumBands> effectiveGains;
        const float strength = eqModel_.getStrength();
        const auto env = eq_core::computeFreqEnvelope(eqModel_.getFreqLow(), eqModel_.getFreqHigh());
        for (int i = 0; i < eq_core::kNumBands; ++i)
            effectiveGains[i] = eqModel_.getBandGain(i) * strength * env[i];
        fftEq_.setGains(effectiveGains);
    };
    eqModel_.registerBandChangedCallback([updateFftGains](int, float) { updateFftGains(); });
    eqModel_.registerAllBandsChangedCallback([updateFftGains](std::span<const float>) { updateFftGains(); });
    eqModel_.registerStrengthChangedCallback([updateFftGains](float) { updateFftGains(); });
    eqModel_.registerFreqRangeChangedCallback([updateFftGains](float, float) { updateFftGains(); });
}

PluginProcessor::~PluginProcessor() = default;

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    fftEq_.prepare(sampleRate);
    audioCapture_.prepare(sampleRate, 30);
    monoMixBuffer_.resize(static_cast<size_t>(samplesPerBlock));
    setLatencySamples(fftEq_.latencySamples());

    // Push current model state into FftEq
    std::array<float, eq_core::kNumBands> effectiveGains;
    const float strength = eqModel_.getStrength();
    const auto env = eq_core::computeFreqEnvelope(eqModel_.getFreqLow(), eqModel_.getFreqHigh());
    for (int i = 0; i < eq_core::kNumBands; ++i)
        effectiveGains[i] = eqModel_.getBandGain(i) * strength * env[i];
    fftEq_.setGains(effectiveGains);
}

void PluginProcessor::releaseResources()
{
    fftEq_.reset();
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // Capture BEFORE EQ (original signal)
    if (audioCapture_.isCapturing())
    {
        int numSamples = buffer.getNumSamples();
        if (buffer.getNumChannels() >= 2)
        {
            const float* left = buffer.getReadPointer(0);
            const float* right = buffer.getReadPointer(1);
            for (int i = 0; i < numSamples; ++i)
                monoMixBuffer_[i] = (left[i] + right[i]) * 0.5f;
        }
        else
        {
            std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + numSamples, monoMixBuffer_.begin());
        }
        audioCapture_.writeSamples(monoMixBuffer_.data(), numSamples);
        matchingStatus_.setCapturedDuration(audioCapture_.getCapturedDurationSeconds());
    }

    // EQ processing
    if (!eqModel_.isBypassed())
    {
        fftEq_.process(buffer);
    }

    buffer.applyGain(juce::Decibels::decibelsToGain(outputGainParam_->get()));
}

void PluginProcessor::setIrSize(int blockSize)
{
    juce::ScopedLock lock(getCallbackLock());
    irSize_ = blockSize;
    fftEq_.setBlockSize(blockSize);
    setLatencySamples(blockSize);
    updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withLatencyChanged(true));
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditorWrapper(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto xml = std::make_unique<juce::XmlElement>("MatchGEQ");
    for (int i = 0; i < eq_core::kNumBands; ++i)
        xml->setAttribute("band" + juce::String(i), eqModel_.getBandGain(i));
    xml->setAttribute("strength", eqModel_.getStrength());
    xml->setAttribute("freqLowBand", eqModel_.getFreqLow());
    xml->setAttribute("freqHighBand", eqModel_.getFreqHigh());
    xml->setAttribute("bypass", eqModel_.isBypassed());
    xml->setAttribute("outputGain", outputGainParam_->get());
    xml->setAttribute("displayRangeDb", maxCorrectionDb_);
    copyXmlToBinary(*xml, destData);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml || xml->getTagName() != "MatchGEQ") return;

    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        eqModel_.setBandGain(i, static_cast<float>(xml->getDoubleAttribute("band" + juce::String(i), 0.0)));
    }
    eqModel_.setStrength(static_cast<float>(xml->getDoubleAttribute("strength", 1.0)));
    eqModel_.setFreqLow(static_cast<float>(xml->getDoubleAttribute("freqLowBand", 0.0)));
    eqModel_.setFreqHigh(static_cast<float>(xml->getDoubleAttribute("freqHighBand", 30.0)));
    eqModel_.setBypassed(xml->getBoolAttribute("bypass", false));
    *outputGainParam_ = static_cast<float>(xml->getDoubleAttribute("outputGain", 0.0));
    setMaxCorrectionDb(static_cast<float>(xml->getDoubleAttribute("displayRangeDb", 6.0)));
}

// --- IMatchingController ---

void PluginProcessor::addReferenceFile(const std::filesystem::path& file)
{
    if (referenceFiles_.size() < 5)
    {
        referenceFiles_.push_back(file);
        matchingStatus_.setRefCount(static_cast<int>(referenceFiles_.size()));
        std::vector<std::string> names;
        for (const auto& p : referenceFiles_)
            names.push_back(p.filename().string());
        matchingStatus_.setReferenceFileNames(std::move(names));
    }
}

void PluginProcessor::clearReferenceFiles()
{
    referenceFiles_.clear();
    refSpectrum_.reset();
    matchingStatus_.setRefCount(0);
    matchingStatus_.setReferenceFileNames({});
    matchingStatus_.clearRefSpectrum();
}

void PluginProcessor::toggleLearn()
{
    if (audioCapture_.isCapturing())
    {
        audioCapture_.stopCapture();
        analyzeCapture();
    }
    else
    {
        capturedSpectrum_.reset();
        audioCapture_.startCapture();
        matchingStatus_.setState(eq_core::IMatchingStatus::State::Learning);
    }
}

void PluginProcessor::clearCapture()
{
    audioCapture_.stopCapture();
    matchingStatus_.setState(eq_core::IMatchingStatus::State::Idle);
    matchingStatus_.setCapturedDuration(0.0f);
}

void PluginProcessor::analyzeCapture()
{
    matchingStatus_.setState(eq_core::IMatchingStatus::State::Analyzing);

    std::thread(
        [this]()
        {
            auto capturedAudio = audioCapture_.getCapturedAudio();
            capturedSpectrum_ = spectrumAnalyzer_.analyze(capturedAudio, audioCapture_.getSampleRate());

            if (refSpectrum_)
            {
                matching_engine::MatchingEngine::Config config;
                config.maxCorrectionDb = maxCorrectionDb_;
                config.strength = 1.0f;
                lastCorrection_ = matchingEngine_.computeCorrection(*refSpectrum_, *capturedSpectrum_, config);
                matchingStatus_.setLastCorrection(lastCorrection_);
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Ready);
            }
            else
            {
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Captured);
            }
        })
        .detach();
}

void PluginProcessor::analyzeReferences()
{
    matchingStatus_.setState(eq_core::IMatchingStatus::State::Analyzing);

    std::thread(
        [this]()
        {
            std::vector<spectrum_analyzer::SpectrumData> refSpectra;
            for (const auto& path : referenceFiles_)
            {
                auto loaded = fileLoader_.load(juce::File(path.string()), audioCapture_.getSampleRate());
                if (!loaded.samples.empty())
                {
                    refSpectra.push_back(spectrumAnalyzer_.analyze(loaded.samples, loaded.sampleRate));
                }
            }

            if (refSpectra.empty())
            {
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Error);
                return;
            }

            refSpectrum_ = spectrum_analyzer::SpectrumAnalyzer::average(refSpectra);

            // Map reference spectrum to 31 ISO bands for display.
            // Normalize by the mean of the 31 ISO band values so the curve shape is
            // preserved across its full dynamic range (no hard clamp).
            {
                const auto& magDb = refSpectrum_->magnitudeDb;
                int numBins = static_cast<int>(magDb.size());
                float binWidth = static_cast<float>(refSpectrum_->sampleRate) / static_cast<float>(2 * (numBins - 1));

                std::array<float, eq_core::kNumBands> bands{};
                float sum = 0.0f;
                for (int i = 0; i < eq_core::kNumBands; ++i)
                {
                    int bin = static_cast<int>(eq_core::kIsoFrequencies[i] / binWidth + 0.5f);
                    bin = std::clamp(bin, 0, numBins - 1);
                    bands[i] = magDb[static_cast<size_t>(bin)];
                    sum += bands[i];
                }
                float mean = sum / static_cast<float>(eq_core::kNumBands);
                for (float& v : bands)
                    v -= mean;
                matchingStatus_.setRefSpectrumBands(bands);
            }

            if (capturedSpectrum_)
            {
                matching_engine::MatchingEngine::Config config;
                config.maxCorrectionDb = maxCorrectionDb_;
                config.strength = 1.0f;
                lastCorrection_ = matchingEngine_.computeCorrection(*refSpectrum_, *capturedSpectrum_, config);
                matchingStatus_.setLastCorrection(lastCorrection_);
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Ready);
            }
            else
            {
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Idle);
            }
        })
        .detach();
}

void PluginProcessor::applyCorrection()
{
    eqModel_.setAllBandGains(lastCorrection_);
}

void PluginProcessor::setMaxCorrectionDb(float maxDb)
{
    maxCorrectionDb_ = maxDb;
}

void PluginProcessor::removeReferenceFile(int index)
{
    if (index < 0 || index >= static_cast<int>(referenceFiles_.size())) return;
    referenceFiles_.erase(referenceFiles_.begin() + index);
    matchingStatus_.setRefCount(static_cast<int>(referenceFiles_.size()));
    std::vector<std::string> names;
    for (const auto& p : referenceFiles_)
        names.push_back(p.filename().string());
    matchingStatus_.setReferenceFileNames(std::move(names));
    refSpectrum_.reset();
    matchingStatus_.clearRefSpectrum();
}

eq_core::IEqModel& PluginProcessor::getEqModel()
{
    return eqModel_;
}

eq_core::IMatchingStatus& PluginProcessor::getMatchingStatus()
{
    return matchingStatus_;
}

eq_core::IMatchingController& PluginProcessor::getMatchingController()
{
    return *this;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
