#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "dsp/AudioEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>

namespace temple {

namespace {
constexpr float kPi = 3.14159265358979323846f;

// Simple in-place Radix-2 Cooley-Tukey FFT
void fftRadix2(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * kPi / static_cast<float>(len);
        std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                auto u = a[i + j];
                auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

void miniaudioDataCallback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
    auto* engine = static_cast<AudioEngine*>(pDevice->pUserData);
    if (!engine) return;
    engine->processRealtimeBlock(static_cast<const float*>(pInput),
                                 static_cast<float*>(pOutput),
                                 frameCount);
}
} // namespace

struct AudioEngine::MaDeviceImpl {
    ma_device device{};
    bool initialized = false;
};

AudioEngine::AudioEngine() : maDevice_(std::make_unique<MaDeviceImpl>()) {}

AudioEngine::~AudioEngine() {
    stopRealtimeAudio();
}

bool AudioEngine::initialize(TemplePresetId preset,
                             const std::filesystem::path& dataDir,
                             uint32_t sampleRate) {
    dataDir_ = TempleModel::resolveDataDir(dataDir);
    sampleRate_ = sampleRate;
    return loadTemplePreset(preset);
}

bool AudioEngine::loadTemplePreset(TemplePresetId preset) {
    bool wasRunning = realtimeRunning_.load();
    bool wasMic = micEnabled_.load();
    if (wasRunning) stopRealtimeAudio();

    if (!temple_.loadPreset(preset, dataDir_)) {
        return false;
    }

    listener_ = temple_.defaultListener();
    const auto& pillars = temple_.pillars();
    voices_.resize(pillars.size());
    currentPillarFreqs_.resize(pillars.size());

    for (size_t i = 0; i < pillars.size(); ++i) {
        voices_[i].configure(pillars[i], static_cast<float>(sampleRate_));
        float f = tuning_.scaleFreq(pillars[i].baseHzAt440);
        voices_[i].setFrequency(f);
        voices_[i].setParams(voiceParams_);
        currentPillarFreqs_[i] = f;
    }

    // Reserve +1 source slot for the live singer/listener voice
    acoustics_.configure(temple_.room(), pillars.size() + 1, static_cast<float>(sampleRate_));
    micResonator_.configure(static_cast<float>(sampleRate_), pillars.size());
    waveField_.resize(pillars.size());
    sequencer_.stop();
    audioTimeSec_ = 0.0;

    // Default selected pillar: first Ring 4 central pillar (e.g. Pillar #39 in Belur)
    int defaultSel = 0;
    for (size_t i = 0; i < pillars.size(); ++i) {
        if (pillars[i].ring == 4) {
            defaultSel = static_cast<int>(i);
            break;
        }
    }
    selectedPillarIdx_.store(defaultSel);

    {
        std::lock_guard<std::mutex> lock(telemetryMutex_);
        telemetry_.listener = listener_;
        telemetry_.pillarEnvelopes.assign(pillars.size(), 0.0f);
        telemetry_.pillarFreqsHz = currentPillarFreqs_;
        telemetry_.activeWavefronts.clear();
        telemetry_.sympatheticallyExcitedPillars.clear();
    }

    if (wasRunning) startRealtimeAudio(wasMic);
    return true;
}

bool AudioEngine::startRealtimeAudio(bool enableMic) {
    stopRealtimeAudio();

    ma_device_config cfg = ma_device_config_init(enableMic ? ma_device_type_duplex : ma_device_type_playback);
    cfg.sampleRate = sampleRate_;
    cfg.periodSizeInFrames = 256;
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    if (enableMic) {
        cfg.capture.format = ma_format_f32;
        cfg.capture.channels = 1;
    }
    cfg.dataCallback = miniaudioDataCallback;
    cfg.pUserData = this;

    if (ma_device_init(nullptr, &cfg, &maDevice_->device) != MA_SUCCESS) {
        if (enableMic) {
            // Graceful fallback to playback-only if no microphone is attached
            return startRealtimeAudio(false);
        }
        return false;
    }
    maDevice_->initialized = true;
    if (ma_device_start(&maDevice_->device) != MA_SUCCESS) {
        ma_device_uninit(&maDevice_->device);
        maDevice_->initialized = false;
        return false;
    }

    micEnabled_.store(enableMic);
    realtimeRunning_.store(true);
    return true;
}

void AudioEngine::stopRealtimeAudio() {
    realtimeRunning_.store(false);
    if (maDevice_ && maDevice_->initialized) {
        ma_device_uninit(&maDevice_->device);
        maDevice_->initialized = false;
    }
}

void AudioEngine::setMicEnabled(bool enabled) {
    if (enabled == micEnabled_.load() && realtimeRunning_.load()) return;
    if (realtimeRunning_.load()) {
        startRealtimeAudio(enabled);
    } else {
        micEnabled_.store(enabled);
    }
}

void AudioEngine::setMicGain(float gain) {
    micResonator_.setGain(std::clamp(gain, 0.0f, 8.0f));
}

void AudioEngine::setMicToleranceCents(float cents) {
    micResonator_.setToleranceCents(std::clamp(cents, 5.0f, 100.0f));
}

void AudioEngine::setMicVoiceWetMix(float mix) {
    micVoiceWetMix_.store(std::clamp(mix, 0.0f, 1.0f));
}

void AudioEngine::setSyntheticVocal(bool enabled, float freqHz, bool sweepMode) {
    synthVocalFreqHz_.store(std::clamp(freqHz, 60.0f, 1000.0f));
    synthVocalSweep_.store(sweepMode);
    synthVocalEnabled_.store(enabled);
}

void AudioEngine::pushCommand(const Command& cmd) {
    if (!realtimeRunning_.load()) {
        // Apply immediately when running offline/headless
        cmdRing_[0] = cmd;
        cmdHead_.store(1);
        cmdTail_.store(0);
        drainCommands();
        return;
    }
    size_t head = cmdHead_.load(std::memory_order_relaxed);
    size_t next = (head + 1) % kCmdRingSize;
    if (next == cmdTail_.load(std::memory_order_acquire)) return; // Queue full
    cmdRing_[head] = cmd;
    cmdHead_.store(next, std::memory_order_release);
}

void AudioEngine::drainCommands() {
    while (cmdTail_.load(std::memory_order_acquire) != cmdHead_.load(std::memory_order_relaxed)) {
        size_t tail = cmdTail_.load(std::memory_order_relaxed);
        const Command& cmd = cmdRing_[tail];
        switch (cmd.type) {
            case Command::Type::StrikeIndex:
                if (cmd.iVal >= 0 && cmd.iVal < static_cast<int>(voices_.size())) {
                    voices_[cmd.iVal].strike(cmd.fVal);
                    waveField_.triggerPulse(cmd.iVal, cmd.fVal);
                    const auto& p = temple_.pillars()[cmd.iVal];
                    recordWavefront(p.position, currentPillarFreqs_[cmd.iVal], cmd.fVal, p.id);
                }
                break;
            case Command::Type::SilenceAll:
                for (auto& v : voices_) v.silence();
                acoustics_.reset();
                break;
            case Command::Type::SetFreqAll: {
                tuning_.referenceA4Hz = cmd.fVal;
                const auto& pillars = temple_.pillars();
                for (size_t i = 0; i < voices_.size(); ++i) {
                    float f = tuning_.scaleFreq(pillars[i].baseHzAt440);
                    voices_[i].setFrequency(f);
                    currentPillarFreqs_[i] = f;
                }
                break;
            }
            case Command::Type::SetInstrumentAll:
                for (size_t i = 0; i < voices_.size(); ++i) {
                    auto t = static_cast<InstrumentType>(cmd.iVal);
                    voices_[i].setInstrument(t);
                    temple_.pillarsMut()[i].instrument = t;
                }
                break;
            case Command::Type::SetInstrumentOne: {
                int idx = temple_.findPillarIndexById(cmd.iVal);
                if (idx >= 0 && idx < static_cast<int>(voices_.size())) {
                    auto t = static_cast<InstrumentType>(static_cast<int>(cmd.fVal));
                    voices_[idx].setInstrument(t);
                    temple_.pillarsMut()[idx].instrument = t;
                }
                break;
            }
            case Command::Type::SetListener:
                listener_ = cmd.pose;
                break;
            case Command::Type::SetVoiceParams:
                voiceParams_ = cmd.vParams;
                for (auto& v : voices_) {
                    v.setParams(voiceParams_);
                    v.setFrequency(v.currentFrequency()); // refresh modal ratios
                }
                break;
            case Command::Type::SetAcousticsParams:
                acoustics_.setParams(cmd.aParams);
                break;
            case Command::Type::SetSeqMode:
                sequencer_.setMode(static_cast<SequenceMode>(cmd.iVal), temple_, cmd.fVal);
                break;
            case Command::Type::StartSeq:
                sequencer_.start(audioTimeSec_);
                break;
            case Command::Type::StopSeq:
                sequencer_.stop();
                break;
        }
        cmdTail_.store((tail + 1) % kCmdRingSize, std::memory_order_release);
    }
}

void AudioEngine::setReferenceA4Hz(float a4Hz) {
    Command c;
    c.type = Command::Type::SetFreqAll;
    c.fVal = std::clamp(a4Hz, 380.0f, 480.0f);
    pushCommand(c);
}

void AudioEngine::setListenerPose(const ListenerPose& pose) {
    Command c;
    c.type = Command::Type::SetListener;
    c.pose = pose;
    pushCommand(c);
}

void AudioEngine::resetListenerToCenter4Pillars() {
    setListenerPose(temple_.defaultListener());
}

ListenerPose AudioEngine::listenerPose() const {
    return listener_;
}

void AudioEngine::setGlobalInstrument(InstrumentType type) {
    Command c;
    c.type = Command::Type::SetInstrumentAll;
    c.iVal = static_cast<int>(type);
    pushCommand(c);
}

void AudioEngine::setPillarInstrument(int pillarId, InstrumentType type) {
    Command c;
    c.type = Command::Type::SetInstrumentOne;
    c.iVal = pillarId;
    c.fVal = static_cast<float>(static_cast<int>(type));
    pushCommand(c);
}

void AudioEngine::setVoiceParams(const VoiceParams& params) {
    Command c;
    c.type = Command::Type::SetVoiceParams;
    c.vParams = params;
    pushCommand(c);
}

void AudioEngine::setAcousticsParams(const AcousticsParams& params) {
    Command c;
    c.type = Command::Type::SetAcousticsParams;
    c.aParams = params;
    pushCommand(c);
}

void AudioEngine::strikePillarByIndex(int idx, float velocity) {
    Command c;
    c.type = Command::Type::StrikeIndex;
    c.iVal = idx;
    c.fVal = velocity;
    pushCommand(c);
}

void AudioEngine::strikePillarById(int id, float velocity) {
    int idx = temple_.findPillarIndexById(id);
    if (idx >= 0) strikePillarByIndex(idx, velocity);
}

void AudioEngine::strikeAllPillars(float velocity) {
    for (size_t i = 0; i < temple_.pillars().size(); ++i) {
        strikePillarByIndex(static_cast<int>(i), velocity);
    }
}

void AudioEngine::silenceAll() {
    Command c;
    c.type = Command::Type::SilenceAll;
    pushCommand(c);
}

void AudioEngine::setSequenceMode(SequenceMode mode, float staggerSec) {
    Command c;
    c.type = Command::Type::SetSeqMode;
    c.iVal = static_cast<int>(mode);
    c.fVal = staggerSec;
    pushCommand(c);
}

void AudioEngine::startSequencer() {
    Command c;
    c.type = Command::Type::StartSeq;
    pushCommand(c);
}

void AudioEngine::stopSequencer() {
    Command c;
    c.type = Command::Type::StopSeq;
    pushCommand(c);
}

void AudioEngine::recordWavefront(const Vec3& origin, float freqHz, float amp, int pillarId) {
    // Try-lock only (never block real-time audio thread)
    std::unique_lock<std::mutex> lock(telemetryMutex_, std::try_to_lock);
    if (!lock.owns_lock()) return;
    telemetry_.activeWavefronts.push_back({origin, audioTimeSec_, freqHz, amp, pillarId});
    if (telemetry_.activeWavefronts.size() > 64) {
        telemetry_.activeWavefronts.erase(telemetry_.activeWavefronts.begin());
    }
}

void AudioEngine::processRealtimeBlock(const float* micIn, float* stereoOut, uint32_t frameCount) {
    renderFramesInternal(micIn, stereoOut, frameCount);
}

void AudioEngine::renderFramesInternal(const float* micIn, float* stereoOut, uint32_t frameCount) {
    drainCommands();

    const auto& pillars = temple_.pillars();
    const size_t numPillars = voices_.size();
    const double dtFrame = 1.0 / static_cast<double>(sampleRate_);
    const bool useSynthVocal = synthVocalEnabled_.load(std::memory_order_relaxed);
    const float synthBaseHz = synthVocalFreqHz_.load(std::memory_order_relaxed);
    const bool synthSweep = synthVocalSweep_.load(std::memory_order_relaxed);
    const float voiceWet = micVoiceWetMix_.load(std::memory_order_relaxed);

    float peakL = 0.0f;
    float peakR = 0.0f;

    for (uint32_t n = 0; n < frameCount; ++n) {
        // Advance sequencer at sample-accurate clock
        if (sequencer_.isRunning()) {
            sequencer_.update(
                audioTimeSec_,
                temple_,
                [this, &pillars](int idx, float vel) {
                    if (idx >= 0 && idx < static_cast<int>(voices_.size())) {
                        voices_[idx].strike(vel);
                        waveField_.triggerPulse(idx, vel);
                        recordWavefront(pillars[idx].position, currentPillarFreqs_[idx], vel, pillars[idx].id);
                    }
                },
                [this](const Vec3& newPos) {
                    listener_.pos = newPos;
                });
        }

        // 1. Live Microphone or Synthetic Vocal Chant input
        float vocalSample = 0.0f;
        if (micIn && micEnabled_.load(std::memory_order_relaxed)) {
            vocalSample += micIn[n];
        }
        if (useSynthVocal) {
            float f = synthBaseHz;
            if (synthSweep) {
                // Slow 10s glissando across Belur pillar range (70 Hz .. 230 Hz)
                float phase = static_cast<float>(std::fmod(audioTimeSec_, 10.0) / 10.0);
                f = 70.0f + phase * 160.0f;
            }
            vocalSample += micResonator_.generateSyntheticVocalSample(f);
        }

        if (std::abs(vocalSample) > 1e-6f || micEnabled_.load(std::memory_order_relaxed)) {
            micResonator_.pushSample(vocalSample, currentPillarFreqs_, micResult_);
            if (micResult_.voiced) {
                for (int idx : micResult_.excitedPillarIndices) {
                    if (idx >= 0 && idx < static_cast<int>(voices_.size())) {
                        voices_[idx].exciteSympathetic(micResult_.pillarExcitationEnergy[idx],
                                                       micResult_.detectedHz);
                    }
                }
            }
        }

        // 2. Sum all active 3D pillars into binaural direct + early reflections + reverb send
        float dirL = 0.0f, dirR = 0.0f;
        float sendL = 0.0f, sendR = 0.0f;

        for (size_t i = 0; i < numPillars; ++i) {
            float s = voices_[i].processSample();
            if (std::abs(s) > 1e-7f || voices_[i].isActive()) {
                acoustics_.feedSourceSample(i, s, pillars[i].position, listener_,
                                            dirL, dirR, sendL, sendR);
            }
        }

        // 3. Inject singer's voice into 3D temple acoustics from listener's chosen location
        if (std::abs(vocalSample) > 1e-6f) {
            Vec3 mouthPos{listener_.pos.x + 0.25f * std::cos(listener_.yawRad),
                          listener_.pos.y - 0.1f,
                          listener_.pos.z + 0.25f * std::sin(listener_.yawRad)};
            float vDirL = 0.0f, vDirR = 0.0f, vSendL = 0.0f, vSendR = 0.0f;
            acoustics_.feedSourceSample(numPillars, vocalSample, mouthPos, listener_,
                                        vDirL, vDirR, vSendL, vSendR);
            dirL += vocalSample * (1.0f - voiceWet) * 0.45f + vDirL * voiceWet;
            dirR += vocalSample * (1.0f - voiceWet) * 0.45f + vDirR * voiceWet;
            sendL += vSendL * voiceWet * 1.25f;
            sendR += vSendR * voiceWet * 1.25f;
        }

        // 4. Late 3D stone FDN reverb (+ Bragg chirp / Helmholtz dampers)
        float wetL = 0.0f, wetR = 0.0f;
        acoustics_.processLateField(sendL, sendR, wetL, wetR);

        // Soft mastering limiter (tanh) to prevent digital clipping when all 42 pillars ring together
        float outL = std::tanh((dirL + wetL) * 0.72f);
        float outR = std::tanh((dirR + wetR) * 0.72f);

        stereoOut[n * 2] = outL;
        stereoOut[n * 2 + 1] = outR;

        peakL = std::max(peakL, std::abs(outL));
        peakR = std::max(peakR, std::abs(outR));

        fftInput_[fftWritePos_] = 0.5f * (outL + outR);
        fftWritePos_ = (fftWritePos_ + 1) % fftInput_.size();

        audioTimeSec_ += dtFrame;
    }

    // Publish non-blocking telemetry snapshot for 60 FPS UI / renderer
    std::unique_lock<std::mutex> lock(telemetryMutex_, std::try_to_lock);
    if (lock.owns_lock()) {
        telemetry_.audioTimeSec = audioTimeSec_;
        telemetry_.masterPeakL = peakL;
        telemetry_.masterPeakR = peakR;
        telemetry_.listener = listener_;
        telemetry_.detectedMicHz = micResult_.detectedHz;
        telemetry_.micRms = micResult_.rmsLevel;
        telemetry_.micVoiced = micResult_.voiced;
        telemetry_.sympatheticallyExcitedPillars = micResult_.excitedPillarIndices;
        telemetry_.pillarFreqsHz = currentPillarFreqs_;
        if (telemetry_.pillarEnvelopes.size() != numPillars) {
            telemetry_.pillarEnvelopes.resize(numPillars, 0.0f);
        }
        for (size_t i = 0; i < numPillars; ++i) {
            telemetry_.pillarEnvelopes[i] = voices_[i].envelopeLevel();
        }
        // Expire old visual wavefronts (> 3.5 s)
        auto& wf = telemetry_.activeWavefronts;
        wf.erase(std::remove_if(wf.begin(), wf.end(),
                                [this](const WavefrontEvent& e) {
                                    return (audioTimeSec_ - e.startTimeSec) > 3.5;
                                }),
                 wf.end());
    }
}

void AudioEngine::updateVisualWaves(float dtSec) {
    std::vector<float> envs;
    std::vector<float> freqs;
    {
        std::lock_guard<std::mutex> lock(telemetryMutex_);
        envs = telemetry_.pillarEnvelopes;
        freqs = telemetry_.pillarFreqsHz;
    }
    waveField_.step(std::clamp(dtSec, 0.001f, 0.05f), envs, freqs, selectedPillarIdx_.load());
}

TelemetrySnapshot AudioEngine::snapshotTelemetry() {
    std::lock_guard<std::mutex> lock(telemetryMutex_);
    // Compute lightweight 512-point FFT magnitude spectrum for UI meter
    std::vector<std::complex<float>> buf(fftInput_.size());
    for (size_t i = 0; i < fftInput_.size(); ++i) {
        float w = 0.5f * (1.0f - std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(fftInput_.size() - 1)));
        buf[i] = std::complex<float>(fftInput_[(fftWritePos_ + i) % fftInput_.size()] * w, 0.0f);
    }
    fftRadix2(buf);
    for (size_t i = 0; i < telemetry_.spectrumBins.size(); ++i) {
        float mag = std::abs(buf[i]) / static_cast<float>(fftInput_.size() / 2);
        telemetry_.spectrumBins[i] = 0.7f * telemetry_.spectrumBins[i] + 0.3f * mag;
    }
    return telemetry_;
}

void AudioEngine::renderOffline(float durationSec,
                                std::vector<float>& outInterleavedStereo,
                                bool advanceVisualWaves) {
    const uint32_t totalFrames = static_cast<uint32_t>(std::max(0.05f, durationSec) * static_cast<float>(sampleRate_));
    outInterleavedStereo.assign(static_cast<size_t>(totalFrames) * 2, 0.0f);

    constexpr uint32_t kBlock = 512;
    uint32_t rendered = 0;
    while (rendered < totalFrames) {
        uint32_t n = std::min(kBlock, totalFrames - rendered);
        renderFramesInternal(nullptr, outInterleavedStereo.data() + static_cast<size_t>(rendered) * 2, n);
        if (advanceVisualWaves) {
            updateVisualWaves(static_cast<float>(n) / static_cast<float>(sampleRate_));
        }
        rendered += n;
    }
}

void AudioEngine::renderImpulseResponse(const Vec3& sourcePos,
                                        float durationSec,
                                        std::vector<float>& outStereoIR,
                                        AcousticMetrics& outMetrics) {
    acoustics_.reset();
    const uint32_t totalFrames = static_cast<uint32_t>(std::max(0.5f, durationSec) * static_cast<float>(sampleRate_));
    outStereoIR.assign(static_cast<size_t>(totalFrames) * 2, 0.0f);

    for (uint32_t n = 0; n < totalFrames; ++n) {
        float impulse = (n == 0) ? 1.0f : 0.0f;
        float dirL = 0.0f, dirR = 0.0f, sendL = 0.0f, sendR = 0.0f;
        acoustics_.feedSourceSample(0, impulse, sourcePos, listener_, dirL, dirR, sendL, sendR);
        float wetL = 0.0f, wetR = 0.0f;
        acoustics_.processLateField(sendL, sendR, wetL, wetR);
        outStereoIR[n * 2] = std::clamp(dirL + wetL, -1.0f, 1.0f);
        outStereoIR[n * 2 + 1] = std::clamp(dirR + wetR, -1.0f, 1.0f);
    }

    outMetrics = analyzeAudioBuffer(outStereoIR, sampleRate_);

    // Schroeder backward integration for RT60, EDT, and C80 clarity
    std::vector<double> energy(totalFrames, 0.0);
    double totalE = 0.0;
    for (uint32_t n = 0; n < totalFrames; ++n) {
        double m = 0.5 * (outStereoIR[n * 2] + outStereoIR[n * 2 + 1]);
        energy[n] = m * m;
        totalE += energy[n];
    }
    if (totalE > 1e-12) {
        // C80 = 10 log10(E[0..80ms] / E[80ms..end])
        uint32_t idx80 = std::min(totalFrames, static_cast<uint32_t>(0.080 * sampleRate_));
        double eEarly = 0.0, eLate = 0.0;
        for (uint32_t n = 0; n < idx80; ++n) eEarly += energy[n];
        for (uint32_t n = idx80; n < totalFrames; ++n) eLate += energy[n];
        outMetrics.clarityC80Db = static_cast<float>(10.0 * std::log10((eEarly + 1e-12) / (eLate + 1e-12)));

        // Schroeder decay curve
        std::vector<double> schroederDb(totalFrames, -120.0);
        double cum = 0.0;
        for (int n = static_cast<int>(totalFrames) - 1; n >= 0; --n) {
            cum += energy[n];
            schroederDb[n] = 10.0 * std::log10(std::max(cum / totalE, 1e-12));
        }

        auto findTimeAtDb = [&](double targetDb) -> float {
            for (uint32_t n = 0; n < totalFrames; ++n) {
                if (schroederDb[n] <= targetDb) {
                    return static_cast<float>(n) / static_cast<float>(sampleRate_);
                }
            }
            return durationSec;
        };
        float t0 = findTimeAtDb(-0.5);
        float t5 = findTimeAtDb(-5.0);
        float t10 = findTimeAtDb(-10.0);
        float t25 = findTimeAtDb(-25.0);
        outMetrics.edtSeconds = std::max(0.05f, (t10 - t0) * 6.0f);
        outMetrics.estimatedRT60 = std::max(0.05f, (t25 - t5) * 3.0f); // T20 extrapolation
    }
}

AcousticMetrics AudioEngine::analyzeAudioBuffer(const std::vector<float>& interleavedStereo,
                                                uint32_t sampleRate) {
    AcousticMetrics m;
    const size_t frames = interleavedStereo.size() / 2;
    if (frames == 0) return m;

    double peak = 0.0;
    double sumSq = 0.0;
    for (size_t i = 0; i < interleavedStereo.size(); ++i) {
        double a = std::abs(interleavedStereo[i]);
        peak = std::max(peak, a);
        sumSq += a * a;
    }
    double rms = std::sqrt(sumSq / static_cast<double>(interleavedStereo.size()));
    m.peakDbfs = static_cast<float>(20.0 * std::log10(std::max(peak, 1e-6)));
    m.rmsDbfs = static_cast<float>(20.0 * std::log10(std::max(rms, 1e-6)));

    // 4096-point FFT over the active portion of the buffer for dominant spectral peaks & centroid
    constexpr size_t kFftN = 4096;
    std::vector<std::complex<float>> fft(kFftN, {0.0f, 0.0f});
    size_t startFrame = (frames > kFftN * 2) ? (frames / 4) : 0;
    size_t copyN = std::min(kFftN, frames - startFrame);
    for (size_t i = 0; i < copyN; ++i) {
        float mono = 0.5f * (interleavedStereo[(startFrame + i) * 2] +
                             interleavedStereo[(startFrame + i) * 2 + 1]);
        float win = 0.5f * (1.0f - std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(kFftN - 1)));
        fft[i] = {mono * win, 0.0f};
    }
    fftRadix2(fft);

    double weightedFreq = 0.0;
    double totalMag = 0.0;
    std::vector<std::pair<float, float>> bins;
    bins.reserve(kFftN / 2);
    for (size_t k = 2; k < kFftN / 2; ++k) {
        float freq = static_cast<float>(k) * static_cast<float>(sampleRate) / static_cast<float>(kFftN);
        float mag = std::abs(fft[k]) / static_cast<float>(kFftN / 2);
        weightedFreq += static_cast<double>(freq) * static_cast<double>(mag);
        totalMag += static_cast<double>(mag);
        if (k > 2 && k + 1 < kFftN / 2) {
            float prevMag = std::abs(fft[k - 1]) / static_cast<float>(kFftN / 2);
            float nextMag = std::abs(fft[k + 1]) / static_cast<float>(kFftN / 2);
            if (mag > prevMag && mag > nextMag && mag > 1e-4f) {
                float db = 20.0f * std::log10(mag);
                bins.push_back({freq, db});
            }
        }
    }
    if (totalMag > 1e-9) {
        m.spectralCentroidHz = static_cast<float>(weightedFreq / totalMag);
    }
    std::sort(bins.begin(), bins.end(), [](const auto& a, const auto& b) {
        return a.second > b.second;
    });
    if (bins.size() > 8) bins.resize(8);
    m.dominantPeaksHzDb = std::move(bins);
    return m;
}

} // namespace temple
