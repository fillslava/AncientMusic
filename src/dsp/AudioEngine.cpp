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

    TempleModel model;
    if (!model.loadPreset(preset, dataDir_)) {
        if (wasRunning) startRealtimeAudio(wasMic);
        return false;
    }

    temple_ = std::move(model);
    listenerTarget_ = listener_ = temple_.defaultListener();
    moveRemaining_ = 0;
    score_ = {};
    scorePlaying_ = sequencerRunning_ = wasVocal_ = wasSweeping_ = false;
    sequenceMode_ = SequenceMode::Manual;
    sequencer_.setMode(sequenceMode_, temple_);
    scoreFrame_ = voiceTail_ = 0;
    micResult_ = {};
    micResult_.excitedPillarIndices.reserve(temple_.pillars().size());
    micResult_.pillarExcitationEnergy.resize(temple_.pillars().size());
    pendingPulses_.fill(0);
    fftInput_.fill(0);
    publishedFft_.fill(0);
    const auto& pillars = temple_.pillars();
    propagationTail_.assign(pillars.size(), 0);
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
    acousticsParams_ = acoustics_.params();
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
        telemetry_ = {};
        telemetry_.activeWavefronts.reserve(65);
        telemetry_.sympatheticallyExcitedPillars.reserve(pillars.size());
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
        if (enableMic) return startRealtimeAudio(false);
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
    drainCommands();
    micEnabled_.store(false);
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
    pushCommand({Command::Type::SetMicGain, 0, std::clamp(gain, 0.0f, 8.0f)});
}

void AudioEngine::setMicToleranceCents(float cents) {
    pushCommand({Command::Type::SetMicTolerance, 0, std::clamp(cents, 5.0f, 100.0f)});
}

void AudioEngine::setMicVoiceWetMix(float mix) {
    micVoiceWetMix_.store(std::clamp(mix, 0.0f, 1.0f));
}

void AudioEngine::setSyntheticVocal(bool enabled, float freqHz, bool sweepMode) {
    synthVocalFreqHz_.store(std::clamp(freqHz, 60.0f, 1000.0f));
    synthVocalSweep_.store(sweepMode);
    synthVocalEnabled_.store(enabled);
}

void AudioEngine::loadScore(Score score, bool play) {
    // Replace vectors only with the callback stopped. No file parsing or score
    // allocations occur on the audio thread.
    const bool running = isRealtimeRunning(), mic = isMicActive();
    if (running) stopRealtimeAudio();
    silenceAll();
    setSyntheticVocal(false);
    setReferenceA4Hz(score.referenceA4Hz);
    VoiceParams vp;
    vp.stoneMorph = score.stoneMorph;
    vp.decayScale = score.decayScale;
    vp.fluteOctaveShift = score.fluteOctaveShift;
    setVoiceParams(vp);
    auto ap = acousticsParams();
    ap.reverbWet = score.wet;
    ap.rt60Scale = score.rt60Scale;
    setAcousticsParams(ap);
    for (auto [id, voice] : score.instruments) setPillarInstrument(id, voice);
    score_ = std::move(score);
    nextHit_ = scoreFrame_ = 0;
    scorePlaying_ = play;
    if (running) startRealtimeAudio(mic);
}

void AudioEngine::strikeNow(int index, float velocity) {
    if (index < 0 || index >= static_cast<int>(voices_.size())) return;
    voices_[index].strike(velocity);
    const auto& p = temple_.pillars()[index];
    recordWavefront(p.position, currentPillarFreqs_[index], velocity, p.id);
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
    while (cmdTail_.load(std::memory_order_relaxed) != cmdHead_.load(std::memory_order_acquire)) {
        size_t tail = cmdTail_.load(std::memory_order_relaxed);
        const Command& cmd = cmdRing_[tail];
        switch (cmd.type) {
            case Command::Type::StrikeIndex:
                strikeNow(cmd.iVal, cmd.fVal);
                break;
            case Command::Type::SilenceAll:
                for (auto& v : voices_) v.silence();
                acoustics_.reset();
                micResonator_.reset();
                micResult_.voiced = false;
                micResult_.detectedHz = micResult_.rmsLevel = 0;
                micResult_.excitedPillarIndices.clear();
                wasVocal_ = wasSweeping_ = scorePlaying_ = false;
                voiceTail_ = 0;
                std::fill(propagationTail_.begin(), propagationTail_.end(), 0);
                sequencer_.stop();
                break;
            case Command::Type::SetFreqAll: {
                TuningSystem tuning{cmd.fVal};
                const auto& pillars = temple_.pillars();
                for (size_t i = 0; i < voices_.size(); ++i) {
                    float f = tuning.scaleFreq(pillars[i].baseHzAt440);
                    voices_[i].setFrequency(f);
                    currentPillarFreqs_[i] = f;
                }
                break;
            }
            case Command::Type::SetInstrumentAll:
                for (size_t i = 0; i < voices_.size(); ++i) {
                    auto t = static_cast<InstrumentType>(cmd.iVal);
                    voices_[i].setInstrument(t);
                }
                break;
            case Command::Type::SetInstrumentOne: {
                int idx = temple_.findPillarIndexById(cmd.iVal);
                if (idx >= 0 && idx < static_cast<int>(voices_.size())) {
                    auto t = static_cast<InstrumentType>(static_cast<int>(cmd.fVal));
                    voices_[idx].setInstrument(t);
                }
                break;
            }
            case Command::Type::SetListener:
                listenerTarget_ = cmd.pose;
                moveRemaining_ = isRealtimeRunning() ? sampleRate_ / 45 : 0;
                if (!moveRemaining_) listener_ = listenerTarget_;
                break;
            case Command::Type::SetVoiceParams:
                for (auto& v : voices_) v.setParams(cmd.vParams);
                break;
            case Command::Type::SetMicGain:
                micResonator_.setGain(cmd.fVal);
                break;
            case Command::Type::SetMicTolerance:
                micResonator_.setToleranceCents(cmd.fVal);
                break;
            case Command::Type::SetAcousticsParams:
                acoustics_.setParams(cmd.aParams);
                break;
            case Command::Type::SetSeqMode:
                sequencer_.setMode(static_cast<SequenceMode>(cmd.iVal), temple_, cmd.fVal);
                break;
            case Command::Type::StartSeq:
                scorePlaying_ = false;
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
    tuning_.referenceA4Hz = c.fVal;
    pushCommand(c);
}

void AudioEngine::setListenerPose(const ListenerPose& pose) {
    Command c;
    c.type = Command::Type::SetListener;
    c.pose = pose;
    const auto& room = temple_.room();
    auto& p = c.pose.pos;
    const float x = .5f * room.lengthM - .22f, z = .5f * room.widthM - .22f;
    p.x = std::clamp(p.x, -x, x);
    p.z = std::clamp(p.z, -z, z);
    p.y = std::clamp(p.y, .35f, room.heightM - .25f);
    c.pose.yawRad = std::remainder(pose.yawRad, 6.283185307f);
    if (temple_.presetId() == TemplePresetId::Belur42) {
        for (const auto& col : temple_.pillars()) {
            float dx = p.x - col.position.x, dz = p.z - col.position.z;
            float d = std::hypot(dx, dz);
            const float radius = 1.48f * col.baseRadiusM + .15f;
            if (d >= radius) continue;
            if (d < .0001f) { dx = 1.f; dz = 0.f; d = 1.f; }
            p.x = std::clamp(col.position.x + dx * radius / d, -x, x);
            p.z = std::clamp(col.position.z + dz * radius / d, -z, z);
        }
    }
    pushCommand(c);
}

void AudioEngine::resetListenerToCenter4Pillars() {
    setListenerPose(temple_.defaultListener());
}

ListenerPose AudioEngine::listenerPose() const {
    if (isRealtimeRunning()) {
        std::lock_guard lock(telemetryMutex_);
        return telemetry_.listener;
    }
    return listener_;
}

void AudioEngine::setGlobalInstrument(InstrumentType type) {
    Command c;
    for (auto& p : temple_.pillarsMut()) p.instrument = type;
    c.type = Command::Type::SetInstrumentAll;
    c.iVal = static_cast<int>(type);
    pushCommand(c);
}

void AudioEngine::setPillarInstrument(int pillarId, InstrumentType type) {
    Command c;
    int index = temple_.findPillarIndexById(pillarId);
    if (index < 0) return;
    temple_.pillarsMut()[index].instrument = type;
    c.type = Command::Type::SetInstrumentOne;
    c.iVal = pillarId;
    c.fVal = static_cast<float>(static_cast<int>(type));
    pushCommand(c);
}

void AudioEngine::setVoiceParams(const VoiceParams& params) {
    Command c;
    c.type = Command::Type::SetVoiceParams;
    voiceParams_ = c.vParams = params;
    pushCommand(c);
}

void AudioEngine::setAcousticsParams(const AcousticsParams& params) {
    Command c;
    c.type = Command::Type::SetAcousticsParams;
    acousticsParams_ = c.aParams = params;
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
    sequencerRunning_ = false;
    synthVocalEnabled_.store(false);
    waveField_.resize(voices_.size());
    {
        std::lock_guard lock(telemetryMutex_);
        pendingPulses_.fill(0);
        telemetry_.activeWavefronts.clear();
    }
    c.type = Command::Type::SilenceAll;
    pushCommand(c);
}

void AudioEngine::setSequenceMode(SequenceMode mode, float staggerSec) {
    Command c;
    sequenceMode_ = mode;
    if (mode == SequenceMode::Manual) sequencerRunning_ = false;
    c.type = Command::Type::SetSeqMode;
    c.iVal = static_cast<int>(mode);
    c.fVal = staggerSec;
    pushCommand(c);
}

void AudioEngine::startSequencer() {
    Command c;
    sequencerRunning_ = sequenceMode_ != SequenceMode::Manual;
    c.type = Command::Type::StartSeq;
    pushCommand(c);
}

void AudioEngine::stopSequencer() {
    Command c;
    sequencerRunning_ = false;
    c.type = Command::Type::StopSeq;
    pushCommand(c);
}

void AudioEngine::recordWavefront(const Vec3& origin, float freqHz, float amp, int pillarId) {
    // Try-lock only (never block real-time audio thread)
    std::unique_lock<std::mutex> lock(telemetryMutex_, std::try_to_lock);
    if (!lock.owns_lock()) return;
    int idx = temple_.findPillarIndexById(pillarId);
    if (idx >= 0 && idx < kMaxPillars) pendingPulses_[idx] += amp;
    telemetry_.activeWavefronts.push_back({origin, audioTimeSec_, freqHz, amp, pillarId});
    if (telemetry_.activeWavefronts.size() > 64) {
        telemetry_.activeWavefronts.erase(telemetry_.activeWavefronts.begin());
    }
}

void AudioEngine::processRealtimeBlock(const float* micIn, float* stereoOut, uint32_t frameCount) {
    renderFramesInternal(micIn, stereoOut, frameCount);
    recorder_.capture(stereoOut, frameCount);
}

void AudioEngine::renderFramesInternal(const float* micIn, float* stereoOut, uint32_t frameCount) {
    drainCommands();

    const auto& pillars = temple_.pillars();
    const size_t numPillars = voices_.size();
    const double dtFrame = 1.0 / static_cast<double>(sampleRate_);
    const bool useSynthVocal = synthVocalEnabled_.load(std::memory_order_relaxed);
    const float synthBaseHz = synthVocalFreqHz_.load(std::memory_order_relaxed);
    const bool synthSweep = synthVocalSweep_.load(std::memory_order_relaxed);
    const bool resonate = resonate_.load();
    const float voiceWet = micVoiceWetMix_.load(std::memory_order_relaxed);

    bool vocalOn = useSynthVocal || (micIn && micEnabled_.load());
    if (vocalOn != wasVocal_) {
        micResonator_.reset();
        micResult_.voiced = false;
        micResult_.detectedHz = micResult_.rmsLevel = 0;
        micResult_.excitedPillarIndices.clear();
        wasVocal_ = vocalOn;
    }
    if (useSynthVocal && synthSweep && !wasSweeping_) sweepStart_ = audioTimeSec_;
    wasSweeping_ = useSynthVocal && synthSweep;
    float peakL = 0.0f;
    float peakR = 0.0f;

    for (uint32_t n = 0; n < frameCount; ++n) {
        if (scorePlaying_) {
            while (nextHit_ < score_.hits.size() && score_.hits[nextHit_].frame == scoreFrame_) {
                const auto& hit = score_.hits[nextHit_++];
                strikeNow(hit.index, hit.velocity);
            }
            if (++scoreFrame_ >= static_cast<uint32_t>(score_.durationSec * sampleRate_))
                scorePlaying_ = false;
        }
        // Advance sequencer at sample-accurate clock
        if (sequencer_.isRunning()) {
            sequencer_.update(
                audioTimeSec_,
                temple_,
                [this](int idx, float vel) { strikeNow(idx, vel); },
                [this](const Vec3& newPos) {
                    listener_.pos = newPos;
                });
        }

        if (moveRemaining_) {
            float a = 1.f / moveRemaining_--;
            auto& p = listener_.pos;
            p.x += (listenerTarget_.pos.x - p.x) * a;
            p.y += (listenerTarget_.pos.y - p.y) * a;
            p.z += (listenerTarget_.pos.z - p.z) * a;
            listener_.yawRad += std::remainder(listenerTarget_.yawRad - listener_.yawRad, 6.283185307f) * a;
            if (!moveRemaining_) listener_ = listenerTarget_;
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
                float phase = static_cast<float>(std::fmod(audioTimeSec_ - sweepStart_, 10.0) / 10.0);
                f = 70.0f + phase * 160.0f;
            }
            vocalSample += micResonator_.generateSyntheticVocalSample(f);
        }

        if (vocalOn) {
            micResonator_.pushSample(vocalSample, currentPillarFreqs_, micResult_);
            if (resonate && micResult_.voiced) {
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
            // A stopped oscillator still has up to 400 ms in flight.
            const bool active = voices_[i].isActive();
            if (!active && !propagationTail_[i]) continue;
            float s = active ? voices_[i].processSample() : 0.f;
            if (active) propagationTail_[i] = sampleRate_ * 2 / 5 + 64;
            else --propagationTail_[i];
            Vec3 source = pillars[i].position;
            source.y += 1.6f;
            acoustics_.feedSourceSample(i, s, source, listener_, dirL, dirR, sendL, sendR);
        }

        // 3. Inject singer's voice into 3D temple acoustics from listener's chosen location
        // Clock through zero crossings and flush the propagation line after input ends.
        if (vocalOn) voiceTail_ = sampleRate_ / 2;
        if (voiceTail_ > 0) {
            --voiceTail_;
            Vec3 mouthPos{listener_.pos.x + 0.25f * std::cos(listener_.yawRad),
                          listener_.pos.y - 0.1f,
                          listener_.pos.z + 0.25f * std::sin(listener_.yawRad)};
            float vDirL = 0.0f, vDirR = 0.0f, vSendL = 0.0f, vSendR = 0.0f;
            // Own voice is already audible through bone conduction. At full mix,
            // return only the reflections, without a delayed second dry voice.
            vocalSample *= micResonator_.gain();
            acoustics_.feedSourceSample(numPillars, vocalSample, mouthPos, listener_,
                                        vDirL, vDirR, vSendL, vSendR, 0.f);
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
        for (size_t i = 0; i < fftInput_.size(); ++i)
            publishedFft_[i] = fftInput_[(fftWritePos_ + i) % fftInput_.size()];
        telemetry_.scoreSeconds = static_cast<float>(scoreFrame_) / sampleRate_;
        telemetry_.scorePlaying = scorePlaying_;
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
        for (size_t i = 0; i < pendingPulses_.size(); ++i) {
            if (pendingPulses_[i] > 0) {
                waveField_.triggerPulse(static_cast<int>(i), pendingPulses_[i]);
                pendingPulses_[i] = 0;
            }
        }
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
        buf[i] = std::complex<float>(publishedFft_[i] * w, 0.0f);
    }
    fftRadix2(buf);
    for (size_t i = 0; i < telemetry_.spectrumBins.size(); ++i) {
        float mag = std::abs(buf[i]) / static_cast<float>(fftInput_.size() / 2);
        telemetry_.spectrumBins[i] = 0.7f * telemetry_.spectrumBins[i] + 0.3f * mag;
    }
    if (!isRealtimeRunning()) {
        telemetry_.listener = listener_;
        telemetry_.pillarFreqsHz = currentPillarFreqs_;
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
