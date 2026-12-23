#pragma once

#include "core/Sequencer.h"
#include "core/TempleModel.h"
#include "core/TuningSystem.h"
#include "core/Types.h"
#include "dsp/MicResonator.h"
#include "dsp/PillarVoice.h"
#include "dsp/TempleAcoustics3D.h"
#include "dsp/VerticalWaveField.h"

#include <array>
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

namespace temple {

struct TelemetrySnapshot {
    double audioTimeSec = 0.0;
    float masterPeakL = 0.0f;
    float masterPeakR = 0.0f;
    ListenerPose listener{};
    float detectedMicHz = 0.0f;
    float micRms = 0.0f;
    bool micVoiced = false;
    std::vector<float> pillarEnvelopes;
    std::vector<float> pillarFreqsHz;
    std::vector<int> sympatheticallyExcitedPillars;
    std::vector<WavefrontEvent> activeWavefronts;
    std::array<float, 256> spectrumBins{};
};

class AudioEngine {
public:
    static constexpr uint32_t kDefaultSampleRate = 48000;

    AudioEngine();
    ~AudioEngine();

    bool initialize(TemplePresetId preset = TemplePresetId::Belur42,
                    const std::filesystem::path& dataDir = "data",
                    uint32_t sampleRate = kDefaultSampleRate);

    // Real-time WASAPI duplex audio (optional microphone capture)
    bool startRealtimeAudio(bool enableMic);
    void stopRealtimeAudio();
    bool isRealtimeRunning() const { return realtimeRunning_.load(); }
    bool isMicActive() const { return micEnabled_.load(); }
    void setMicEnabled(bool enabled);
    void setMicGain(float gain);
    void setMicToleranceCents(float cents);
    void setMicVoiceWetMix(float mix);

    // Synthetic vocal chant test (works with or without a physical mic)
    void setSyntheticVocal(bool enabled, float freqHz = 130.81f, bool sweepMode = false);

    // Temple & tuning controls
    bool loadTemplePreset(TemplePresetId preset);
    void setReferenceA4Hz(float a4Hz);
    float referenceA4Hz() const { return tuning_.referenceA4Hz; }
    const TuningSystem& tuning() const { return tuning_; }
    const TempleModel& temple() const { return temple_; }

    void setListenerPose(const ListenerPose& pose);
    void resetListenerToCenter4Pillars();
    ListenerPose listenerPose() const;

    // Instrument controls
    void setGlobalInstrument(InstrumentType type);
    void setPillarInstrument(int pillarId, InstrumentType type);
    void setVoiceParams(const VoiceParams& params);
    VoiceParams voiceParams() const { return voiceParams_; }
    void setAcousticsParams(const AcousticsParams& params);
    AcousticsParams acousticsParams() const { return acoustics_.params(); }

    // Triggering & sequencing
    void strikePillarByIndex(int idx, float velocity = 0.85f);
    void strikePillarById(int id, float velocity = 0.85f);
    void strikeAllPillars(float velocity = 0.70f);
    void silenceAll();

    void setSequenceMode(SequenceMode mode, float staggerSec = 0.10f);
    void startSequencer();
    void stopSequencer();
    SequenceMode sequenceMode() const { return sequencer_.mode(); }
    bool sequencerRunning() const { return sequencer_.isRunning(); }

    // Visual wave field (advanced on UI thread or during offline render)
    void setSelectedPillarIndex(int idx) { selectedPillarIdx_.store(idx); }
    int selectedPillarIndex() const { return selectedPillarIdx_.load(); }
    void updateVisualWaves(float dtSec);
    const VerticalWaveField& waveField() const { return waveField_; }
    TelemetrySnapshot snapshotTelemetry();

    // Deterministic offline rendering & acoustic analysis (used by tests & MCP server)
    void renderOffline(float durationSec,
                       std::vector<float>& outInterleavedStereo,
                       bool advanceVisualWaves = true);

    void renderImpulseResponse(const Vec3& sourcePos,
                               float durationSec,
                               std::vector<float>& outStereoIR,
                               AcousticMetrics& outMetrics);

    static AcousticMetrics analyzeAudioBuffer(const std::vector<float>& interleavedStereo,
                                              uint32_t sampleRate);

    // Internal callback entry point for miniaudio
    void processRealtimeBlock(const float* micIn, float* stereoOut, uint32_t frameCount);

private:
    struct Command {
        enum class Type {
            StrikeIndex,
            SilenceAll,
            SetFreqAll,
            SetInstrumentAll,
            SetInstrumentOne,
            SetListener,
            SetVoiceParams,
            SetAcousticsParams,
            StartSeq,
            StopSeq,
            SetSeqMode
        } type = Type::StrikeIndex;
        int iVal = 0;
        float fVal = 0.0f;
        ListenerPose pose{};
        VoiceParams vParams{};
        AcousticsParams aParams{};
    };

    void pushCommand(const Command& cmd);
    void drainCommands();
    void renderFramesInternal(const float* micIn, float* stereoOut, uint32_t frameCount);
    void recordWavefront(const Vec3& origin, float freqHz, float amp, int pillarId);

    std::filesystem::path dataDir_ = "data";
    uint32_t sampleRate_ = kDefaultSampleRate;

    TempleModel temple_;
    TuningSystem tuning_;
    Sequencer sequencer_;
    TempleAcoustics3D acoustics_;
    MicResonator micResonator_;
    MicResonanceResult micResult_;
    VerticalWaveField waveField_;

    std::vector<PillarVoice> voices_;
    std::vector<float> currentPillarFreqs_;
    VoiceParams voiceParams_{};
    ListenerPose listener_{};

    // Lock-free SPSC command ring buffer (UI -> Audio thread)
    static constexpr size_t kCmdRingSize = 256;
    std::array<Command, kCmdRingSize> cmdRing_{};
    std::atomic<size_t> cmdHead_{0};
    std::atomic<size_t> cmdTail_{0};

    // State & telemetry
    double audioTimeSec_ = 0.0;
    std::atomic<bool> realtimeRunning_{false};
    std::atomic<bool> micEnabled_{false};
    std::atomic<float> micVoiceWetMix_{0.75f};
    std::atomic<bool> synthVocalEnabled_{false};
    std::atomic<float> synthVocalFreqHz_{130.81f};
    std::atomic<bool> synthVocalSweep_{false};
    std::atomic<int> selectedPillarIdx_{38}; // Default: Pillar #39 (first central dome pillar)

    std::mutex telemetryMutex_;
    TelemetrySnapshot telemetry_;
    std::array<float, 512> fftInput_{};
    size_t fftWritePos_ = 0;

    // Opaque miniaudio device handle
    struct MaDeviceImpl;
    std::unique_ptr<MaDeviceImpl> maDevice_;
};

} // namespace temple
