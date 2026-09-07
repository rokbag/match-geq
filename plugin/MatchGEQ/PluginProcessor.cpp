#include "PluginProcessor.hpp"

#include "PluginEditorWrapper.hpp"
#include "eq_core/BandParameters.hpp"
#include "eq_core/FreqEnvelope.hpp"
#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <exception>

namespace
{

std::vector<std::string> referenceFileNames(
    const std::vector<std::filesystem::path>& referenceFiles)
{
    std::vector<std::string> names;
    names.reserve(referenceFiles.size());
    for (const auto& path : referenceFiles)
        names.push_back(path.filename().string());
    return names;
}

std::optional<std::array<float, eq_core::kNumBands>> spectrumBands(
    const spectrum_analyzer::SpectrumData& spectrum)
{
    const auto& magnitudeDb = spectrum.magnitudeDb;
    const int numBins = static_cast<int>(magnitudeDb.size());
    if (numBins < 2 || spectrum.sampleRate <= 0.0)
        return std::nullopt;

    const float binWidth =
        static_cast<float>(spectrum.sampleRate) / static_cast<float>(2 * (numBins - 1));
    std::array<float, eq_core::kNumBands> bands{};
    float sum = 0.0f;
    for (int i = 0; i < eq_core::kNumBands; ++i)
    {
        int bin = static_cast<int>(eq_core::kIsoFrequencies[i] / binWidth + 0.5f);
        bin = std::clamp(bin, 0, numBins - 1);
        bands[i] = magnitudeDb[static_cast<size_t>(bin)];
        sum += bands[i];
    }

    const float mean = sum / static_cast<float>(eq_core::kNumBands);
    for (float& value : bands)
        value -= mean;
    return bands;
}

} // namespace

eq_core::IMatchingStatus::State PluginProcessor::MatchingStatus::getState() const
{
    const std::scoped_lock lock(mutex_);
    return state_;
}

float PluginProcessor::MatchingStatus::getCapturedDurationSeconds() const
{
    return capturedDuration_.load(std::memory_order_acquire);
}

int PluginProcessor::MatchingStatus::getReferenceFileCount() const
{
    const std::scoped_lock lock(mutex_);
    return static_cast<int>(refFileNames_.size());
}

std::vector<std::string> PluginProcessor::MatchingStatus::getReferenceFileNames() const
{
    const std::scoped_lock lock(mutex_);
    return refFileNames_;
}

std::array<float, eq_core::kNumBands> PluginProcessor::MatchingStatus::getLastCorrection() const
{
    const std::scoped_lock lock(mutex_);
    return lastCorrection_;
}

std::array<float, eq_core::kNumBands> PluginProcessor::MatchingStatus::getRefSpectrumBands() const
{
    const std::scoped_lock lock(mutex_);
    return refSpectrumBands_;
}

bool PluginProcessor::MatchingStatus::hasRefSpectrum() const
{
    const std::scoped_lock lock(mutex_);
    return hasRefSpectrum_;
}

void PluginProcessor::MatchingStatus::onStatusChanged(StatusCallback callback)
{
    const std::scoped_lock lock(mutex_);
    callbacks_.push_back(std::move(callback));
}

void PluginProcessor::MatchingStatus::beginRevision(std::uint64_t revision, State state)
{
    std::vector<StatusCallback> callbacks;
    {
        const std::scoped_lock lock(mutex_);
        if (revision < revision_)
            return;
        revision_ = revision;
        state_ = state;
        callbacks = callbacks_;
    }
    for (auto& callback : callbacks)
        callback(state);
}

bool PluginProcessor::MatchingStatus::publishAnalysis(
    std::uint64_t revision,
    State state,
    const std::optional<std::array<float, eq_core::kNumBands>>& correction,
    const std::optional<std::array<float, eq_core::kNumBands>>& refSpectrumBands)
{
    std::vector<StatusCallback> callbacks;
    {
        const std::scoped_lock lock(mutex_);
        if (revision != revision_)
            return false;

        if (correction)
            lastCorrection_ = *correction;
        if (refSpectrumBands)
        {
            refSpectrumBands_ = *refSpectrumBands;
            hasRefSpectrum_ = true;
        }
        state_ = state;
        callbacks = callbacks_;
    }
    for (auto& callback : callbacks)
        callback(state);
    return true;
}

void PluginProcessor::MatchingStatus::setCapturedDuration(float duration)
{
    capturedDuration_.store(duration, std::memory_order_release);
}

void PluginProcessor::MatchingStatus::setReferenceFiles(std::vector<std::string> names)
{
    const std::scoped_lock lock(mutex_);
    refFileNames_ = std::move(names);
}

void PluginProcessor::MatchingStatus::clearRefSpectrum()
{
    const std::scoped_lock lock(mutex_);
    refSpectrumBands_ = {};
    hasRefSpectrum_ = false;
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
    eqModel_.registerBypassChangedCallback(
        [this](bool bypassed) { bypassed_.store(bypassed, std::memory_order_release); });

    analysisWorker_ = std::jthread(
        [this](std::stop_token stopToken) { runAnalysisWorker(stopToken); });
}

PluginProcessor::~PluginProcessor()
{
    analysisWorker_.request_stop();
    analysisCondition_.notify_all();
    if (analysisWorker_.joinable())
        analysisWorker_.join();
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    fftEq_.prepare(sampleRate);
    audioCapture_.prepare(sampleRate, 30);
    monoMixBuffer_.resize(static_cast<size_t>(std::max(samplesPerBlock, 1)));
    delayedDryScratch_.setSize(
        fft_eq::FftEq::kMaxChannels,
        std::max(samplesPerBlock, 1),
        false,
        false,
        true);
    prepareDryDelay();
    bypassMix_ = bypassed_.load(std::memory_order_acquire) ? 1.0f : 0.0f;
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
    prepareDryDelay();
}

void PluginProcessor::prepareDryDelay()
{
    for (auto& channel : dryDelay_)
        channel.assign(static_cast<size_t>(fftEq_.latencySamples()), 0.0f);
    dryDelayWritePos_ = 0;
    delayedDryScratch_.clear();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto inputLayout = layouts.getMainInputChannelSet();
    const auto outputLayout = layouts.getMainOutputChannelSet();
    return inputLayout == outputLayout
        && (inputLayout == juce::AudioChannelSet::mono()
            || inputLayout == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processAudio(buffer, false);
}

void PluginProcessor::processBlockBypassed(
    juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer&)
{
    processAudio(buffer, true);
}

void PluginProcessor::processAudio(juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear(channel, 0, numSamples);

    // Capture BEFORE EQ (original signal)
    if (audioCapture_.isCapturing())
    {
        const int numChannels = buffer.getNumChannels();
        int position = 0;
        while (position < numSamples && numChannels > 0)
        {
            const int chunkSize = std::min(
                numSamples - position, static_cast<int>(monoMixBuffer_.size()));
            if (numChannels >= 2)
            {
                const float* left = buffer.getReadPointer(0, position);
                const float* right = buffer.getReadPointer(1, position);
                for (int i = 0; i < chunkSize; ++i)
                    monoMixBuffer_[i] = (left[i] + right[i]) * 0.5f;
            }
            else
            {
                const float* mono = buffer.getReadPointer(0, position);
                std::copy(mono, mono + chunkSize, monoMixBuffer_.begin());
            }

            audioCapture_.writeSamples(monoMixBuffer_.data(), chunkSize);
            position += chunkSize;
        }
        matchingStatus_.setCapturedDuration(audioCapture_.getCapturedDurationSeconds());
    }

    const int numChannels = std::min(buffer.getNumChannels(), fft_eq::FftEq::kMaxChannels);
    int position = 0;
    while (position < numSamples && numChannels > 0)
    {
        const int chunkSize = std::min(
            numSamples - position,
            delayedDryScratch_.getNumSamples());

        for (int i = 0; i < chunkSize; ++i)
        {
            for (int channel = 0; channel < numChannels; ++channel)
            {
                delayedDryScratch_.setSample(
                    channel,
                    i,
                    dryDelay_[channel][static_cast<size_t>(dryDelayWritePos_)]);
                dryDelay_[channel][static_cast<size_t>(dryDelayWritePos_)] =
                    buffer.getSample(channel, position + i);
            }
            dryDelayWritePos_ = (dryDelayWritePos_ + 1) % fftEq_.latencySamples();
        }

        juce::AudioBuffer<float> wetChunk(
            buffer.getArrayOfWritePointers(),
            numChannels,
            position,
            chunkSize);
        fftEq_.process(wetChunk);

        const bool shouldBypass =
            hostBypassed || bypassed_.load(std::memory_order_acquire);
        const float targetMix = shouldBypass ? 1.0f : 0.0f;
        constexpr float mixStep = 1.0f / static_cast<float>(kBypassTransitionSamples);
        for (int i = 0; i < chunkSize; ++i)
        {
            if (bypassMix_ < targetMix)
                bypassMix_ = std::min(targetMix, bypassMix_ + mixStep);
            else if (bypassMix_ > targetMix)
                bypassMix_ = std::max(targetMix, bypassMix_ - mixStep);

            for (int channel = 0; channel < numChannels; ++channel)
            {
                const float wet = wetChunk.getSample(channel, i);
                const float dry = delayedDryScratch_.getSample(channel, i);
                wetChunk.setSample(channel, i, wet + bypassMix_ * (dry - wet));
            }
        }
        position += chunkSize;
    }

    buffer.applyGain(juce::Decibels::decibelsToGain(outputGainParam_->get()));
}

void PluginProcessor::setIrSize(int newBlockSize)
{
    juce::ScopedLock lock(getCallbackLock());
    irSize_.store(newBlockSize, std::memory_order_release);
    fftEq_.setBlockSize(newBlockSize);
    prepareDryDelay();
    setLatencySamples(newBlockSize);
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
    xml->setAttribute("bypass", bypassed_.load(std::memory_order_acquire));
    xml->setAttribute("outputGain", outputGainParam_->get());
    xml->setAttribute("displayRangeDb", maxCorrectionDb_.load(std::memory_order_acquire));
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
    std::uint64_t revision = 0;
    std::vector<std::string> names;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        if (referenceFiles_.size() >= 5)
            return;

        referenceFiles_.push_back(file);
        refSpectrum_.reset();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        names = referenceFileNames(referenceFiles_);
        hasCapture = static_cast<bool>(capturedAudio_);
    }
    matchingStatus_.setReferenceFiles(std::move(names));
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        audioCapture_.isCapturing()
            ? eq_core::IMatchingStatus::State::Learning
            : (hasCapture ? eq_core::IMatchingStatus::State::Captured
                          : eq_core::IMatchingStatus::State::Idle));
}

void PluginProcessor::clearReferenceFiles()
{
    std::uint64_t revision = 0;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        referenceFiles_.clear();
        refSpectrum_.reset();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        hasCapture = static_cast<bool>(capturedAudio_);
    }
    matchingStatus_.setReferenceFiles({});
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        hasCapture ? eq_core::IMatchingStatus::State::Captured
                   : eq_core::IMatchingStatus::State::Idle);
}

void PluginProcessor::toggleLearn()
{
    if (audioCapture_.isCapturing())
    {
        audioCapture_.stopCapture();
        const auto capturedAudio = audioCapture_.getCapturedAudio();
        {
            const std::scoped_lock lock(analysisMutex_);
            capturedAudio_ = std::make_shared<const std::vector<float>>(
                capturedAudio.begin(), capturedAudio.end());
            capturedSpectrum_.reset();
        }
        analyzeCapture();
    }
    else
    {
        std::uint64_t revision = 0;
        {
            const std::scoped_lock lock(analysisMutex_);
            capturedAudio_.reset();
            capturedSpectrum_.reset();
            pendingAnalysis_.reset();
            revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        }
        audioCapture_.startCapture();
        matchingStatus_.setCapturedDuration(0.0f);
        matchingStatus_.beginRevision(revision, eq_core::IMatchingStatus::State::Learning);
    }
}

void PluginProcessor::clearCapture()
{
    audioCapture_.stopCapture();
    std::uint64_t revision = 0;
    {
        const std::scoped_lock lock(analysisMutex_);
        capturedAudio_.reset();
        capturedSpectrum_.reset();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
    }
    matchingStatus_.beginRevision(revision, eq_core::IMatchingStatus::State::Idle);
    matchingStatus_.setCapturedDuration(0.0f);
}

void PluginProcessor::queueAnalysis(AnalysisKind kind)
{
    AnalysisJob job;
    {
        const std::scoped_lock lock(analysisMutex_);
        job.kind = kind;
        job.revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        job.sampleRate = audioCapture_.getSampleRate();
        job.maxCorrectionDb = maxCorrectionDb_.load(std::memory_order_acquire);
        job.capturedAudio = capturedAudio_;
        job.referenceFiles = referenceFiles_;
        job.capturedSpectrum = capturedSpectrum_;
        job.refSpectrum = refSpectrum_;
    }

    matchingStatus_.beginRevision(job.revision, eq_core::IMatchingStatus::State::Analyzing);

    {
        const std::scoped_lock lock(analysisMutex_);
        if (job.revision != currentAnalysisRevision_)
            return;
        pendingAnalysis_ = std::move(job);
    }
    analysisCondition_.notify_one();
}

void PluginProcessor::runAnalysisWorker(std::stop_token stopToken)
{
    while (!stopToken.stop_requested())
    {
        std::optional<AnalysisJob> job;
        {
            std::unique_lock lock(analysisMutex_);
            analysisCondition_.wait(
                lock,
                [this, &stopToken]()
                {
                    return stopToken.stop_requested() || pendingAnalysis_.has_value();
                });
            if (stopToken.stop_requested())
                return;

            job = std::move(pendingAnalysis_);
            pendingAnalysis_.reset();
        }

        processAnalysisJob(std::move(*job), stopToken);
    }
}

void PluginProcessor::processAnalysisJob(AnalysisJob job, std::stop_token stopToken)
{
    const auto isCancelled = [this, revision = job.revision, &stopToken]()
    {
        if (stopToken.stop_requested())
            return true;
        const std::scoped_lock lock(analysisMutex_);
        return revision != currentAnalysisRevision_;
    };

    try
    {
        auto capturedSpectrum = std::move(job.capturedSpectrum);
        if (!capturedSpectrum && job.capturedAudio)
        {
            const double sampleRate = job.sampleRate > 0.0 ? job.sampleRate : 44100.0;
            capturedSpectrum = std::make_shared<const spectrum_analyzer::SpectrumData>(
                spectrumAnalyzer_.analyze(*job.capturedAudio, sampleRate));
        }

        if (isCancelled())
            return;

        auto refSpectrum = std::move(job.refSpectrum);
        bool referenceAnalysisFailed = false;
        if (!refSpectrum && !job.referenceFiles.empty())
        {
            std::vector<spectrum_analyzer::SpectrumData> refSpectra;
            refSpectra.reserve(job.referenceFiles.size());
            const double targetSampleRate = job.sampleRate > 0.0 ? job.sampleRate : 44100.0;
            for (const auto& path : job.referenceFiles)
            {
                if (isCancelled())
                    return;

                auto loaded = fileLoader_.load(juce::File(path.string()), targetSampleRate);
                if (isCancelled())
                    return;
                if (!loaded.samples.empty())
                    refSpectra.push_back(spectrumAnalyzer_.analyze(loaded.samples, loaded.sampleRate));
            }

            if (refSpectra.empty())
            {
                referenceAnalysisFailed = true;
            }
            else
            {
                refSpectrum = std::make_shared<const spectrum_analyzer::SpectrumData>(
                    spectrum_analyzer::SpectrumAnalyzer::average(refSpectra));
            }
        }

        if (job.kind == AnalysisKind::References && job.referenceFiles.empty())
            referenceAnalysisFailed = true;

        if (isCancelled())
            return;

        std::optional<std::array<float, eq_core::kNumBands>> correction;
        if (!referenceAnalysisFailed && capturedSpectrum && refSpectrum)
        {
            matching_engine::MatchingEngine::Config config;
            config.maxCorrectionDb = job.maxCorrectionDb;
            config.strength = 1.0f;
            correction = matchingEngine_.computeCorrection(*refSpectrum, *capturedSpectrum, config);
        }

        const auto refBands = refSpectrum ? spectrumBands(*refSpectrum) : std::nullopt;
        auto state = eq_core::IMatchingStatus::State::Idle;
        if (referenceAnalysisFailed)
            state = eq_core::IMatchingStatus::State::Error;
        else if (correction)
            state = eq_core::IMatchingStatus::State::Ready;
        else if (capturedSpectrum)
            state = eq_core::IMatchingStatus::State::Captured;

        {
            const std::scoped_lock lock(analysisMutex_);
            if (job.revision != currentAnalysisRevision_ || stopToken.stop_requested())
                return;
            capturedSpectrum_ = std::move(capturedSpectrum);
            if (!referenceAnalysisFailed)
                refSpectrum_ = std::move(refSpectrum);
        }

        matchingStatus_.publishAnalysis(job.revision, state, correction, refBands);
    }
    catch (const std::exception&)
    {
        matchingStatus_.publishAnalysis(
            job.revision,
            eq_core::IMatchingStatus::State::Error,
            std::nullopt,
            std::nullopt);
    }
    catch (...)
    {
        matchingStatus_.publishAnalysis(
            job.revision,
            eq_core::IMatchingStatus::State::Error,
            std::nullopt,
            std::nullopt);
    }
}

void PluginProcessor::analyzeCapture()
{
    queueAnalysis(AnalysisKind::Capture);
}

void PluginProcessor::analyzeReferences()
{
    queueAnalysis(AnalysisKind::References);
}

void PluginProcessor::applyCorrection()
{
    if (matchingStatus_.getState() == eq_core::IMatchingStatus::State::Ready)
        eqModel_.setAllBandGains(matchingStatus_.getLastCorrection());
}

void PluginProcessor::setMaxCorrectionDb(float maxDb)
{
    if (maxCorrectionDb_.exchange(maxDb, std::memory_order_acq_rel) == maxDb)
        return;

    bool hasCapture = false;
    std::uint64_t revision = 0;
    {
        const std::scoped_lock lock(analysisMutex_);
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        hasCapture = static_cast<bool>(capturedAudio_);
    }
    matchingStatus_.beginRevision(
        revision,
        hasCapture ? eq_core::IMatchingStatus::State::Captured
                   : eq_core::IMatchingStatus::State::Idle);
}

void PluginProcessor::removeReferenceFile(int index)
{
    std::vector<std::string> names;
    std::uint64_t revision = 0;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        if (index < 0 || index >= static_cast<int>(referenceFiles_.size()))
            return;

        referenceFiles_.erase(referenceFiles_.begin() + index);
        refSpectrum_.reset();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        names = referenceFileNames(referenceFiles_);
        hasCapture = static_cast<bool>(capturedAudio_);
    }
    matchingStatus_.setReferenceFiles(std::move(names));
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        hasCapture ? eq_core::IMatchingStatus::State::Captured
                   : eq_core::IMatchingStatus::State::Idle);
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
