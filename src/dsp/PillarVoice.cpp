#include "dsp/PillarVoice.h"

#include <algorithm>
#include <cmath>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
}

void PillarVoice::configure(const PillarSpec& spec, float sampleRate) {
    sampleRate_ = std::max(8000.0f, sampleRate);
    symmetryFold_ = spec.symmetryFold;
    instrument_ = spec.instrument;
    seed_ = 0x9E3779B9u ^ static_cast<uint32_t>(spec.id * 2654435761u);
    buildProfileWavetable(spec.profileRadius);
    setFrequency(spec.baseHzAt440);
    silence();
}

void PillarVoice::setFrequency(float freqHz) {
    freqHz_ = std::clamp(freqHz, 20.0f, sampleRate_ * 0.42f);
    updateModalCoefficients();
}

void PillarVoice::setInstrument(InstrumentType type) {
    if (type != instrument_) silence();
    instrument_ = type;
    updateModalCoefficients();
}

void PillarVoice::setParams(const VoiceParams& params) {
    params_ = params;
    updateModalCoefficients();
}

void PillarVoice::silence() {
    phase_ = vibPhase_ = breathPhase_ = smoothAmp_ = 0.0f;
    rngState_ = seed_;
    for (auto& m : modes_) {
        m.re = 0.0f;
        m.im = 0.0f;
    }
    strikeEnv_ = 0.0f;
    sustainEnv_ = 0.0f;
    sympatheticLevel_ = 0.0f;
    envLevel_ = 0.0f;
    lastOut_ = 0.0f;
    prevOut_ = 0.0f;
    noiseLp_ = 0.0f;
}

void PillarVoice::buildProfileWavetable(const std::array<float, kVerticalTiers>& profile) {
    // Trace up left silhouette (0..63) and back down negated right silhouette (63..0)
    // matching wiWXbNTD-w4's pillar-on-its-side wavetable conversion
    float mean = 0.0f;
    for (int i = 0; i < kWavetableSize; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(kWavetableSize);
        float val = 0.0f;
        if (u < 0.5f) {
            float idxF = u * 2.0f * static_cast<float>(kVerticalTiers - 1);
            int i0 = std::clamp(static_cast<int>(idxF), 0, kVerticalTiers - 2);
            float frac = idxF - static_cast<float>(i0);
            val = profile[i0] * (1.0f - frac) + profile[i0 + 1] * frac;
        } else {
            float idxF = (1.0f - (u - 0.5f) * 2.0f) * static_cast<float>(kVerticalTiers - 1);
            int i0 = std::clamp(static_cast<int>(idxF), 0, kVerticalTiers - 2);
            float frac = idxF - static_cast<float>(i0);
            val = -(profile[i0] * (1.0f - frac) + profile[i0 + 1] * frac);
        }
        wavetable_[i] = val;
        mean += val;
    }
    mean /= static_cast<float>(kWavetableSize);
    float peak = 1e-6f;
    for (float& v : wavetable_) {
        v -= mean;
        peak = std::max(peak, std::abs(v));
    }
    for (float& v : wavetable_) {
        v /= peak;
    }
}

void PillarVoice::updateModalCoefficients() {
    // A soft air column needs time to speak. Mallets need a short, pitched attack
    // and space between fast notes. Compute the time constants off the sample loop.
    bool flute = instrument_ == InstrumentType::BansuriFlute;
    bool glass = instrument_ == InstrumentType::GlassMallet;
    float attack = flute ? 0.025f : (instrument_ == InstrumentType::BreathDrone ? 0.16f : 0.008f);
    float release = flute ? 0.55f : (glass ? 0.32f : 2.8f);
    attackCoeff_ = 1.0f - std::exp(-1.0f / (attack * sampleRate_));
    sustainDecay_ = std::exp(-1.0f / (std::max(0.08f, release * params_.decayScale) * sampleRate_));
    strikeDecay_ = std::exp(-1.0f / (0.18f * sampleRate_));
    sympatheticDecay_ = std::exp(-1.0f / (0.35f * sampleRate_));
    // Classic temple bell partials blended with chloritic schist stone bar/cylinder partials
    static const float kBellRatios[kNumModes] = {
        0.50f, 1.00f, 1.183f, 1.506f, 2.00f, 2.514f, 2.662f, 3.011f
    };
    static const float kStoneRatios[kNumModes] = {
        1.00f, 1.003f, 2.01f, 2.756f, 3.89f, 5.404f, 6.72f, 8.933f
    };
    static const float kModeGains[kNumModes] = {
        0.22f, 1.00f, 0.42f, 0.36f, 0.32f, 0.18f, 0.14f, 0.10f
    };
    static const float kModeDecaysSec[kNumModes] = {
        6.5f, 5.2f, 3.8f, 3.1f, 2.4f, 1.7f, 1.3f, 0.9f
    };
    // A pair of close fundamentals and progressively shorter upper partials.
    // The pillar's folds color the overtone spacing as they do for the bells.
    static const float glassRatios[] = {1.003f, 1.0f, 2.0f, 3.01f, 4.12f, 5.43f, 6.8f, 8.2f};
    static const float glassGains[] = {0.25f, 1.0f, 0.34f, 0.18f, 0.21f, 0.10f, 0.07f, 0.045f};
    static const float glassTimes[] = {1.6f, 2.25f, 0.86f, 0.55f, 0.34f, 0.19f, 0.12f, 0.08f};

    const float morph = std::clamp(params_.stoneMorph, 0.0f, 1.0f);
    // Higher flute count (64-point fluted star) adds delicate harmonic shimmer
    const float fluteShimmer = (symmetryFold_ >= 64) ? 1.015f :
                               (symmetryFold_ >= 16) ? 1.007f : 1.0f;

    for (int k = 0; k < kNumModes; ++k) {
        float ratio = kBellRatios[k] * (1.0f - morph) + kStoneRatios[k] * morph;
        if (glass) ratio = 4.0f * glassRatios[k];
        if (k >= 2) ratio *= fluteShimmer;
        float f = freqHz_ * ratio;
        if (f >= sampleRate_ * 0.45f) {
            modes_[k].gain = 0.0f;
            modes_[k].cosW = 1.0f;
            modes_[k].sinW = 0.0f;
            modes_[k].decay = 0.0f;
            continue;
        }
        float w = kTwoPi * f / sampleRate_;
        modes_[k].cosW = std::cos(w);
        modes_[k].sinW = std::sin(w);
        float t60 = std::max(0.15f, kModeDecaysSec[k] * params_.decayScale * (1.0f - 0.35f * morph));
        if (glass) t60 = std::max(0.04f, glassTimes[k] * params_.decayScale);
        modes_[k].decay = std::exp(-6.907755f / (t60 * sampleRate_));
        modes_[k].gain = kModeGains[k] * (k >= 4 && symmetryFold_ >= 64 ? 1.35f : 1.0f);
        if (glass) modes_[k].gain = glassGains[k];
    }
}

void PillarVoice::strike(float velocity) {
    if (velocity <= 0.0f) return;
    float v = std::min(velocity, 1.5f);
    strikeEnv_ = std::min(1.5f, strikeEnv_ + v);
    sustainEnv_ = std::max(sustainEnv_, v);

    // Excite all modal oscillators with velocity-weighted initial energy
    for (int k = 0; k < kNumModes; ++k) {
        if (modes_[k].gain <= 0.0f) continue;
        if (instrument_ == InstrumentType::GlassMallet) {
            // Start at a zero crossing. Stronger strikes bring out the glassy top end.
            modes_[k].im -= v * modes_[k].gain * (k >= 2 ? 0.18f + 0.42f * v : 0.55f);
        } else {
            modes_[k].im -= v * modes_[k].gain * 0.42f;
        }
    }
}

void PillarVoice::exciteSympathetic(float energy, float /*incomingHz*/) {
    float e = std::clamp(energy, 0.0f, 1.0f);
    sympatheticLevel_ = std::min(1.0f, sympatheticLevel_ + e * 0.08f);
    // Gently pump fundamental & 2nd mode of the modal bank
    modes_[1].re += e * 0.0025f;
    modes_[4].re += e * 0.0008f;
}

float PillarVoice::nextNoise() {
    // Fast xorshift32 in [-1, 1]
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return (static_cast<float>(x & 0x00FFFFFFu) / 8388608.0f) - 1.0f;
}

float PillarVoice::processSample() {
    if (!isActive()) return 0.0f;
    // Decay global envelopes & sympathetic coupling
    strikeEnv_ *= strikeDecay_;
    sustainEnv_ *= sustainDecay_;
    sympatheticLevel_ *= sympatheticDecay_;
    if (strikeEnv_ < 1e-7f) strikeEnv_ = 0.0f;
    if (sustainEnv_ < 1e-5f) sustainEnv_ = 0.0f;
    if (sympatheticLevel_ < 1e-7f) sympatheticLevel_ = 0.0f;

    float activeAmp = std::max(sustainEnv_, sympatheticLevel_);
    smoothAmp_ += attackCoeff_ * (activeAmp - smoothAmp_);
    if (smoothAmp_ < 1e-8f) smoothAmp_ = 0.0f;
    float out = 0.0f;

    // Always advance modal bank so ModalBell & sympathetic resonance stay coherent
    float modalSum = 0.0f;
    for (int k = 0; k < kNumModes; ++k) {
        auto& m = modes_[k];
        float nr = (m.re * m.cosW - m.im * m.sinW) * m.decay;
        float ni = (m.re * m.sinW + m.im * m.cosW) * m.decay;
        // Flush denormals
        if (std::abs(nr) < 1e-12f) nr = 0.0f;
        if (std::abs(ni) < 1e-12f) ni = 0.0f;
        m.re = nr;
        m.im = ni;
        modalSum += nr;
    }

    if (instrument_ == InstrumentType::GlassMallet) {
        out = modalSum;
    } else if (instrument_ == InstrumentType::ModalBell) {
        // Subtle held breath halo between strikes (10.5s period from b9oUbD2plA4)
        breathPhase_ += kTwoPi / (std::max(1.0f, params_.breathPeriodSec) * sampleRate_);
        if (breathPhase_ >= kTwoPi) breathPhase_ -= kTwoPi;
        float breathLfo = 0.5f + 0.5f * std::sin(breathPhase_);

        phase_ += kTwoPi * freqHz_ / sampleRate_;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;
        float halo = std::sin(phase_) * sustainEnv_ * (0.08f + 0.08f * breathLfo);
        out = modalSum * 0.65f + halo;
    } else if (instrument_ == InstrumentType::BansuriFlute) {
        // Bansuri flute: +2 octaves default, breathy chiff + warm odd/even balance + 5.2Hz vibrato
        float octMult = std::pow(2.0f, static_cast<float>(params_.fluteOctaveShift));
        float fluteHz = std::min(freqHz_ * octMult, sampleRate_ * 0.40f);
        vibPhase_ += kTwoPi * 5.2f / sampleRate_;
        if (vibPhase_ >= kTwoPi) vibPhase_ -= kTwoPi;
        // A brief under-pitch at the attack settles as the air column speaks.
        float vib = 1.0f + 0.005f * std::sin(vibPhase_) - 0.022f * strikeEnv_ * strikeEnv_;

        phase_ += kTwoPi * fluteHz * vib / sampleRate_;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;

        float n = nextNoise();
        noiseLp_ = noiseLp_ + 0.18f * (n - noiseLp_);
        float jetBreath = noiseLp_ * (0.085f * activeAmp + 0.28f * strikeEnv_);

        // Soft nonlinear air-jet saturation
        float raw = std::sin(phase_) + 0.32f * std::sin(2.0f * phase_) + 0.11f * std::sin(3.0f * phase_);
        out = std::tanh((raw * 0.72f + jetBreath) * (0.8f + 0.4f * smoothAmp_)) * smoothAmp_ * 0.72f;
    } else if (instrument_ == InstrumentType::PipeOrgan) {
        // 42-pipe temple organ (tallest pipe 2.5m = C#2)
        phase_ += kTwoPi * freqHz_ / sampleRate_;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;
        float n = nextNoise();
        noiseLp_ = noiseLp_ + 0.12f * (n - noiseLp_);
        float chiff = noiseLp_ * strikeEnv_ * 0.25f;

        float sum = 0.0f;
        const float hWeights[6] = {1.0f, 0.58f, 0.38f, 0.24f, 0.15f, 0.09f};
        for (int h = 0; h < 6; ++h) {
            if (freqHz_ * static_cast<float>(h + 1) < sampleRate_ * 0.44f) {
                sum += hWeights[h] * std::sin(phase_ * static_cast<float>(h + 1));
            }
        }
        out = (sum * 0.28f + chiff) * smoothAmp_;
    } else if (instrument_ == InstrumentType::RubbedStone) {
        // 64-groove rubbed pillar friction model exciting modal resonators
        float grooveRate = std::max(8.0f, static_cast<float>(symmetryFold_)) * 0.6f;
        vibPhase_ += kTwoPi * grooveRate / sampleRate_;
        if (vibPhase_ >= kTwoPi) vibPhase_ -= kTwoPi;
        float friction = (0.5f + 0.5f * std::sin(vibPhase_)) * nextNoise() * activeAmp * 0.015f;
        modes_[1].re += friction;
        modes_[2].re += friction * 0.7f;
        modes_[4].re += friction * 0.5f;
        out = modalSum * 0.85f;
    } else if (instrument_ == InstrumentType::ProfileWavetable) {
        // Pillar silhouette turned on its side as a single-cycle waveform
        phase_ += freqHz_ / sampleRate_;
        if (phase_ >= 1.0f) phase_ -= std::floor(phase_);
        float idxF = phase_ * static_cast<float>(kWavetableSize);
        int i0 = static_cast<int>(idxF) % kWavetableSize;
        int i1 = (i0 + 1) % kWavetableSize;
        float frac = idxF - std::floor(idxF);
        float sample = wavetable_[i0] * (1.0f - frac) + wavetable_[i1] * frac;
        // Gentle 1-pole anti-harshness filter
        prevOut_ = prevOut_ + 0.35f * (sample - prevOut_);
        out = prevOut_ * smoothAmp_ * 0.55f;
    } else if (instrument_ == InstrumentType::BreathDrone) {
        // Slow 10.5s breathing meditative stone drone
        breathPhase_ += kTwoPi / (std::max(1.0f, params_.breathPeriodSec) * sampleRate_);
        if (breathPhase_ >= kTwoPi) breathPhase_ -= kTwoPi;
        float breath = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(breathPhase_));

        phase_ += kTwoPi * freqHz_ / sampleRate_;
        if (phase_ >= kTwoPi) phase_ -= kTwoPi;
        float drone = std::sin(phase_) + 0.30f * std::sin(2.0f * phase_) + 0.14f * std::sin(3.0f * phase_);
        out = drone * 0.32f * breath * smoothAmp_;
    }

    lastOut_ = out;
    // Track smooth visual envelope
    float absOut = std::abs(out);
    float coeff = (absOut > envLevel_) ? 0.02f : 0.0005f;
    envLevel_ += coeff * (absOut - envLevel_);
    if (envLevel_ < 1e-7f) envLevel_ = 0.0f;

    return out;
}

} // namespace temple
