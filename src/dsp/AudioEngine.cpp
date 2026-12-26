#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include "dsp/AudioEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <pmmintrin.h>
#include <xmmintrin.h>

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

// Fading resonators drift into denormal numbers, which are up to 100 times slower.
struct FlushDenormals {
    unsigned saved = _mm_getcsr();
    FlushDenormals() { _mm_setcsr(saved | _MM_FLUSH_ZERO_ON | _MM_DENORMALS_ZERO_ON); }
    ~FlushDenormals() { _mm_setcsr(saved); }
};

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
    setSyntheticVocal(false);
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
    pendingPulses_.clear();
    pendingPulses_.reserve(kMaxPulses);
    publishedPulses_.clear();
    publishedPulses_.reserve(kMaxPulses);
    fftInput_.fill(0);
    publishedFft_.fill(0);
    spectrum_.fill(0);
    newWaveCount_ = 0;
    pending_.clear();
    pending_.reserve(kMaxPending);
    labSettings_ = {};
    labPending_ = {};
    loopPending_.clear();
    loopPending_.reserve(MusicLab::kMaxLoopNotes);
    publishedLoop_.clear();
    publishedLoop_.reserve(MusicLab::kMaxLoopNotes);
    labDirty_ = loopDirty_ = false;
    lab_.reset(temple_);
    publishedLoopVersion_ = lab_.loopVersion();
    const auto& pillars = temple_.pillars();
    currentPillarFreqs_.resize(pillars.size());
    instruments_.resize(pillars.size());
    waveOf_.resize(pillars.size());
    waves_.clear();
    std::vector<const PillarSpec*> shapes;
    for (size_t i = 0; i < pillars.size(); ++i) {
        instruments_[i] = pillars[i].instrument;
        const auto same = std::find_if(shapes.begin(), shapes.end(), [&](const PillarSpec* p) {
            return p->profileRadius == pillars[i].profileRadius; });
        waveOf_[i] = static_cast<int>(same - shapes.begin());
        if (same != shapes.end()) continue;
        shapes.push_back(&pillars[i]);
        waves_.push_back(PillarVoice::carvedWave(pillars[i].profileRadius));
    }
    slots_.fill({});
    voices_.resize(kVoices);
    for (auto& v : voices_) {
        v.prepare(static_cast<float>(sampleRate_));
        v.setParams(voiceParams_);
    }

    PillarSpec string;
    string.instrument = InstrumentType::PluckedString;
    for (size_t i = 0; i < drone_.size(); ++i) {
        string.id = 1000 + static_cast<int>(i);
        drone_[i].configure(string, static_cast<float>(sampleRate_));
        drone_[i].setParams({.decayScale = 1.4f, .hardness = 0.5f});
    }
    applyTuning(choice_);

    // In a wide hall every pillar is far away. Turn the pillars up so that each hall
    // is about as loud as Belur from its own starting place.
    std::vector<float> away;
    for (const auto& p : pillars)
        away.push_back(std::hypot(p.position.x - listener_.pos.x, p.position.z - listener_.pos.z));
    // Only the nearest pillars count in a temple as large as a village.
    std::sort(away.begin(), away.end());
    const size_t close = std::min<size_t>(away.size(), 125);
    hallGain_ = std::clamp((1.0f + 0.22f * away[close / 2]) / (1.0f + 0.22f * 9.0f), 1.0f, 2.0f);
    droneTail_ = 0;
    droneNext_ = 0.0;
    droneString_ = 0;
    clickLevel_ = limitEnv_ = 0.0f;
    limitGain_ = 1.0f;

    // Two more source slots: the live singer, then the drone strings
    acoustics_.configure(temple_.room(), kVoices + 2, static_cast<float>(sampleRate_));
    acousticsParams_ = acoustics_.params();
    micResonator_.configure(static_cast<float>(sampleRate_), pillars.size());
    waveField_.resize(pillars.size());
    sequencer_.stop();
    frame_ = 0;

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
        telemetry_.activeWavefronts.reserve(kMaxWavefronts+1);
        telemetry_.ringingTiers.reserve(kVoices);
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

// Finds the voice of a stone, or lends it one. With every voice busy, the new stroke may
// take the faintest one, but only if it will be louder there. Velocity 0 never takes any.
int AudioEngine::claimVoice(int pillar, int tier, float velocity) {
    int free = -1;
    for (int i = 0; i < static_cast<int>(kVoices); ++i) {
        const auto& slot = slots_[i];
        if (slot.pillar == pillar && slot.tier == tier) return i;
        if (free < 0 && !slot.tail && !voices_[i].isActive()) free = i;
    }
    const auto& pillars = temple_.pillars();
    if (free < 0) {
        if (velocity <= 0.0f) return -1;
        auto heard = [&](int p, float level) {
            return level / (1.0f + 0.22f * std::hypot(pillars[p].position.x - listener_.pos.x,
                                                      pillars[p].position.z - listener_.pos.z));
        };
        float least = heard(pillar, 0.4f * velocity);
        for (int i = 0; i < static_cast<int>(kVoices); ++i) {
            const float level = heard(slots_[i].pillar, voices_[i].loudness());
            if (level < least) { least = level; free = i; }
        }
        if (free < 0) return -1;
    }
    const auto& p = pillars[pillar];
    slots_[free].pillar = pillar;
    slots_[free].tier = tier;
    voices_[free].assign({static_cast<uint32_t>(p.id + 1000 * (tier + 1)), p.symmetryFold, p.hanging,
                          instruments_[pillar], waves_[waveOf_[pillar]].data(), toneOf(p, tier, sounding_),
                          currentPillarFreqs_[pillar] * PillarVoice::kHangingHum});
    return free;
}

int AudioEngine::voicesInUse() const {
    return static_cast<int>(std::count_if(voices_.begin(), voices_.end(), [](const auto& v) { return v.isActive(); }));
}

void AudioEngine::perform(int pillar, float velocity, int touch, float delaySec) {
    if (pillar < 0 || pillar >= static_cast<int>(temple_.pillars().size()) || velocity <= 0.0f) return;
    const float climb = lab_.climbSeconds();
    spreadTouch(temple_.pillars()[pillar], touch, [&](int tier, float at, float gain) {
        const float wait = delaySec + at * climb;
        if (wait <= 0.0f) strikeNow(pillar, velocity * gain, tier);
        else if (pending_.size() < kMaxPending)
            pending_.push_back({frame_ + static_cast<uint64_t>(wait * sampleRate_), pillar, tier, velocity * gain, false});
    });
}

void AudioEngine::strikeNow(int index, float velocity, int tier) {
    if (index < 0 || index >= static_cast<int>(temple_.pillars().size()) || velocity <= 0.0f) return;
    const auto& pillars = temple_.pillars();
    const auto& p = pillars[index];
    if (tier >= p.tierCount) return;
    const float height = tier < 0 ? -1.0f : p.tiers[tier].middle();
    const float hz = toneOf(p, tier, sounding_);
    const int voice = claimVoice(index, tier, velocity);
    if (voice >= 0) voices_[voice].strike(velocity, height);
    if (pendingPulses_.size() < kMaxPulses) pendingPulses_.push_back({index, velocity, tier < 0 ? 0.15f : height});
    if (newWaveCount_ < newWaves_.size())
        newWaves_[newWaveCount_++] = {{p.position.x, p.position.y + std::max(0.0f, height) * p.heightM, p.position.z},
                                      now(), hz, velocity, p.id};

    // Pillars at the same pitch, an octave or a twelfth away pick up the sound
    // once it has crossed the floor.
    const auto& room = acoustics_.params();
    if (room.sympathy <= 0.0f || !room.roomEnabled) return;
    constexpr size_t kAnswers = 8;
    struct Answer { float amount, distance; int pillar; };
    std::array<Answer, kAnswers> best{};
    size_t found = 0;
    for (int i = 0; i < static_cast<int>(pillars.size()); ++i) {
        if (i == index) continue;
        const float ratio = currentPillarFreqs_[i] / hz;
        float weight = 0.0f;
        for (auto [target, share] : {std::pair{1.0f, 1.0f}, {2.0f, .55f}, {.5f, .4f}, {3.0f, .3f}})
            if (std::abs(ratio / target - 1.0f) < .009f) weight = share; // About 15 cents
        if (weight == 0.0f) continue;
        const float d = std::hypot(pillars[i].position.x - p.position.x, pillars[i].position.z - p.position.z);
        Answer a{weight / (1.0f + .25f * d), d, i};
        // Keep the strongest few in order. A hall of identical pillars would ring forever.
        size_t at = found < kAnswers ? found++ : kAnswers;
        for (; at > 0 && best[at - 1].amount < a.amount; --at)
            if (at < kAnswers) best[at] = best[at - 1];
        if (at < kAnswers) best[at] = a;
    }
    for (size_t k = 0; k < found && pending_.size() < kMaxPending; ++k) {
        const auto delay = static_cast<uint64_t>(best[k].distance / room.soundSpeed * sampleRate_);
        pending_.push_back({frame_ + delay, best[k].pillar, -1,
                            0.28f * room.sympathy * velocity * best[k].amount, true});
    }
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
                perform(cmd.iVal, cmd.fVal, cmd.touch, cmd.delaySec);
                break;
            case Command::Type::PlayIndex:
                perform(cmd.iVal, cmd.fVal, cmd.touch, 0.0f);
                lab_.played(cmd.iVal, cmd.fVal, cmd.touch);
                break;
            case Command::Type::SilenceAll:
                for (auto& v : voices_) v.silence();
                for (auto& v : drone_) v.silence();
                droneTail_ = 0;
                droneNext_ = 0.0;
                droneString_ = 0;
                clickLevel_ = limitEnv_ = 0.0f;
                limitGain_ = 1.0f;
                pending_.clear();
                pendingPulses_.clear();
                newWaveCount_ = 0;
                lab_.stop();
                acoustics_.reset();
                micResonator_.reset();
                micResult_.voiced = false;
                micResult_.detectedHz = micResult_.rmsLevel = 0;
                micResult_.excitedPillarIndices.clear();
                wasVocal_ = wasSweeping_ = scorePlaying_ = false;
                voiceTail_ = 0;
                slots_.fill({});
                sequencer_.stop();
                break;
            case Command::Type::SetTuning:
                applyTuning(cmd.tuning);
                break;
            case Command::Type::LoopRecord:
                lab_.toggleRecord();
                break;
            case Command::Type::LoopUndo:
                lab_.undoLayer();
                break;
            case Command::Type::LoopClear:
                lab_.clearLoop();
                break;
            case Command::Type::SetInstrumentAll:
                std::fill(instruments_.begin(), instruments_.end(), static_cast<InstrumentType>(cmd.iVal));
                for (auto& v : voices_) v.setInstrument(static_cast<InstrumentType>(cmd.iVal));
                break;
            case Command::Type::SetInstrumentOne: {
                const int idx = temple_.findPillarIndexById(cmd.iVal);
                if (idx < 0) break;
                instruments_[idx] = static_cast<InstrumentType>(static_cast<int>(cmd.fVal));
                for (size_t i = 0; i < kVoices; ++i)
                    if (slots_[i].pillar == idx) voices_[i].setInstrument(instruments_[idx]);
                break;
            }
            case Command::Type::SetListener:
                // Smooth the steps between display frames. A jump lands at once and
                // the acoustics crossfade to the new place.
                listenerTarget_ = cmd.pose;
                moveRemaining_ = isRealtimeRunning() &&
                    std::hypot(cmd.pose.pos.x - listener_.pos.x, cmd.pose.pos.z - listener_.pos.z) < 1.0f
                    ? sampleRate_ / 45 / kTick : 0;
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
                sequencer_.start(now());
                break;
            case Command::Type::StopSeq:
                sequencer_.stop();
                break;
            case Command::Type::StopScore:
                scorePlaying_ = false;
                pending_.clear();
                break;
        }
        cmdTail_.store((tail + 1) % kCmdRingSize, std::memory_order_release);
    }
}

void AudioEngine::setReferenceA4Hz(float a4Hz) {
    auto choice = choice_;
    choice.referenceA4Hz = a4Hz;
    setTuning(choice);
}

void AudioEngine::setTuning(const TuningChoice& choice) {
    Command c;
    c.type = Command::Type::SetTuning;
    c.tuning = choice;
    c.tuning.referenceA4Hz = std::clamp(choice.referenceA4Hz, 380.0f, 480.0f);
    c.tuning.scale = std::clamp(choice.scale, 0, static_cast<int>(kScales.size()) - 1);
    c.tuning.rootPc = ((choice.rootPc % 12) + 12) % 12;
    choice_ = c.tuning;
    tuning_.referenceA4Hz = choice_.referenceA4Hz;
    tuning_.saPitchClass = choice_.rootPc;
    pushCommand(c);
}

void AudioEngine::applyTuning(const TuningChoice& choice) {
    const auto& pillars = temple_.pillars();
    sounding_ = choice;
    for (size_t i = 0; i < pillars.size(); ++i) currentPillarFreqs_[i] = toneOf(pillars[i], -1, choice);
    for (size_t i = 0; i < kVoices; ++i)
        if (const auto& slot = slots_[i]; slot.pillar >= 0)
            voices_[i].setFrequency(toneOf(pillars[slot.pillar], slot.tier, choice),
                                    currentPillarFreqs_[slot.pillar] * PillarVoice::kHangingHum);
    lab_.configure(lab_.settings()); // The carving reader chooses pillars by pitch

    // Drone strings: fifth, two high Sa, low Sa. Without a fifth in the scale the
    // first string takes the fourth, as players do for Malkauns.
    const uint16_t mask = kScales[choice.scale].mask;
    const int first = !mask || (mask >> 7 & 1) ? 7 : (mask >> 5 & 1) ? 5 : 0;
    int octave = 0;
    while (choice.fromSa(octave) < 98.0f) octave += 12;
    const int strings[4] = {octave - 12 + first, octave, octave, octave - 12};
    for (int i = 0; i < 4; ++i)
        drone_[i].setFrequency(choice.fromSa(strings[i]) * (i == 2 ? 1.0012f : 1.0f));
}

void AudioEngine::setLab(const LabSettings& settings) {
    labSettings_ = settings;
    {
        std::lock_guard lock(labMutex_);
        labPending_ = settings;
        labDirty_ = true;
    }
    if (!isRealtimeRunning()) takeLab(); // Same order as commands when rendering offline
}

void AudioEngine::setLoop(const std::vector<LoopNote>& notes) {
    {
        std::lock_guard lock(labMutex_);
        loopPending_.assign(notes.begin(), notes.begin() + std::min(notes.size(), MusicLab::kMaxLoopNotes));
        loopDirty_ = true;
    }
    if (!isRealtimeRunning()) takeLab();
}

void AudioEngine::takeLab() {
    std::unique_lock lock(labMutex_, std::try_to_lock);
    if (!lock) return; // Next block will do
    if (labDirty_) lab_.configure(labPending_);
    if (loopDirty_) lab_.loadLoop(loopPending_.data(), static_cast<int>(loopPending_.size()));
    labDirty_ = loopDirty_ = false;
}

std::vector<LoopNote> AudioEngine::loop() const {
    std::lock_guard lock(telemetryMutex_);
    return publishedLoop_;
}

void AudioEngine::toggleLoopRecord() { Command c; c.type = Command::Type::LoopRecord; pushCommand(c); }
void AudioEngine::undoLoopLayer() { Command c; c.type = Command::Type::LoopUndo; pushCommand(c); }
void AudioEngine::clearLoop() { Command c; c.type = Command::Type::LoopClear; pushCommand(c); }

void AudioEngine::setListenerPose(const ListenerPose& pose) {
    Command c;
    c.type = Command::Type::SetListener;
    c.pose = pose;
    c.pose.pos = temple_.walkablePosition(pose.pos);
    c.pose.yawRad = std::remainder(pose.yawRad, 6.283185307f);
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

void AudioEngine::strikePillarByIndex(int idx, float velocity, float delaySec, int touch) {
    Command c;
    c.type = Command::Type::StrikeIndex;
    c.iVal = idx;
    c.fVal = velocity;
    c.delaySec = delaySec;
    c.touch = touch;
    pushCommand(c);
}

void AudioEngine::playPillar(int idx, float velocity, int touch) {
    Command c;
    c.type = Command::Type::PlayIndex;
    c.iVal = idx;
    c.fVal = velocity;
    c.touch = touch;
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
    labSettings_.playing = labSettings_.drone = false;
    setLab(labSettings_);
    waveField_.resize(temple_.pillars().size());
    {
        std::lock_guard lock(telemetryMutex_);
        publishedPulses_.clear();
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

void AudioEngine::stopScore() {
    Command c;
    c.type = Command::Type::StopScore;
    pushCommand(c);
}

void AudioEngine::stopSequencer() {
    Command c;
    sequencerRunning_ = false;
    c.type = Command::Type::StopSeq;
    pushCommand(c);
}

void AudioEngine::processRealtimeBlock(const float* micIn, float* stereoOut, uint32_t frameCount) {
    renderFramesInternal(micIn, stereoOut, frameCount);
    recorder_.capture(stereoOut, frameCount);
}

// Everything that moves slower than audio: patterns, playheads, the listener's feet.
void AudioEngine::tick() {
    for (size_t i = 0; i < pending_.size();) {
        if (pending_[i].frame >= frame_ + kTick) { ++i; continue; }
        const Pending due = pending_[i];
        pending_[i] = pending_.back();
        pending_.pop_back();
        if (!due.bloom) strikeNow(due.pillar, due.amount, due.tier);
        else if (const int voice = claimVoice(due.pillar, -1, 0.0f); voice >= 0) voices_[voice].bloom(due.amount);
    }

    if (sequencer_.isRunning()) {
        sequencer_.update(
            now(), temple_, [this](int idx, float vel) { strikeNow(idx, vel, -1); },
            [this](const Vec3& to) {
                // Walk to the next pillar in a little over a second and turn to face the way.
                listenerTarget_.pos = temple_.walkablePosition(to);
                const float dx = to.x - listener_.pos.x, dz = to.z - listener_.pos.z;
                listenerTarget_.yawRad = std::hypot(dx, dz) > .2f ? std::atan2(dz, dx) : listener_.yawRad;
                moveRemaining_ = sampleRate_ * 5 / 4 / kTick;
            });
    }

    const int count = lab_.advance(static_cast<double>(kTick) / sampleRate_, temple_, currentPillarFreqs_,
                                   listener_.pos, labStrikes_);
    for (int i = 0; i < count; ++i) {
        const auto& s = labStrikes_[i];
        if (s.delaySec * sampleRate_ < kTick) strikeNow(s.pillar, s.velocity, s.tier);
        else if (pending_.size() < kMaxPending)
            pending_.push_back({frame_ + static_cast<uint64_t>(s.delaySec * sampleRate_), s.pillar, s.tier, s.velocity, false});
    }
    bool accent = false;
    if (lab_.clickDue(accent)) {
        clickLevel_ = accent ? .22f : .12f;
        clickPhase_ = 0.0f;
        clickStep_ = 2.0f * kPi * (accent ? 1900.0f : 1400.0f) / sampleRate_;
    }

    if (moveRemaining_) {
        const float a = 1.f / moveRemaining_--;
        auto& p = listener_.pos;
        p.x += (listenerTarget_.pos.x - p.x) * a;
        p.y += (listenerTarget_.pos.y - p.y) * a;
        p.z += (listenerTarget_.pos.z - p.z) * a;
        listener_.yawRad = std::remainder(
            listener_.yawRad + std::remainder(listenerTarget_.yawRad - listener_.yawRad, 2.f * kPi) * a, 2.f * kPi);
        if (!moveRemaining_) listener_ = listenerTarget_;
    }

    if (lab_.settings().drone && now() >= droneNext_) {
        drone_[droneString_].strike(droneString_ == 3 ? .8f : .6f);
        // The low string gets a longer breath before the cycle starts again.
        droneNext_ = now() + (droneString_ == 3 ? 1.5 : 0.95);
        droneString_ = (droneString_ + 1) % 4;
    }
}

// A sung note sets every pillar at its pitch ringing. In the largest temple that can be
// hundreds, so the nearest ones answer.
void AudioEngine::ringAlong(float seconds) {
    constexpr size_t kAnswers = 32;
    std::array<std::pair<float, int>, kAnswers> nearest;
    size_t found = 0;
    const auto& pillars = temple_.pillars();
    for (int i : micResult_.excitedPillarIndices) {
        if (i < 0 || i >= static_cast<int>(pillars.size())) continue;
        const std::pair<float, int> one{std::hypot(pillars[i].position.x - listener_.pos.x,
                                                   pillars[i].position.z - listener_.pos.z), i};
        if (found == kAnswers && one >= nearest[found - 1]) continue;
        size_t at = found < kAnswers ? found++ : found - 1;
        for (; at > 0 && one < nearest[at - 1]; --at) nearest[at] = nearest[at - 1];
        nearest[at] = one;
    }
    for (size_t k = 0; k < found; ++k)
        if (const int voice = claimVoice(nearest[k].second, -1, 0.0f); voice >= 0)
            voices_[voice].exciteSympathetic(micResult_.pillarExcitationEnergy[nearest[k].second], seconds);
}

void AudioEngine::renderDrone(float* out, int count) {
    std::array<float, kTick> one;
    std::fill_n(out, count, 0.0f);
    const float level = 0.48f * lab_.settings().droneLevel;
    for (auto& v : drone_) {
        if (!v.isActive()) continue;
        v.processBlock(one.data(), count);
        droneTail_ = acoustics_.tailSamples();
        for (int n = 0; n < count; ++n) out[n] += one[n] * level;
    }
}

void AudioEngine::renderFramesInternal(const float* micIn, float* stereoOut, uint32_t frameCount) {
    FlushDenormals guard;
    drainCommands();
    takeLab(); // After the commands: a stop followed by a new setup must play

    const auto& pillars = temple_.pillars();
    const size_t numPillars = pillars.size();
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
    if (useSynthVocal && synthSweep && !wasSweeping_) sweepStart_ = now();
    wasSweeping_ = useSynthVocal && synthSweep;
    float peakL = 0.0f;
    float peakR = 0.0f;
    const float release = std::exp(-1.0f / (0.18f * sampleRate_));

    for (uint32_t done = 0; done < frameCount;) {
        const uint32_t phase = static_cast<uint32_t>(frame_ % kTick);
        if (phase == 0) tick();
        uint32_t n = std::min(frameCount - done, kTick - phase);
        // Written scores stay accurate to the sample. Cut the block at the next note.
        const auto scoreEnd = static_cast<uint32_t>(score_.durationSec * sampleRate_);
        if (scorePlaying_) {
            while (nextHit_ < score_.hits.size() && score_.hits[nextHit_].frame <= scoreFrame_) {
                const auto& hit = score_.hits[nextHit_++];
                strikeNow(hit.index, hit.velocity, hit.tier);
            }
            const uint32_t next = nextHit_ < score_.hits.size() ? std::min(scoreEnd, score_.hits[nextHit_].frame) : scoreEnd;
            n = std::min(n, std::max(1u, next - std::min(next, scoreFrame_)));
        }

        // 1. Live microphone or synthetic vocal chant input
        std::array<float, kTick> vocal{}, dry;
        if (vocalOn) {
            for (uint32_t i = 0; i < n; ++i) {
                if (micIn && micEnabled_.load(std::memory_order_relaxed)) vocal[i] += micIn[done + i];
                if (useSynthVocal) {
                    float f = synthBaseHz;
                    if (synthSweep) {
                        // Slow 10s glissando across Belur pillar range (70 Hz .. 230 Hz)
                        const double t = now() + static_cast<double>(i) / sampleRate_ - sweepStart_;
                        f = 70.0f + static_cast<float>(std::fmod(t, 10.0)) * 16.0f;
                    }
                    vocal[i] += micResonator_.generateSyntheticVocalSample(f);
                }
                micResonator_.pushSample(vocal[i], currentPillarFreqs_, micResult_);
                vocal[i] *= micResonator_.gain();
            }
            if (resonate && micResult_.voiced) ringAlong(static_cast<float>(n) / sampleRate_);
        }

        // 2. Sum all active 3D pillars into binaural direct + early reflections + reverb send
        TempleAcoustics3D::Bus bus;
        bus.clear();
        const int count = static_cast<int>(n);
        for (size_t i = 0; i < kVoices; ++i) {
            auto& slot = slots_[i];
            const bool active = voices_[i].isActive();
            if (slot.pillar < 0 || (!active && !slot.tail)) continue;
            if (active) {
                if (!slot.tail) acoustics_.wake(i);
                voices_[i].processBlock(dry.data(), count);
                if (hallGain_ != 1.0f) for (int k = 0; k < count; ++k) dry[k] *= hallGain_;
                slot.tail = acoustics_.tailSamples();
            } else {
                // A stopped pillar still has sound crossing the hall.
                dry.fill(0.0f);
                slot.tail -= std::min(slot.tail, n);
            }
            const auto& p = pillars[slot.pillar];
            Vec3 source = p.position;
            source.y += slot.tier < 0 ? std::min(1.6f, p.heightM * .85f) : p.tiers[slot.tier].middle() * p.heightM;
            acoustics_.feedSource(i, dry.data(), count, source, listener_, bus);
        }
        const bool strings = std::any_of(drone_.begin(), drone_.end(), [](const auto& v) { return v.isActive(); });
        if (strings || droneTail_) {
            if (!droneTail_) acoustics_.wake(kVoices + 1);
            renderDrone(dry.data(), count);
            if (!strings) droneTail_ -= std::min(droneTail_, n);
            const auto& home = temple_.defaultListener().pos;
            acoustics_.feedSource(kVoices + 1, dry.data(), count, {home.x - 1.6f, 1.1f, home.z + .7f}, listener_, bus);
        }

        // 3. Inject singer's voice into 3D temple acoustics from listener's chosen location
        // Clock through zero crossings and flush the propagation line after input ends.
        if (vocalOn) voiceTail_ = acoustics_.tailSamples();
        if (voiceTail_ > 0) {
            if (!vocalOn) voiceTail_ -= std::min(voiceTail_, n);
            const Vec3 mouth{listener_.pos.x + 0.25f * std::cos(listener_.yawRad), listener_.pos.y - 0.1f,
                             listener_.pos.z + 0.25f * std::sin(listener_.yawRad)};
            // Own voice is already audible through bone conduction. At full mix,
            // return only the reflections, without a delayed second dry voice.
            TempleAcoustics3D::Bus voice;
            voice.clear();
            acoustics_.feedSource(kVoices, vocal.data(), count, mouth, listener_, voice, 0.f);
            for (uint32_t i = 0; i < n; ++i) {
                const float own = vocal[i] * (1.0f - voiceWet) * 0.45f;
                bus.ownL[i] += own + voice.ownL[i] * voiceWet;
                bus.ownR[i] += own + voice.ownR[i] * voiceWet;
                bus.sendL[i] += voice.sendL[i] * voiceWet;
                bus.sendR[i] += voice.sendR[i] * voiceWet;
            }
        }

        // 4. Late stone reverb (+ Bragg chirp / standing stones / Helmholtz dampers)
        std::array<float, kTick> wetL, wetR;
        acoustics_.processLateField(bus, count, listener_, wetL.data(), wetR.data());

        for (uint32_t i = 0; i < n; ++i) {
            float l = (bus.ownL[i] + wetL[i]) * 0.72f, r = (bus.ownR[i] + wetR[i]) * 0.72f;
            if (clickLevel_ > 1e-4f) {
                const float click = std::sin(clickPhase_) * clickLevel_;
                clickPhase_ += clickStep_;
                clickLevel_ *= .9965f;
                l += click;
                r += click;
            }
            // Turn the whole hall down for a moment instead of bending each wave.
            limitEnv_ = std::max({std::abs(l), std::abs(r), limitEnv_ * release});
            const float want = limitEnv_ > .7f ? (.7f + .26f * std::tanh((limitEnv_ - .7f) / .8f)) / limitEnv_ : 1.0f;
            limitGain_ += (want < limitGain_ ? .05f : .0006f) * (want - limitGain_);
            auto guard1 = [](float x) { // Catches only the first milliseconds of a sudden peak
                const float a = std::abs(x);
                return a < .85f ? x : std::copysign(.85f + .14f * std::tanh((a - .85f) / .14f), x);
            };
            const float outL = guard1(l * limitGain_), outR = guard1(r * limitGain_);
            stereoOut[(done + i) * 2] = outL;
            stereoOut[(done + i) * 2 + 1] = outR;
            peakL = std::max(peakL, std::abs(outL));
            peakR = std::max(peakR, std::abs(outR));
            fftInput_[fftWritePos_] = 0.5f * (outL + outR);
            fftWritePos_ = (fftWritePos_ + 1) % fftInput_.size();
        }

        if (scorePlaying_ && (scoreFrame_ += n) >= scoreEnd) scorePlaying_ = false;
        frame_ += n;
        done += n;
    }

    // Hand results to the interface without ever waiting for it. Strikes that miss
    // this chance stay queued for the next block.
    std::unique_lock<std::mutex> lock(telemetryMutex_, std::try_to_lock);
    if (lock.owns_lock()) {
        for (size_t i = 0; i < fftInput_.size(); ++i)
            publishedFft_[i] = fftInput_[(fftWritePos_ + i) % fftInput_.size()];
        telemetry_.scoreSeconds = static_cast<float>(scoreFrame_) / sampleRate_;
        telemetry_.scorePlaying = scorePlaying_;
        telemetry_.audioTimeSec = now();
        telemetry_.masterPeakL = peakL;
        telemetry_.masterPeakR = peakR;
        telemetry_.listener = listener_;
        telemetry_.lab = lab_.view();
        telemetry_.detectedMicHz = micResult_.detectedHz;
        telemetry_.micRms = micResult_.rmsLevel;
        telemetry_.micVoiced = micResult_.voiced;
        telemetry_.sympatheticallyExcitedPillars = micResult_.excitedPillarIndices;
        telemetry_.pillarFreqsHz = currentPillarFreqs_;
        telemetry_.pillarEnvelopes.assign(numPillars, 0.0f);
        telemetry_.ringingTiers.clear();
        for (size_t i = 0; i < kVoices; ++i)
            if (slots_[i].pillar >= 0) {
                auto& level = telemetry_.pillarEnvelopes[slots_[i].pillar];
                level = std::max(level, voices_[i].envelopeLevel());
                if (slots_[i].tier >= 0 && voices_[i].envelopeLevel() > .002f)
                    telemetry_.ringingTiers.push_back({slots_[i].pillar, slots_[i].tier, voices_[i].envelopeLevel()});
            }
        for (const auto& pulse : pendingPulses_)
            if (publishedPulses_.size() < kMaxPulses) publishedPulses_.push_back(pulse);
        pendingPulses_.clear();
        if (publishedLoopVersion_ != lab_.loopVersion()) {
            publishedLoopVersion_ = lab_.loopVersion();
            publishedLoop_.assign(lab_.loopNotes(), lab_.loopNotes() + lab_.loopCount());
        }
        // Expire old visual wavefronts (> 3.5 s), then add the new ones
        auto& wf = telemetry_.activeWavefronts;
        std::erase_if(wf, [this](const WavefrontEvent& e) { return now() - e.startTimeSec > 3.5; });
        for (size_t i = 0; i < newWaveCount_; ++i) {
            if (wf.size() >= kMaxWavefronts) wf.erase(wf.begin());
            wf.push_back(newWaves_[i]);
        }
        newWaveCount_ = 0;
    }
}

void AudioEngine::updateVisualWaves(float dtSec) {
    std::vector<float> envs;
    std::vector<float> freqs;
    {
        std::lock_guard<std::mutex> lock(telemetryMutex_);
        for (const auto& pulse : publishedPulses_) waveField_.triggerPulse(pulse.pillar, pulse.velocity, pulse.height);
        publishedPulses_.clear();
        envs = telemetry_.pillarEnvelopes;
        freqs = telemetry_.pillarFreqsHz;
    }
    // Fixed steps, so the waves climb at the same speed on any display.
    constexpr float kStep = 1.0f / 60.0f;
    waveClock_ = std::min(waveClock_ + std::clamp(dtSec, 0.0f, 0.1f), 6.0f * kStep);
    for (; waveClock_ >= kStep; waveClock_ -= kStep) waveField_.step(kStep, envs, freqs, selectedPillarIdx_.load());
}

TelemetrySnapshot AudioEngine::snapshotTelemetry() {
    std::vector<std::complex<float>> buf(kFftSize);
    TelemetrySnapshot shot;
    {
        // Copy and leave. The audio thread skips its update while this is held.
        std::lock_guard<std::mutex> lock(telemetryMutex_);
        shot = telemetry_;
        for (size_t i = 0; i < kFftSize; ++i) buf[i] = publishedFft_[i];
    }
    static const std::vector<float> window = [] {
        std::vector<float> w(kFftSize);
        for (size_t i = 0; i < kFftSize; ++i) w[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * i / (kFftSize - 1));
        return w;
    }();
    for (size_t i = 0; i < kFftSize; ++i) buf[i] *= window[i];
    fftRadix2(buf);
    constexpr int kBins = TelemetrySnapshot::kSpectrumBins;
    const float span = std::log2(TelemetrySnapshot::kSpectrumHighHz / TelemetrySnapshot::kSpectrumLowHz);
    const float perHz = static_cast<float>(kFftSize) / sampleRate_;
    for (int i = 0; i < kBins; ++i) {
        const float low = TelemetrySnapshot::kSpectrumLowHz * std::exp2(span * i / kBins) * perHz;
        const float high = TelemetrySnapshot::kSpectrumLowHz * std::exp2(span * (i + 1) / kBins) * perHz;
        const size_t from = static_cast<size_t>(low), to = std::max(from + 1, static_cast<size_t>(std::ceil(high)));
        float mag = 0.0f;
        for (size_t k = from; k < to && k < kFftSize / 2; ++k) mag = std::max(mag, std::abs(buf[k]) * 4.0f / kFftSize);
        const float value = std::clamp(1.0f + std::log10(std::max(mag, 1e-6f)) * 20.0f / 66.0f, 0.0f, 1.0f);
        spectrum_[i] += (value > spectrum_[i] ? 0.6f : 0.15f) * (value - spectrum_[i]);
    }
    shot.spectrumBins = spectrum_;
    if (!isRealtimeRunning()) {
        shot.listener = listener_;
        shot.pillarFreqsHz = currentPillarFreqs_;
        shot.lab = lab_.view();
    }
    return shot;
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
    FlushDenormals guard;
    acoustics_.reset();
    const uint32_t totalFrames = static_cast<uint32_t>(std::max(0.5f, durationSec) * static_cast<float>(sampleRate_));
    outStereoIR.assign(static_cast<size_t>(totalFrames) * 2, 0.0f);

    std::array<float, kTick> dry{}, wetL, wetR;
    dry[0] = 1.0f;
    for (uint32_t done = 0; done < totalFrames;) {
        const int n = static_cast<int>(std::min(kTick, totalFrames - done));
        TempleAcoustics3D::Bus bus;
        bus.clear();
        acoustics_.feedSource(0, dry.data(), n, sourcePos, listener_, bus);
        acoustics_.processLateField(bus, n, listener_, wetL.data(), wetR.data());
        for (int i = 0; i < n; ++i) {
            outStereoIR[(done + i) * 2] = std::clamp(bus.ownL[i] + wetL[i], -1.0f, 1.0f);
            outStereoIR[(done + i) * 2 + 1] = std::clamp(bus.ownR[i] + wetR[i], -1.0f, 1.0f);
        }
        dry[0] = 0.0f;
        done += n;
    }
    acoustics_.reset();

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
