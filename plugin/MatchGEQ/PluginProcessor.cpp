#include "PluginProcessor.hpp"

#include "PluginEditorWrapper.hpp"
#include "PluginState.hpp"
#include "eq_core/BandParameters.hpp"
#include "eq_core/FreqEnvelope.hpp"
#include "eq_core/FrequencyTable.hpp"

#include <algorithm>
#include <exception>
#include <utility>

namespace
{

constexpr size_t kMaxReferenceFiles = 5;

std::vector<std::string> referenceFileNames(const std::vector<std::filesystem::path>& referenceFiles)
{
    std::vector<std::string> names;
    names.reserve(referenceFiles.size());
    for (const auto& path : referenceFiles)
    {
        names.push_back(path.filename().string());
    }
    return names;
}

std::optional<std::array<float, eq_core::kNumBands>> spectrumBands(const spectrum_analyzer::SpectrumData& spectrum)
{
    const auto& magnitudeDb = spectrum.magnitudeDb;
    const int numBins = static_cast<int>(magnitudeDb.size());
    if (numBins < 2 || spectrum.sampleRate <= 0.0)
    {
        return std::nullopt;
    }

    const float binWidth = static_cast<float>(spectrum.sampleRate) / static_cast<float>(2 * (numBins - 1));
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
    {
        value -= mean;
    }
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

std::optional<std::array<float, eq_core::kNumBands>> PluginProcessor::MatchingStatus::correctionForRevision(
    std::uint64_t revision) const
{
    const std::scoped_lock lock(mutex_);
    if (revision != revision_ || state_ != State::Ready)
    {
        return std::nullopt;
    }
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

eq_core::Subscription PluginProcessor::MatchingStatus::onStatusChanged(StatusCallback callback)
{
    return callbacks_.add(std::move(callback));
}

std::size_t PluginProcessor::MatchingStatus::subscriberCount() const
{
    return callbacks_.size();
}

void PluginProcessor::MatchingStatus::beginRevision(std::uint64_t revision, State state)
{
    {
        const std::scoped_lock lock(mutex_);
        if (revision < revision_)
        {
            return;
        }
        revision_ = revision;
        state_ = state;
        lastCorrection_ = {};
        referenceWarnings_.clear();
    }
    callbacks_.notify(-1, state);
}

bool PluginProcessor::MatchingStatus::publishAnalysis(
    std::uint64_t revision,
    State state,
    const std::optional<std::array<float, eq_core::kNumBands>>& correction,
    const std::optional<std::array<float, eq_core::kNumBands>>& refSpectrumBands,
    juce::StringArray referenceWarnings)
{
    {
        const std::scoped_lock lock(mutex_);
        if (revision != revision_)
        {
            return false;
        }

        lastCorrection_ = correction.value_or(std::array<float, eq_core::kNumBands>{});
        refSpectrumBands_ = refSpectrumBands.value_or(std::array<float, eq_core::kNumBands>{});
        hasRefSpectrum_ = refSpectrumBands.has_value();
        referenceWarnings_ = std::move(referenceWarnings);
        state_ = state;
    }
    callbacks_.notify(-1, state);
    return true;
}

juce::StringArray PluginProcessor::MatchingStatus::takeReferenceWarnings()
{
    const std::scoped_lock lock(mutex_);
    return std::exchange(referenceWarnings_, {});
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
    , eqModel_(*this)
{
    // Model callbacks run on the message/control thread. Host automation writes
    // the parameters directly and is picked up by the worker or offline callback.
    const auto updateFromControl = [this](auto&&...)
    {
        const std::scoped_lock dspLock(dspControlMutex_);
        if (prepared_.load(std::memory_order_acquire))
        {
            synchronizeFilter();
        }
    };
    controlSubscriptions_[0] =
        eqModel_.registerBandChangedCallback([updateFromControl](int, float) { updateFromControl(); });
    controlSubscriptions_[1] =
        eqModel_.registerAllBandsChangedCallback([updateFromControl](std::span<const float>) { updateFromControl(); });
    controlSubscriptions_[2] =
        eqModel_.registerStrengthChangedCallback([updateFromControl](float) { updateFromControl(); });
    controlSubscriptions_[3] =
        eqModel_.registerFreqRangeChangedCallback([updateFromControl](float, float) { updateFromControl(); });
    analysisWorker_ = std::jthread([this](std::stop_token stopToken) { runAnalysisWorker(stopToken); });
    parameterWorker_ = std::jthread([this](std::stop_token token) { runParameterWorker(token); });
}

PluginProcessor::~PluginProcessor()
{
    parameterWorker_.request_stop();
    if (parameterWorker_.joinable())
    {
        parameterWorker_.join();
    }
    analysisWorker_.request_stop();
    analysisCondition_.notify_all();
    if (analysisWorker_.joinable())
    {
        analysisWorker_.join();
    }
}

void PluginProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    dspSampleRate_.store(sampleRate, std::memory_order_release);
    prepared_.store(false, std::memory_order_release);
    transportKnown_.store(false, std::memory_order_release);
    const std::scoped_lock dspLock(dspControlMutex_);
    applyIrSize(irSize_.load(std::memory_order_acquire));
    synchronizeFilter();
    fftEq_.prepare(sampleRate);
    outputGainSmoother_.reset(sampleRate, 0.02);
    outputGainSmoother_.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(eqModel_.outputGain().get()));
    audioCapture_.prepare(sampleRate, 30);
    delayedDryScratch_.setSize(fft_eq::FftEq::kMaxChannels, std::max(samplesPerBlock, 1), false, false, true);
    prepareDryDelay();
    bypassMix_ = eqModel_.isBypassed() ? 1.0f : 0.0f;
    setLatencySamples(fftEq_.latencySamples());

    prepared_.store(true, std::memory_order_release);
}

void PluginProcessor::releaseResources()
{
    prepared_.store(false, std::memory_order_release);
    const std::scoped_lock dspLock(dspControlMutex_);
    fftEq_.reset();
    prepareDryDelay();
}

void PluginProcessor::reset()
{
    const juce::ScopedLock audioLock(getCallbackLock());
    fftEq_.reset();
    for (auto& channel : dryDelay_)
    {
        std::fill(channel.begin(), channel.end(), 0.0f);
    }
    delayedDryScratch_.clear();
    dryDelayWritePos_ = 0;
    bypassMix_ = eqModel_.isBypassed() ? 1.0f : 0.0f;
    outputGainSmoother_.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(eqModel_.outputGain().get()));
}

double PluginProcessor::getTailLengthSeconds() const
{
    return (fft_eq::FftEq::kFilterLength - 1 + getActiveIrSize()) / dspSampleRate_.load(std::memory_order_acquire);
}

void PluginProcessor::prepareDryDelay()
{
    for (auto& channel : dryDelay_)
    {
        channel.assign(static_cast<size_t>(fftEq_.latencySamples()), 0.0f);
    }
    dryDelayWritePos_ = 0;
    delayedDryScratch_.clear();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto inputLayout = layouts.getMainInputChannelSet();
    const auto outputLayout = layouts.getMainOutputChannelSet();
    return inputLayout == outputLayout &&
        (inputLayout == juce::AudioChannelSet::mono() || inputLayout == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processAudio(buffer, false);
}

void PluginProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    processAudio(buffer, true);
}

void PluginProcessor::processAudio(juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;

    if (auto* currentPlayHead = getPlayHead())
    {
        const auto position = currentPlayHead->getPosition();
        transportKnown_.store(position.hasValue(), std::memory_order_release);
        if (position)
        {
            transportPlaying_.store(position->getIsPlaying(), std::memory_order_release);
        }
    }
    else
    {
        transportKnown_.store(false, std::memory_order_release);
    }

    if (isNonRealtime())
    {
        const std::scoped_lock dspLock(dspControlMutex_);
        synchronizeFilter();
    }

    const int numSamples = buffer.getNumSamples();
    const int inputChannels = getTotalNumInputChannels();
    for (int channel = inputChannels; channel < getTotalNumOutputChannels(); ++channel)
    {
        buffer.clear(channel, 0, numSamples);
    }

    // Capture BEFORE EQ (original signal)
    const int captureChannels = std::min(inputChannels, buffer.getNumChannels());
    if (audioCapture_.isCapturing() && captureChannels > 0 && numSamples > 0)
    {
        const auto* left = buffer.getReadPointer(0);
        const auto* right = captureChannels >= 2 ? buffer.getReadPointer(1) : left;
        audioCapture_.writeSamples(left, right, numSamples);
        matchingStatus_.setCapturedDuration(audioCapture_.getCapturedDurationSeconds());
    }

    const int numChannels = std::min(buffer.getNumChannels(), fft_eq::FftEq::kMaxChannels);
    int position = 0;
    while (position < numSamples && numChannels > 0)
    {
        const int chunkSize = std::min(numSamples - position, delayedDryScratch_.getNumSamples());

        for (int i = 0; i < chunkSize; ++i)
        {
            for (int channel = 0; channel < numChannels; ++channel)
            {
                delayedDryScratch_.setSample(channel, i, dryDelay_[channel][static_cast<size_t>(dryDelayWritePos_)]);
                dryDelay_[channel][static_cast<size_t>(dryDelayWritePos_)] = buffer.getSample(channel, position + i);
            }
            dryDelayWritePos_ = (dryDelayWritePos_ + 1) % fftEq_.latencySamples();
        }

        juce::AudioBuffer<float> wetChunk(buffer.getArrayOfWritePointers(), numChannels, position, chunkSize);
        fftEq_.process(wetChunk);

        const bool shouldBypass = hostBypassed || eqModel_.isBypassed();
        const float targetMix = shouldBypass ? 1.0f : 0.0f;
        constexpr float mixStep = 1.0f / static_cast<float>(kBypassTransitionSamples);
        for (int i = 0; i < chunkSize; ++i)
        {
            if (bypassMix_ < targetMix)
            {
                bypassMix_ = std::min(targetMix, bypassMix_ + mixStep);
            }
            else if (bypassMix_ > targetMix)
            {
                bypassMix_ = std::max(targetMix, bypassMix_ - mixStep);
            }

            for (int channel = 0; channel < numChannels; ++channel)
            {
                const float wet = wetChunk.getSample(channel, i);
                const float dry = delayedDryScratch_.getSample(channel, i);
                wetChunk.setSample(channel, i, wet + bypassMix_ * (dry - wet));
            }
        }
        position += chunkSize;
    }

    outputGainSmoother_.setTargetValue(juce::Decibels::decibelsToGain(eqModel_.outputGain().get()));
    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float gain = outputGainSmoother_.getNextValue();
        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
        {
            buffer.setSample(channel, sample, buffer.getSample(channel, sample) * gain);
        }
    }
}

void PluginProcessor::setIrSize(int newBlockSize)
{
    if (newBlockSize != 512 && newBlockSize != 1024 && newBlockSize != 2048 && newBlockSize != 4096 &&
        newBlockSize != 8192)
    {
        return;
    }
    irSize_.store(newBlockSize, std::memory_order_release);
    applyPendingIrSize();
}

void PluginProcessor::applyPendingIrSize()
{
    const auto canApply = [this]
    {
        return !prepared_.load(std::memory_order_acquire) ||
            (transportKnown_.load(std::memory_order_acquire) && !transportPlaying_.load(std::memory_order_acquire));
    };
    if (!canApply())
    {
        return;
    }
    const juce::ScopedLock audioLock(getCallbackLock());
    const std::scoped_lock dspLock(dspControlMutex_);
    if (!canApply())
    {
        return;
    }
    applyIrSize(irSize_.load(std::memory_order_acquire));
}

void PluginProcessor::applyIrSize(int size)
{
    if (activeIrSize_.load(std::memory_order_acquire) == size)
    {
        return;
    }
    fftEq_.setBlockSize(size);
    prepareDryDelay();
    setLatencySamples(size);
    activeIrSize_.store(size, std::memory_order_release);
}

void PluginProcessor::synchronizeFilter()
{
    const auto gains = eqModel_.effectiveGains();
    if (hasDesignedGains_ && gains == designedGains_)
    {
        return;
    }
    fftEq_.setGains(gains);
    designedGains_ = gains;
    hasDesignedGains_ = true;
}

void PluginProcessor::runParameterWorker(std::stop_token token)
{
    while (!token.stop_requested())
    {
        if (getIrSize() != getActiveIrSize())
        {
            applyPendingIrSize();
        }
        {
            const std::scoped_lock lock(dspControlMutex_);
            if (prepared_.load(std::memory_order_acquire) && !isNonRealtime())
            {
                synchronizeFilter();
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

void PluginProcessor::refreshEditorState()
{
    eqModel_.refreshPresentation();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditorWrapper(*this);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    const juce::ScopedLock audioLock(getCallbackLock());
    matchgeq::PluginState state;
    state.parameters = eqModel_.values();
    state.irSize = getIrSize();
    {
        const std::scoped_lock lock(analysisMutex_);
        state.correctionLimitDb = maxCorrectionDb_.load(std::memory_order_acquire);
        state.matchMode = getMatchMode();
        state.normalization = getMatchNormalization();
        state.referenceFiles = referenceFiles_;
        state.capturedSpectrum = capturedSpectrum_;
        state.referenceSpectrum = refSpectrum_;
        state.referenceBassProfiles = referenceBassProfiles_;
        state.capturedDuration = matchingStatus_.getCapturedDurationSeconds();
        state.correction = matchingStatus_.correctionForRevision(currentAnalysisRevision_);
        state.analysisFailed = matchingStatus_.getState() == eq_core::IMatchingStatus::State::Error;
    }
    copyXmlToBinary(*matchgeq::serializeState(state), destination);
}

void PluginProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    constexpr int maxStateBytes = 2 * 1024 * 1024;
    if (data == nullptr || sizeInBytes <= 0 || sizeInBytes > maxStateBytes)
    {
        return;
    }
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml)
    {
        return;
    }
    const auto restored = matchgeq::parseState(*xml);
    if (!restored)
    {
        return;
    }

    const juce::ScopedLock audioLock(getCallbackLock());
    audioCapture_.stopCapture();
    {
        const std::scoped_lock dspLock(dspControlMutex_);
        eqModel_.restore(restored->parameters);
        irSize_.store(restored->irSize, std::memory_order_release);
        applyIrSize(restored->irSize);
        synchronizeFilter();
        fftEq_.reset();
        prepareDryDelay();
        bypassMix_ = eqModel_.isBypassed() ? 1.0f : 0.0f;
        outputGainSmoother_.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(eqModel_.outputGain().get()));
        setLatencySamples(restored->irSize);
    }

    std::uint64_t revision = 0;
    {
        const std::scoped_lock lock(analysisMutex_);
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        maxCorrectionDb_.store(restored->correctionLimitDb, std::memory_order_release);
        matchMode_.store(restored->matchMode, std::memory_order_release);
        normalization_.store(restored->normalization, std::memory_order_release);
        referenceFiles_ = restored->referenceFiles;
        capturedAudio_.reset();
        capturedSpectrum_ = restored->capturedSpectrum;
        capturedSampleRate_ = capturedSpectrum_ ? capturedSpectrum_->power.sampleRate : 0.0;
        refSpectrum_ = restored->referenceSpectrum;
        referenceBassProfiles_ = restored->referenceBassProfiles;
    }
    using State = eq_core::IMatchingStatus::State;
    const auto state = restored->analysisFailed
        ? State::Error
        : (restored->correction ? State::Ready : (restored->capturedSpectrum ? State::Captured : State::Idle));
    matchingStatus_.setReferenceFiles(referenceFileNames(restored->referenceFiles));
    matchingStatus_.setCapturedDuration(restored->capturedDuration);
    matchingStatus_.beginRevision(revision, state);
    matchingStatus_.publishAnalysis(
        revision,
        state,
        restored->correction,
        restored->referenceSpectrum ? spectrumBands(restored->referenceSpectrum->power) : std::nullopt);
}

// --- IMatchingController ---

void PluginProcessor::addReferenceFile(const std::filesystem::path& file)
{
    std::uint64_t revision = 0;
    std::vector<std::string> names;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        if (referenceFiles_.size() >= kMaxReferenceFiles)
        {
            return;
        }

        referenceFiles_.push_back(file);
        refSpectrum_.reset();
        referenceBassProfiles_.clear();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        names = referenceFileNames(referenceFiles_);
        hasCapture = static_cast<bool>(capturedAudio_ || capturedSpectrum_);
    }
    matchingStatus_.setReferenceFiles(std::move(names));
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        audioCapture_.isCapturing()
            ? eq_core::IMatchingStatus::State::Learning
            : (hasCapture ? eq_core::IMatchingStatus::State::Captured : eq_core::IMatchingStatus::State::Idle));
}

void PluginProcessor::clearReferenceFiles()
{
    std::uint64_t revision = 0;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        referenceFiles_.clear();
        refSpectrum_.reset();
        referenceBassProfiles_.clear();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        hasCapture = static_cast<bool>(capturedAudio_ || capturedSpectrum_);
    }
    matchingStatus_.setReferenceFiles({});
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        audioCapture_.isCapturing()
            ? eq_core::IMatchingStatus::State::Learning
            : (hasCapture ? eq_core::IMatchingStatus::State::Captured : eq_core::IMatchingStatus::State::Idle));
}

void PluginProcessor::toggleLearn()
{
    if (audioCapture_.isCapturing())
    {
        audioCapture_.stopCapture();
        const auto [left, right] = audioCapture_.getCapturedStereo();
        {
            const std::scoped_lock lock(analysisMutex_);
            capturedAudio_ = std::make_shared<const CapturedAudio>(CapturedAudio{
                std::vector<float>(left.begin(), left.end()), std::vector<float>(right.begin(), right.end())});
            capturedSampleRate_ = audioCapture_.getSampleRate();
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

void PluginProcessor::queueAnalysis(
    AnalysisKind kind,
    std::optional<eq_core::MatchMode> newMode,
    std::optional<eq_core::MatchNormalization> newNormalization)
{
    AnalysisJob job;
    {
        const std::scoped_lock lock(analysisMutex_);
        if (newMode && matchMode_.exchange(*newMode, std::memory_order_acq_rel) == *newMode)
        {
            return;
        }
        if (newNormalization &&
            normalization_.exchange(*newNormalization, std::memory_order_acq_rel) == *newNormalization)
        {
            return;
        }
        if ((newMode || newNormalization) && ((!capturedAudio_ && !capturedSpectrum_) || audioCapture_.isCapturing()))
        {
            return;
        }
        job.kind = kind;
        job.revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        job.sampleRate = capturedSpectrum_ ? capturedSpectrum_->power.sampleRate
                                           : (capturedAudio_ ? capturedSampleRate_ : audioCapture_.getSampleRate());
        job.maxCorrectionDb = maxCorrectionDb_.load(std::memory_order_acquire);
        job.matchMode = getMatchMode();
        job.normalization = getMatchNormalization();
        job.capturedAudio = capturedAudio_;
        job.referenceFiles = referenceFiles_;
        job.capturedSpectrum = capturedSpectrum_;
        job.refSpectrum = refSpectrum_;
        job.referenceBassProfiles = referenceBassProfiles_;
    }

    matchingStatus_.beginRevision(job.revision, eq_core::IMatchingStatus::State::Analyzing);

    {
        const std::scoped_lock lock(analysisMutex_);
        if (job.revision != currentAnalysisRevision_)
        {
            return;
        }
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
                lock, [this, &stopToken]() { return stopToken.stop_requested() || pendingAnalysis_.has_value(); });
            if (stopToken.stop_requested())
            {
                return;
            }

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
        {
            return true;
        }
        const std::scoped_lock lock(analysisMutex_);
        return revision != currentAnalysisRevision_;
    };

    try
    {
        auto capturedSpectrum = std::move(job.capturedSpectrum);
        if (!capturedSpectrum && job.capturedAudio)
        {
            const double sampleRate = job.sampleRate > 0.0 ? job.sampleRate : 44100.0;
            const auto& [left, right] = *job.capturedAudio;
            capturedSpectrum =
                std::make_shared<const StereoSpectrum>(spectrumAnalyzer_.analyzeStereo(left, right, sampleRate));
        }
        const bool captureAnalysisFailed =
            capturedSpectrum && !matching_engine::isUsableSpectrum(capturedSpectrum->power);
        if (captureAnalysisFailed)
        {
            capturedSpectrum.reset();
        }

        if (isCancelled())
        {
            return;
        }

        auto refSpectrum = std::move(job.refSpectrum);
        // A reference-only analysis may precede LEARN at a different sample rate.
        if (refSpectrum && capturedSpectrum &&
            (refSpectrum->power.sampleRate != capturedSpectrum->power.sampleRate ||
             (!refSpectrum->hasChannels() && capturedSpectrum->hasChannels())))
        {
            refSpectrum.reset();
            job.referenceBassProfiles.clear();
        }
        bool referenceAnalysisFailed = false;
        juce::StringArray referenceWarnings;
        if (!job.referenceFiles.empty() &&
            (job.kind == AnalysisKind::References || !refSpectrum || job.referenceBassProfiles.empty()))
        {
            std::vector<StereoSpectrum> refSpectra;
            refSpectra.reserve(job.referenceFiles.size());
            std::vector<matching_engine::BassProfile> bassProfiles;
            bassProfiles.reserve(job.referenceFiles.size());
            const double targetSampleRate = job.sampleRate > 0.0 ? job.sampleRate : 44100.0;
            for (const auto& path : job.referenceFiles)
            {
                if (isCancelled())
                {
                    return;
                }

                const juce::File file(path.string());
                auto loaded = fileLoader_.loadStereo(file, targetSampleRate);
                if (isCancelled())
                {
                    return;
                }

                const auto filename = file.getFileName();
                if (loaded.channels[0].empty())
                {
                    referenceWarnings.add(filename + " - could not read audio");
                    continue;
                }
                if (loaded.channels[0].size() < kAnalysisFftSize)
                {
                    referenceWarnings.add(
                        filename + " - too short (needs " + juce::String(kAnalysisFftSize) + " samples)");
                    continue;
                }
                auto spectrum =
                    spectrumAnalyzer_.analyzeStereo(loaded.channels[0], loaded.channels[1], loaded.sampleRate);
                if (!matching_engine::isUsableSpectrum(spectrum.power))
                {
                    referenceWarnings.add(filename + " - silent or invalid audio");
                    continue;
                }
                bassProfiles.push_back(matching_engine::measureBassProfile(spectrum.power));
                refSpectra.push_back(std::move(spectrum));
            }

            if (refSpectra.empty())
            {
                referenceAnalysisFailed = !refSpectrum;
            }
            else
            {
                auto average = spectrum_analyzer::SpectrumAnalyzer::averageStereo(std::move(refSpectra));
                if (average.power.magnitudeDb.empty() || !average.hasChannels())
                {
                    referenceAnalysisFailed = true;
                }
                else
                {
                    refSpectrum = std::make_shared<const StereoSpectrum>(std::move(average));
                    job.referenceBassProfiles = std::move(bassProfiles);
                }
            }
        }

        if (job.kind == AnalysisKind::References && job.referenceFiles.empty())
        {
            referenceAnalysisFailed = true;
        }

        if (isCancelled())
        {
            return;
        }

        std::optional<std::array<float, eq_core::kNumBands>> correction;
        if (!captureAnalysisFailed && !referenceAnalysisFailed && capturedSpectrum && refSpectrum &&
            capturedSpectrum->hasChannels() && refSpectrum->hasChannels())
        {
            const matching_engine::MatchingEngine::Config config{
                .maxCorrectionDb = job.maxCorrectionDb,
                .useSpectralRms = job.normalization == eq_core::MatchNormalization::SpectralRms};
            correction = matching_engine::computeReferenceCorrection(
                *refSpectrum, *capturedSpectrum, job.referenceBassProfiles, job.matchMode, config);
        }

        const auto refBands = refSpectrum ? spectrumBands(refSpectrum->power) : std::nullopt;
        auto state = eq_core::IMatchingStatus::State::Idle;
        if (captureAnalysisFailed || referenceAnalysisFailed)
        {
            state = eq_core::IMatchingStatus::State::Error;
        }
        else if (correction)
        {
            state = eq_core::IMatchingStatus::State::Ready;
        }
        else if (capturedSpectrum)
        {
            state = eq_core::IMatchingStatus::State::Captured;
        }

        {
            const std::scoped_lock lock(analysisMutex_);
            if (job.revision != currentAnalysisRevision_ || stopToken.stop_requested())
            {
                return;
            }
            capturedSpectrum_ = std::move(capturedSpectrum);
            refSpectrum_ = std::move(refSpectrum);
            referenceBassProfiles_ = std::move(job.referenceBassProfiles);
        }

        matchingStatus_.publishAnalysis(job.revision, state, correction, refBands, std::move(referenceWarnings));
    }
    catch (const std::exception&)
    {
        matchingStatus_.publishAnalysis(
            job.revision, eq_core::IMatchingStatus::State::Error, std::nullopt, std::nullopt);
    }
    catch (...)
    {
        matchingStatus_.publishAnalysis(
            job.revision, eq_core::IMatchingStatus::State::Error, std::nullopt, std::nullopt);
    }
}

void PluginProcessor::analyzeCapture()
{
    queueAnalysis(AnalysisKind::Capture);
}

void PluginProcessor::analyzeReferences()
{
    if (audioCapture_.isCapturing())
    {
        return;
    }
    queueAnalysis(AnalysisKind::References);
}

void PluginProcessor::applyCorrection()
{
    std::optional<std::array<float, eq_core::kNumBands>> correction;
    {
        const std::scoped_lock lock(analysisMutex_);
        correction = matchingStatus_.correctionForRevision(currentAnalysisRevision_);
    }
    if (correction)
    {
        eqModel_.setAllBandGains(*correction);
    }
}

eq_core::MatchMode PluginProcessor::getMatchMode() const
{
    return matchMode_.load(std::memory_order_acquire);
}

void PluginProcessor::setMatchMode(eq_core::MatchMode mode)
{
    if (mode != eq_core::MatchMode::StereoPower && mode != eq_core::MatchMode::AverageLR)
    {
        return;
    }
    queueAnalysis(AnalysisKind::Capture, mode);
}

eq_core::MatchNormalization PluginProcessor::getMatchNormalization() const
{
    return normalization_.load(std::memory_order_acquire);
}

void PluginProcessor::setMatchNormalization(eq_core::MatchNormalization method)
{
    if (method != eq_core::MatchNormalization::BandMedian && method != eq_core::MatchNormalization::SpectralRms)
    {
        return;
    }
    queueAnalysis(AnalysisKind::Capture, std::nullopt, method);
}

bool PluginProcessor::needsStereoCapture() const
{
    const std::scoped_lock lock(analysisMutex_);
    return capturedSpectrum_ && !capturedSpectrum_->hasChannels();
}

void PluginProcessor::setMaxCorrectionDb(float maxDb)
{
    if (maxDb != 6.0f && maxDb != 12.0f)
    {
        return;
    }
    if (maxCorrectionDb_.exchange(maxDb, std::memory_order_acq_rel) == maxDb)
    {
        return;
    }

    bool hasCapture = false;
    std::uint64_t revision = 0;
    {
        const std::scoped_lock lock(analysisMutex_);
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        hasCapture = static_cast<bool>(capturedAudio_ || capturedSpectrum_);
    }
    matchingStatus_.beginRevision(
        revision,
        audioCapture_.isCapturing()
            ? eq_core::IMatchingStatus::State::Learning
            : (hasCapture ? eq_core::IMatchingStatus::State::Captured : eq_core::IMatchingStatus::State::Idle));
}

void PluginProcessor::removeReferenceFile(int index)
{
    std::vector<std::string> names;
    std::uint64_t revision = 0;
    bool hasCapture = false;
    {
        const std::scoped_lock lock(analysisMutex_);
        if (index < 0 || index >= static_cast<int>(referenceFiles_.size()))
        {
            return;
        }

        referenceFiles_.erase(referenceFiles_.begin() + index);
        refSpectrum_.reset();
        referenceBassProfiles_.clear();
        pendingAnalysis_.reset();
        revision = currentAnalysisRevision_ = ++nextAnalysisRevision_;
        names = referenceFileNames(referenceFiles_);
        hasCapture = static_cast<bool>(capturedAudio_ || capturedSpectrum_);
    }
    matchingStatus_.setReferenceFiles(std::move(names));
    matchingStatus_.clearRefSpectrum();
    matchingStatus_.beginRevision(
        revision,
        audioCapture_.isCapturing()
            ? eq_core::IMatchingStatus::State::Learning
            : (hasCapture ? eq_core::IMatchingStatus::State::Captured : eq_core::IMatchingStatus::State::Idle));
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
