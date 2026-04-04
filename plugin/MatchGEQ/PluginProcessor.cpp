#include "PluginProcessor.hpp"

#include "eq_core/BandParameters.hpp"
#include "eq_core/FrequencyTable.hpp"
#include "PluginEditorWrapper.hpp"

void PluginProcessor::MatchingStatus::setState(State s)
{
    state_ = s;
    if (callback_)
        callback_(state_);
}

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    // Band gain changes → rebuild IR
    eqModel_.registerBandChangedCallback([this](int, float) { rebuildIr(); });
    eqModel_.registerAllBandsChangedCallback([this](std::span<const float>) { rebuildIr(); });
    eqModel_.registerStrengthChangedCallback([this](float) { rebuildIr(); });
}

PluginProcessor::~PluginProcessor() = default;

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    irGenerator_.setSampleRate(sampleRate);
    convolver_.prepare(sampleRate, samplesPerBlock);
    audioCapture_.prepare(sampleRate, 30);
    spectrumAnalyzer_.setFftSize(irSize_);
    monoMixBuffer_.resize(static_cast<size_t>(samplesPerBlock));

    rebuildIr();
}

void PluginProcessor::releaseResources()
{
    convolver_.reset();
}

void PluginProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
    juce::ScopedNoDenormals noDenormals;

    // Capture BEFORE EQ (original signal)
    if (audioCapture_.isCapturing())
    {
        int numSamples = buffer.getNumSamples();
        if (buffer.getNumChannels() >= 2)
        {
            const float *left = buffer.getReadPointer(0);
            const float *right = buffer.getReadPointer(1);
            for (int i = 0; i < numSamples; ++i)
                monoMixBuffer_[i] = (left[i] + right[i]) * 0.5f;
        }
        else
        {
            std::copy(buffer.getReadPointer(0), buffer.getReadPointer(0) + numSamples,
                      monoMixBuffer_.begin());
        }
        audioCapture_.writeSamples(monoMixBuffer_.data(), numSamples);
        matchingStatus_.setCapturedDuration(audioCapture_.getCapturedDurationSeconds());
    }

    // EQ processing
    if (!eqModel_.isBypassed())
    {
        convolver_.process(buffer);
    }
}

juce::AudioProcessorEditor *PluginProcessor::createEditor()
{
    return new PluginEditorWrapper(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto xml = std::make_unique<juce::XmlElement>("MatchGEQ");
    for (int i = 0; i < eq_core::kNumBands; ++i)
        xml->setAttribute("band" + juce::String(i), eqModel_.getBandGain(i));
    xml->setAttribute("strength", eqModel_.getStrength());
    xml->setAttribute("bypass", eqModel_.isBypassed());
    xml->setAttribute("irSize", irSize_);
    copyXmlToBinary(*xml, destData);
}

void PluginProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml || xml->getTagName() != "MatchGEQ")
        return;

    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        eqModel_.setBandGain(
            i, static_cast<float>(xml->getDoubleAttribute("band" + juce::String(i), 0.0)));
    }
    eqModel_.setStrength(static_cast<float>(xml->getDoubleAttribute("strength", 1.0)));
    eqModel_.setBypassed(xml->getBoolAttribute("bypass", false));
    irSize_ = xml->getIntAttribute("irSize", 4096);
    irGenerator_.setIrSize(irSize_);
    spectrumAnalyzer_.setFftSize(irSize_);
}

void PluginProcessor::rebuildIr()
{
    rebuildNeeded_.store(true);
    if (rebuildRunning_.exchange(true))
        return;

    std::thread(
        [this]()
        {
            while (rebuildNeeded_.exchange(false))
            {
                std::array<float, eq_core::kNumBands> effectiveGains;
                float strength = eqModel_.getStrength();
                for (int i = 0; i < eq_core::kNumBands; ++i)
                    effectiveGains[i] = eqModel_.getBandGain(i) * strength;

                auto ir = irGenerator_.generate(effectiveGains);
                convolver_.loadIr(std::move(ir));
            }
            rebuildRunning_.store(false);
        })
        .detach();
}

// --- IMatchingController ---

void PluginProcessor::addReferenceFile(const std::filesystem::path &file)
{
    if (referenceFiles_.size() < 5)
    {
        referenceFiles_.push_back(file);
        matchingStatus_.setRefCount(static_cast<int>(referenceFiles_.size()));
    }
}

void PluginProcessor::clearReferenceFiles()
{
    referenceFiles_.clear();
    matchingStatus_.setRefCount(0);
}

void PluginProcessor::toggleLearn()
{
    if (audioCapture_.isCapturing())
    {
        audioCapture_.stopCapture();
        matchingStatus_.setState(eq_core::IMatchingStatus::State::Captured);
    }
    else
    {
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

void PluginProcessor::analyze()
{
    matchingStatus_.setState(eq_core::IMatchingStatus::State::Analyzing);

    std::thread(
        [this]()
        {
            auto targetAudio = audioCapture_.getCapturedAudio();
            auto targetSpectrum =
                spectrumAnalyzer_.analyze(targetAudio, audioCapture_.getSampleRate());

            std::vector<spectrum_analyzer::SpectrumData> refSpectra;
            for (const auto &path : referenceFiles_)
            {
                auto loaded =
                    fileLoader_.load(juce::File(path.string()), audioCapture_.getSampleRate());
                if (!loaded.samples.empty())
                {
                    auto spectrum = spectrumAnalyzer_.analyze(loaded.samples, loaded.sampleRate);
                    refSpectra.push_back(std::move(spectrum));
                }
            }

            if (refSpectra.empty())
            {
                matchingStatus_.setState(eq_core::IMatchingStatus::State::Error);
                return;
            }

            auto refSpectrum = spectrum_analyzer::SpectrumAnalyzer::average(refSpectra);

            matching_engine::MatchingEngine::Config config;
            config.maxCorrectionDb = 6.0f;
            config.strength = 1.0f;
            lastCorrection_ =
                matchingEngine_.computeCorrection(refSpectrum, targetSpectrum, config);

            matchingStatus_.setState(eq_core::IMatchingStatus::State::Ready);
        })
        .detach();
}

void PluginProcessor::applyCorrection()
{
    eqModel_.setAllBandGains(lastCorrection_);
}

eq_core::IEqModel &PluginProcessor::getEqModel()
{
    return eqModel_;
}

eq_core::IMatchingStatus &PluginProcessor::getMatchingStatus()
{
    return matchingStatus_;
}

eq_core::IMatchingController &PluginProcessor::getMatchingController()
{
    return *this;
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
