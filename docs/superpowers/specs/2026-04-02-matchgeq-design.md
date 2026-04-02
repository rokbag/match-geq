# MatchGEQ — Design Spec v1

## Overview

31-band mastering graphic EQ (ISO 1/3-octave) with spectral matching to reference files.
Two usage modes: manual GEQ (sliders only) and matching EQ (LEARN target + reference files → auto-correction).
Linear-phase FIR filtering via frequency-sampling + IFFT, overlap-save convolution.

**Plugin name:** MatchGEQ
**Formats:** VST3 + AU
**Stack:** JUCE 8, CMake + Ninja, C++23
**Platforms:** macOS 12+, Windows 10+

---

## 1. Project Structure

```
graphic-eq/
├── CMakeLists.txt                  # top-level: FetchContent, add_subdirectory
├── cmake/
│   ├── config.cmake                # FetchContent: JUCE 8, GTest, spdlog
│   ├── ut.cmake                    # test helper macros
│   └── format.cmake                # clang-format integration
├── eq/
│   ├── eq_core/
│   │   ├── CMakeLists.txt
│   │   ├── include/eq_core/
│   │   │   ├── IEqModel.hpp        # interface: gains, callbacks, strength, bypass
│   │   │   ├── EqModel.hpp         # concrete implementation
│   │   │   ├── BandParameters.hpp  # constants: 31 bands, ±12dB, 0.5dB step
│   │   │   └── FrequencyTable.hpp  # ISO 1/3-octave frequency table
│   │   ├── src/
│   │   │   └── EqModel.cpp
│   │   └── test/
│   │       └── EqModelTest.cpp
│   ├── ir_engine/
│   │   ├── CMakeLists.txt
│   │   ├── include/ir_engine/
│   │   │   └── IrGenerator.hpp     # freq sampling → IFFT → symmetric IR
│   │   ├── src/
│   │   │   └── IrGenerator.cpp
│   │   └── test/
│   │       └── IrGeneratorTest.cpp
│   ├── convolver/
│   │   ├── CMakeLists.txt
│   │   ├── include/convolver/
│   │   │   └── Convolver.hpp       # juce::dsp::Convolution wrapper, double-buffering
│   │   ├── src/
│   │   │   └── Convolver.cpp
│   │   └── test/
│   │       └── ConvolverTest.cpp
│   ├── spectrum_analyzer/
│   │   ├── CMakeLists.txt
│   │   ├── include/spectrum_analyzer/
│   │   │   └── SpectrumAnalyzer.hpp  # offline FFT: Hann, overlap 50%, RMS per bin
│   │   ├── src/
│   │   │   └── SpectrumAnalyzer.cpp
│   │   └── test/
│   │       └── SpectrumAnalyzerTest.cpp
│   ├── matching_engine/
│   │   ├── CMakeLists.txt
│   │   ├── include/matching_engine/
│   │   │   ├── MatchingEngine.hpp    # orchestrates correction pipeline
│   │   │   ├── BarkSmoother.hpp      # 24 critical Bark bands smoothing
│   │   │   ├── PerceptualWeighting.hpp # Fletcher-Munson curves
│   │   │   └── CorrectionMapper.hpp  # soft-clip + map to 31 ISO bands
│   │   ├── src/
│   │   │   ├── MatchingEngine.cpp
│   │   │   ├── BarkSmoother.cpp
│   │   │   ├── PerceptualWeighting.cpp
│   │   │   └── CorrectionMapper.cpp
│   │   └── test/
│   │       ├── BarkSmootherTest.cpp
│   │       ├── PerceptualWeightingTest.cpp
│   │       ├── CorrectionMapperTest.cpp
│   │       └── MatchingEngineTest.cpp
│   ├── file_loader/
│   │   ├── CMakeLists.txt
│   │   ├── include/file_loader/
│   │   │   └── AudioFileLoader.hpp   # WAV/AIFF/FLAC, resample (reference files only)
│   │   ├── src/
│   │   │   └── AudioFileLoader.cpp
│   │   └── test/
│   │       └── AudioFileLoaderTest.cpp
│   ├── audio_capture/
│   │   ├── CMakeLists.txt
│   │   ├── include/audio_capture/
│   │   │   └── AudioCapture.hpp      # captures audio from processBlock (target)
│   │   ├── src/
│   │   │   └── AudioCapture.cpp
│   │   └── test/
│   │       └── AudioCaptureTest.cpp
│   └── gui/
│       ├── CMakeLists.txt
│       ├── include/gui/
│       │   └── MatchGEQEditor.hpp    # top-level UI component
│       └── src/
│           ├── MatchGEQEditor.cpp
│           ├── widgets/
│           │   ├── BandSlider.hpp
│           │   ├── BandSlider.cpp
│           │   ├── EqCurveDisplay.hpp
│           │   └── EqCurveDisplay.cpp
│           └── panels/
│               ├── EqPanel.hpp
│               ├── EqPanel.cpp
│               ├── MatchDrawer.hpp
│               ├── MatchDrawer.cpp
│               ├── ControlBar.hpp
│               └── ControlBar.cpp
├── plugin/
│   └── MatchGEQ/
│       ├── CMakeLists.txt
│       ├── PluginProcessor.hpp
│       ├── PluginProcessor.cpp
│       ├── PluginEditorWrapper.hpp   # thin JUCE adapter → gui::MatchGEQEditor
│       └── PluginEditorWrapper.cpp
├── .clang-format
└── REQUIREMENTS.md
```

### Library Dependencies

```
eq_core           → (standalone, no deps)
ir_engine         → eq_core, juce::juce_dsp (FFT)
convolver         → juce::juce_dsp (Convolution)
spectrum_analyzer → juce::juce_dsp (FFT)
matching_engine   → eq_core, spectrum_analyzer
file_loader       → juce::juce_audio_formats, juce::juce_dsp (LagrangeInterpolator)
audio_capture     → (standalone, pre-allocated buffer)
gui               → eq_core (IEqModel, IMatchingStatus, IMatchingController), juce::juce_gui_basics
plugin/MatchGEQ   → all of the above
```

---

## 2. Interfaces

### IEqModel (eq_core) — central interface for 31-band EQ state

```cpp
class IEqModel {
public:
    using BandCallback = std::function<void(int bandIndex, float gainDb)>;
    using AllBandsCallback = std::function<void(std::span<const float> gains)>;
    using StrengthCallback = std::function<void(float strength)>;
    using BypassCallback = std::function<void(bool bypassed)>;
    using SubscriberId = int;
    static constexpr SubscriberId NoSubscriber = -1;

    virtual ~IEqModel() = default;

    // Band gains (±12 dB, 0.5 dB step)
    virtual void setBandGain(int bandIndex, float gainDb,
                             SubscriberId excludeSubscriber = NoSubscriber) = 0;
    virtual float getBandGain(int bandIndex) const = 0;
    virtual void setAllBandGains(std::span<const float> gains,
                                 SubscriberId excludeSubscriber = NoSubscriber) = 0;

    // Strength (0.0–1.0), automatable in DAW
    virtual void setStrength(float strength) = 0;
    virtual float getStrength() const = 0;

    // Bypass
    virtual void setBypassed(bool bypassed) = 0;
    virtual bool isBypassed() const = 0;

    // Reset all bands to 0 dB
    virtual void resetAllBands() = 0;

    // Callback registration with echo suppression
    virtual SubscriberId registerBandChangedCallback(BandCallback cb) = 0;
    virtual SubscriberId registerAllBandsChangedCallback(AllBandsCallback cb) = 0;
    virtual SubscriberId registerStrengthChangedCallback(StrengthCallback cb) = 0;
    virtual SubscriberId registerBypassChangedCallback(BypassCallback cb) = 0;
};
```

### IMatchingStatus — matching workflow state (read-only for GUI)

```cpp
class IMatchingStatus {
public:
    enum class State { Idle, Learning, Captured, Analyzing, Ready, Error };
    using StatusCallback = std::function<void(State state)>;

    virtual ~IMatchingStatus() = default;
    virtual State getState() const = 0;
    virtual float getCapturedDurationSeconds() const = 0;
    virtual int getReferenceFileCount() const = 0;
    virtual void onStatusChanged(StatusCallback cb) = 0;
};
```

### IMatchingController — actions triggered by GUI

```cpp
class IMatchingController {
public:
    virtual ~IMatchingController() = default;

    // Reference files (path instead of juce::File to keep eq_core JUCE-free)
    virtual void addReferenceFile(const std::filesystem::path& file) = 0;
    virtual void clearReferenceFiles() = 0;

    // LEARN (target capture)
    virtual void toggleLearn() = 0;     // start or stop capture
    virtual void clearCapture() = 0;

    // Matching
    virtual void analyze() = 0;         // compute correction (async, fires status callback)
    virtual void applyCorrection() = 0; // set gains on EqModel
};
```

---

## 3. DSP — IR Generation

### Algorithm: Frequency Sampling + IFFT

1. **Input:** 31 gains [dB] + IR size N (2048/4096/8192) + sample rate
2. **Interpolate:** 31 ISO frequency/gain pairs → N/2+1 FFT bins
   - Log-frequency linear interpolation in dB between adjacent ISO bands
   - Below 20 Hz and above 20 kHz: 0 dB (unity)
3. **Build magnitude:** `H[k] = 10^(gain_dB[k] / 20)` for k = 0..N/2
4. **Phase = 0** (zero phase → symmetric time-domain IR → linear phase)
5. **IFFT:** `juce::dsp::FFT::performRealOnlyInverseTransform()`
6. **Circular shift** by N/2 to center the IR
7. **Window** IR tails with Hann to reduce ripple (always applied)
8. **Output:** `std::vector<float>` length N

### IrGenerator API

```cpp
class IrGenerator {
public:
    IrGenerator(int irSize, double sampleRate);
    std::vector<float> generate(std::span<const float, 31> gainsDb) const;
    void setIrSize(int newSize);
    void setSampleRate(double sr);
};
```

### Convolver — Double-buffered overlap-save

```cpp
class Convolver {
public:
    void prepare(double sampleRate, int samplesPerBlock);
    void process(juce::AudioBuffer<float>& buffer);
    void loadIr(std::vector<float>&& newIr);  // atomic swap, called from bg thread
    void reset();
};
```

**Double-buffering:** `loadIr()` prepares a new `juce::dsp::Convolution` on background thread.
Atomic pointer swap ensures `processBlock` always reads a consistent convolver — zero allocations
in the audio thread.

### IR Rebuild Flow

```
EqModel gain change → notify PluginProcessor callback
  → Background thread (std::async or juce::Thread):
    → IrGenerator::generate(currentGains)
    → Convolver::loadIr(std::move(newIr))
  → processBlock picks up new IR on next block
```

IR is only recomputed when gains actually change. No work on audio thread.

---

## 4. Audio Capture (Target via LEARN)

Target audio is captured live from the plugin's processBlock, not loaded from file.

### Workflow

```
Idle → [LEARN pressed] → Learning (capturing samples from processBlock)
     → [LEARN pressed again] → Captured (buffer ready for analysis)
     → [Analyze] → Ready (correction computed)
     → [Apply] → gains applied to EQ
```

### AudioCapture API

```cpp
class AudioCapture {
public:
    void prepare(double sampleRate, int maxDurationSeconds = 30);
    void startCapture();
    void stopCapture();
    bool isCapturing() const;

    // Called from processBlock — zero allocations, just memcpy
    void writeSamples(const float* data, int numSamples);

    // After stopCapture — returns captured buffer for offline analysis
    std::span<const float> getCapturedAudio() const;
    float getCapturedDurationSeconds() const;
    double getSampleRate() const;
};
```

### In processBlock

```cpp
void processBlock(AudioBuffer<float>& buffer, ...) {
    // Capture BEFORE EQ processing (capture original signal)
    if (audioCapture.isCapturing()) {
        // Sum to mono: (L + R) / 2
        audioCapture.writeSamples(monoMix, numSamples);
    }

    if (!bypassed) {
        convolver.process(buffer);
    }
}
```

Pre-allocated flat buffer (maxDuration × sampleRate floats) in `prepare()`.
Write position tracked atomically. No heap allocation in audio thread.

---

## 5. Spectrum Analysis & Matching

### SpectrumAnalyzer — Offline FFT

```cpp
struct SpectrumData {
    std::vector<float> magnitudeDb;  // dB per bin (N/2+1)
    double sampleRate;
    int fftSize;
};

class SpectrumAnalyzer {
public:
    SpectrumData analyze(std::span<const float> audioData, double sampleRate) const;
    static SpectrumData average(std::span<const SpectrumData> spectra);
};
```

- FFT size matches IR size (2048/4096/8192)
- Hann window, 50% overlap
- RMS averaging across all frames → one averaged spectrum

### MatchingEngine — 6-step perceptual correction

```cpp
class MatchingEngine {
public:
    struct Config {
        float maxCorrectionDb = 6.0f;  // soft-clip per band
        float strength = 1.0f;         // 0.0–1.0
    };

    std::array<float, 31> computeCorrection(
        const SpectrumData& reference,
        const SpectrumData& target,
        const Config& config) const;
};
```

**Pipeline:**

1. **Spectral difference:** `diff[k] = ref[k] − target[k]` per FFT bin [dB]
2. **Bark-band smoothing:** average diff within each of 24 critical Bark bands
3. **Fletcher-Munson weighting:** attenuate correction in sub-bass (<60 Hz, ×0.3–0.6)
   and air (>14 kHz, ×0.4–0.7); full correction in midrange
4. **Soft-clip:** `std::clamp(correction, -maxCorrectionDb, +maxCorrectionDb)`
5. **× Strength:** scale entire correction curve
6. **Map to 31 ISO bands:** average dB from FFT bins belonging to each 1/3-octave band

### Internal Classes

| Class | Responsibility |
|-------|---------------|
| `BarkSmoother` | Smooth dB curve by 24 Bark critical bands |
| `PerceptualWeighting` | Fletcher-Munson attenuation per frequency |
| `CorrectionMapper` | Soft-clip + map FFT bins → 31 ISO bands |
| `MatchingEngine` | Orchestrate the 6-step pipeline |

---

## 6. File Loader (Reference Only)

```cpp
class AudioFileLoader {
public:
    struct LoadedAudio {
        std::vector<float> samples;  // mono (L+R)/2
        double sampleRate;
    };

    LoadedAudio load(const juce::File& file, double targetSampleRate) const;
    static bool isSupported(const juce::File& file);
};
```

- Supports WAV, AIFF, FLAC via `juce::AudioFormatManager`
- Converts to mono: `(L + R) / 2`
- Resamples to session SR if needed via `juce::LagrangeInterpolator`
- Max 5 reference files; analyzed independently then averaged

---

## 7. GUI

### Layout

```
┌──────────────────────────────────────────────────────────────────┐
│  MatchGEQ           [Match ▼]  IR:[2048▾]  Str:──●── 75%  [Byp]│  ← ControlBar
├──────────────────────────────────────────────────────────────────┤
│  ┌─ EQ Curve Display (read-only juce::Path) ─────────────────┐  │
│  │          ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~         │  │
│  └────────────────────────────────────────────────────────────┘  │
│  ┌─ 31 Band Sliders ─────────────────────────────────────────┐  │
│  │ |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  |  ...  │  │
│  │ 20 25 31 40 50 63 80 100 125 160 200 ...        16k  20k  │  │
│  └────────────────────────────────────────────────────────────┘  │
│                                                       [Reset]   │
└──────────────────────────────────────────────────────────────────┘

After clicking [Match ▼] — drawer slides down:

┌──────────────────────────────────────────────────────────────────┐
│  ┌─ Match Drawer ─────────────────────────────────────────────┐  │
│  │  Reference: [Drop / Browse]  file1.wav, file2.wav    [×]   │  │
│  │  Target:    [LEARN ●]  12.3s captured                [×]   │  │
│  │  [Analyze]  [Apply]                                  [▲]   │  │
│  └────────────────────────────────────────────────────────────┘  │
│  ┌─ EQ Curve Display ────────────────────────────────────────┐  │
│  ...                                                            │
```

### Components

| Component | Role |
|-----------|------|
| `MatchGEQEditor` | Top-level, owns all panels, receives `IEqModel&` + `IMatchingStatus&` + `IMatchingController&` |
| `ControlBar` | Bypass toggle, Strength slider, IR size dropdown, Match drawer toggle |
| `EqCurveDisplay` | Read-only frequency response curve from 31 gains |
| `BandSlider` | Single band slider: freq label, ±12 dB range, 0.5 dB step |
| `EqPanel` | Container: 31 × BandSlider + EqCurveDisplay + Reset button |
| `MatchDrawer` | Slide-down panel: drag & drop for refs, LEARN button, Analyze/Apply |

### GUI ↔ Model Communication

Pattern from SynthController:
- GUI created with interface references: `MatchGEQEditor(IEqModel&, IMatchingStatus&, IMatchingController&)`
- Callbacks registered in constructor with `SafePointer` + `MessageManager::callAsync`
- Echo suppression: slider changes model with `excludeSubscriber`, callback skips that subscriber
- Editor destruction: SafePointer → null → callback becomes no-op
- **State lives in PluginProcessor; editor is ephemeral (destroyed on window close)**

### Drag & Drop

- `MatchDrawer` implements `juce::FileDragAndDropTarget`
- `isInterestedInFileDrag()` checks extensions (wav/aiff/flac)
- `filesDropped()` adds to reference list (max 5)
- Alternative: Browse button → `juce::FileChooser`
- Universal drag & drop (tested with multiple DAWs, not just Ableton)

---

## 8. Plugin Processor

### PluginProcessor Owns

- `EqModel` (concrete IEqModel)
- `IrGenerator`
- `Convolver`
- `AudioCapture`
- `AudioFileLoader`
- `SpectrumAnalyzer`
- `MatchingEngine`

### PluginEditorWrapper

Thin JUCE adapter (like SynthController):

```cpp
class PluginEditorWrapper : public juce::AudioProcessorEditor {
    gui::MatchGEQEditor editor;
public:
    PluginEditorWrapper(PluginProcessor& p)
        : AudioProcessorEditor(p)
        , editor(p.getEqModel(), p.getMatchingStatus(), p.getMatchingController()) {}
};
```

### Automatable Parameters

- **Strength** (0–100%): `juce::AudioParameterFloat`, automatable in DAW
- **Bypass**: `juce::AudioParameterBool`, automatable
- 31 band gains: exposed as parameters for state save/restore (DAW preset recall)

### IR Size

- Configurable: 2048, 4096, 8192 samples
- Changed via UI dropdown; triggers IR rebuild
- Stored in plugin state

---

## 9. CPU & Latency

- IR rebuilt only on gain change — background thread, never audio thread
- FFT analysis: offline only, never blocks audio
- Zero allocations in `processBlock` (pre-allocate in `prepareToPlay`)
- Full `prepareToPlay` handling: sampleRate/blockSize changes without artifacts
- AudioCapture: pre-allocated buffer, atomic write position
- Bypass: pass-through, ~0% CPU
- Active: < 5% single core @ 44.1 kHz / 512 samples
- Latency: depends on IR size (2048 = ~46ms, 4096 = ~93ms, 8192 = ~186ms @ 44.1 kHz)

---

## 10. Testing Strategy

### Unit Tests (GTest/GMock per library)

| Library | Tests |
|---------|-------|
| `eq_core` | Set/get gains, callbacks, echo suppression, reset, clamp ±12 dB, 0.5 dB quantization |
| `ir_engine` | Flat gains → flat IR, +6 dB @ 1 kHz → boost at correct bin, IR symmetry |
| `spectrum_analyzer` | Known signal (1 kHz sine) → peak at correct bin, RMS averaging correctness |
| `matching_engine` | BarkSmoother: known curve → smoothed. PerceptualWeighting: attenuation in sub/air. CorrectionMapper: soft-clip, strength. MatchingEngine: identical spectra → zero correction |
| `file_loader` | Load test WAV, verify sample count + SR. Resampling: 48k → 44.1k correctness |
| `audio_capture` | Start/stop, writeSamples, getCapturedAudio returns correct data, buffer overflow handling |
| `gui` | No automated tests — manual testing in DAW |

### Test Fixtures

- Audio test data generated programmatically (sine, white noise, silence) — no external files
- GTest fetched via FetchContent alongside JUCE

### End-to-End Verification

1. Build plugin → load in DAW (Ableton, Reaper)
2. Insert on audio track
3. Move sliders manually → verify sound changes
4. LEARN → play a few seconds → stop LEARN
5. Drop reference files → Analyze → Apply → verify correction on sliders
6. Bypass on/off → verify A/B comparison
7. Close/reopen plugin window → state preserved
8. Save/reload DAW project → state preserved

---

## 11. Out of Scope (v2 Backlog)

- Live audio analysis (realtime spectrum analyzer in UI)
- Mid/Side processing
- Interactive EQ curve (drag on curve)
- Preset export/import
- ONNX ML model as alternative to perceptual smoothing
- Target from file (v1 uses live capture only)
