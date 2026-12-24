#pragma once

#include "core/MusicLab.h"
#include "core/Scales.h"
#include "core/Sequencer.h"
#include "core/Score.h"
#include "core/TempleModel.h"
#include "core/TuningSystem.h"
#include "core/Types.h"
#include "dsp/MicResonator.h"
#include "dsp/PillarVoice.h"
#include "dsp/TakeRecorder.h"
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
    static constexpr int kSpectrumBins = 96;
    static constexpr float kSpectrumLowHz = 45.0f, kSpectrumHighHz = 9000.0f;
    std::array<float, kSpectrumBins> spectrumBins{}; // 0..1 over 66 dB, evenly spaced in pitch
    float scoreSeconds = 0.0f;
    bool scorePlaying = false;
    LabView lab{};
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
    void setVoiceResonance(bool on) { resonate_.store(on); }
    void setMicGain(float gain);
    void setMicToleranceCents(float cents);
    void setMicVoiceWetMix(float mix);

    // Synthetic vocal chant test (works with or without a physical mic)
    void setSyntheticVocal(bool enabled, float freqHz = 130.81f, bool sweepMode = false);

    // Temple & tuning controls
    bool loadTemplePreset(TemplePresetId preset);
    void setReferenceA4Hz(float a4Hz);
    float referenceA4Hz() const { return tuning_.referenceA4Hz; }
    void setTuning(const TuningChoice& choice);
    const TuningChoice& tuningChoice() const { return choice_; }
    // Sounding fundamental after the reference pitch and any scale are applied
    float pillarHz(const PillarSpec& p) const { return choice_.frequency(p.baseHzAt440); }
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
    AcousticsParams acousticsParams() const { return acousticsParams_; }
    const std::filesystem::path& dataDir() const { return dataDir_; }
    void loadScore(Score score, bool play);
    TakeRecorder& recorder() { return recorder_; }

    // Triggering & sequencing
    void strikePillarByIndex(int idx, float velocity = 0.85f, float delaySec = 0.0f);
    // A note from the player's hands. The loop recorder listens only to these.
    void playPillar(int idx, float velocity);
    void strikePillarById(int id, float velocity = 0.85f);
    void strikeAllPillars(float velocity = 0.70f);
    void silenceAll();

    void setSequenceMode(SequenceMode mode, float staggerSec = 0.10f);
    void startSequencer();
    void stopSequencer();
    // Ends a written score and notes still waiting. What already sounds rings out.
    void stopScore();
    SequenceMode sequenceMode() const { return sequenceMode_; }
    bool sequencerRunning() const { return sequencerRunning_; }

    // Music lab: readers, step grid, loop and drone
    void setLab(const LabSettings& settings);
    const LabSettings& lab() const { return labSettings_; }
    void toggleLoopRecord();
    void undoLoopLayer();
    void clearLoop();
    void setLoop(const std::vector<LoopNote>& notes);
    std::vector<LoopNote> loop() const;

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
            PlayIndex,
            SilenceAll,
            SetTuning,
            LoopRecord,
            LoopUndo,
            LoopClear,
            SetInstrumentAll,
            SetInstrumentOne,
            SetListener,
            SetVoiceParams,
            SetAcousticsParams,
            SetMicGain,
            SetMicTolerance,
            StartSeq,
            StopSeq,
            StopScore,
            SetSeqMode
        } type = Type::StrikeIndex;
        int iVal = 0;
        float fVal = 0.0f;
        ListenerPose pose{};
        VoiceParams vParams{};
        AcousticsParams aParams{};
        TuningChoice tuning{};
        float delaySec = 0.0f;
    };

    void pushCommand(const Command& cmd);
    void strikeNow(int index, float velocity);
    void drainCommands();
    void renderFramesInternal(const float* micIn, float* stereoOut, uint32_t frameCount);
    void takeLab();
    void tick();
    void renderDrone(float* out, int count);
    void applyTuning(const TuningChoice& choice);
    double now() const { return static_cast<double>(frame_) / sampleRate_; }

    std::filesystem::path dataDir_ = "data";
    uint32_t sampleRate_ = kDefaultSampleRate;

    TempleModel temple_;
    TuningSystem tuning_;
    Sequencer sequencer_;
    SequenceMode sequenceMode_ = SequenceMode::Manual;
    bool sequencerRunning_ = false;
    Score score_;
    TakeRecorder recorder_;
    size_t nextHit_ = 0;
    uint32_t scoreFrame_ = 0;
    bool scorePlaying_ = false;
    TempleAcoustics3D acoustics_;
    MicResonator micResonator_;
    MicResonanceResult micResult_;
    VerticalWaveField waveField_;

    std::vector<PillarVoice> voices_;
    std::vector<float> currentPillarFreqs_;
    VoiceParams voiceParams_{};
    AcousticsParams acousticsParams_{};
    ListenerPose listener_{}, listenerTarget_{};
    std::vector<uint32_t> propagationTail_;
    uint32_t moveRemaining_ = 0; // Ticks left in the listener's glide
    uint32_t voiceTail_ = 0;
    double sweepStart_ = 0.0;
    bool wasVocal_ = false;
    bool wasSweeping_ = false;

    // Music lab. The interface owns labSettings_, the audio thread owns lab_.
    TuningChoice choice_{};
    LabSettings labSettings_{};
    MusicLab lab_;
    std::mutex labMutex_;
    LabSettings labPending_{};
    std::vector<LoopNote> loopPending_;
    bool labDirty_ = false, loopDirty_ = false;
    std::array<MusicLab::Strike, MusicLab::kMaxStrikes> labStrikes_{};

    // Strikes and sympathetic answers that are still on their way
    struct Pending { uint64_t frame; int pillar; float amount; bool bloom; };
    static constexpr size_t kMaxPending = 4096;
    std::vector<Pending> pending_;

    std::array<PillarVoice, 4> drone_;
    double droneNext_ = 0.0;
    int droneString_ = 0;
    uint32_t droneTail_ = 0;
    float clickLevel_ = 0.0f, clickPhase_ = 0.0f, clickStep_ = 0.0f;

    float hallGain_ = 1.0f;

    // Peak limiter: transparent until the hall gets loud
    float limitEnv_ = 0.0f, limitGain_ = 1.0f;

    // Lock-free SPSC command ring buffer (UI -> Audio thread)
    static constexpr size_t kCmdRingSize = 1024;
    std::array<Command, kCmdRingSize> cmdRing_{};
    std::atomic<size_t> cmdHead_{0};
    std::atomic<size_t> cmdTail_{0};

    // State & telemetry
    static constexpr uint32_t kTick = 32; // Control rate, 1.5 kHz
    uint64_t frame_ = 0;
    std::atomic<bool> realtimeRunning_{false};
    std::atomic<bool> micEnabled_{false};
    std::atomic<bool> resonate_{true};
    std::atomic<float> micVoiceWetMix_{0.75f};
    std::atomic<bool> synthVocalEnabled_{false};
    std::atomic<float> synthVocalFreqHz_{130.81f};
    std::atomic<bool> synthVocalSweep_{false};
    std::atomic<int> selectedPillarIdx_{38}; // Default: Pillar #39 (first central dome pillar)

    mutable std::mutex telemetryMutex_;
    TelemetrySnapshot telemetry_;
    static constexpr size_t kFftSize = 4096;
    std::array<float, kFftSize> fftInput_{};
    size_t fftWritePos_ = 0;
    std::array<float, kFftSize> publishedFft_{};
    std::array<float, TelemetrySnapshot::kSpectrumBins> spectrum_{};
    std::array<float, kMaxPillars> pendingPulses_{}, publishedPulses_{};
    float waveClock_ = 0.0f;
    // Collected on the audio thread, handed over when the display is not reading
    std::array<WavefrontEvent, 256> newWaves_{};
    size_t newWaveCount_ = 0;
    std::vector<LoopNote> publishedLoop_;
    uint32_t publishedLoopVersion_ = 0;

    // Opaque miniaudio device handle
    struct MaDeviceImpl;
    std::unique_ptr<MaDeviceImpl> maDevice_;
};

} // namespace temple
