#include "dsp/PillarVoice.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <xmmintrin.h>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
// About -110 dB. Anything quieter is inaudible and only costs time.
constexpr float kSilent = 3e-6f;

bool usesModes(InstrumentType t) {
    return t == InstrumentType::ModalBell || t == InstrumentType::GlassMallet ||
           t == InstrumentType::RubbedStone || t == InstrumentType::TempleDrum;
}
}

void PillarVoice::prepare(float sampleRate) {
    sampleRate_ = std::max(8000.0f, sampleRate);
    string_.assign(static_cast<size_t>(sampleRate_ / 20.0f) + 8, 0.0f);
    declick_ = 0.0f;
    silence();
}

void PillarVoice::assign(const Stone& stone) {
    // Fade from the last sample if the voice was still ringing for somebody else.
    const float last = isActive() ? lastOut_ : 0.0f;
    symmetryFold_ = stone.symmetryFold;
    hanging_ = stone.hanging;
    instrument_ = stone.instrument;
    wave_ = stone.wave;
    seed_ = 0x9E3779B9u ^ static_cast<uint32_t>(stone.seed * 2654435761u);
    silence();
    declick_ = last;
    envLevel_ = std::abs(last);
    setFrequency(stone.hz, stone.humHz);
}

void PillarVoice::configure(const PillarSpec& spec, float sampleRate) {
    prepare(sampleRate);
    ownWave_ = carvedWave(spec.profileRadius);
    assign({static_cast<uint32_t>(spec.id), spec.symmetryFold, spec.hanging, spec.instrument, ownWave_.data(),
            spec.baseHzAt440, spec.baseHzAt440 * kHangingHum});
}

void PillarVoice::setFrequency(float freqHz, float humHz) {
    freqHz_ = std::clamp(freqHz, 20.0f, sampleRate_ * 0.42f);
    humHz_ = humHz > 0.0f ? humHz : freqHz_ * kHangingHum;
    updateModalCoefficients();
}

void PillarVoice::setInstrument(InstrumentType type) {
    if (type != instrument_) {
        // Fade from the last sample instead of cutting a ringing voice.
        const float last = lastOut_;
        silence();
        declick_ = last;
        envLevel_ = std::abs(last);
    }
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
    re_.fill(0.0f);
    im_.fill(0.0f);
    std::fill(string_.begin(), string_.end(), 0.0f);
    stringPos_ = pluckLeft_ = 0;
    stringLp_ = pluckGain_ = 0.0f;
    strikeEnv_ = sustainEnv_ = sympatheticLevel_ = bloom_ = 0.0f;
    tapEnv_ = tapLp_ = 0.0f;
    envLevel_ = lastOut_ = prevOut_ = noiseLp_ = declick_ = 0.0f;
}

std::vector<float> PillarVoice::carvedWave(const std::array<float, kVerticalTiers>& profile) {
    // Trace up left silhouette (0..63) and back down negated right silhouette (63..0)
    // matching wiWXbNTD-w4's pillar-on-its-side wavetable conversion
    constexpr int N = kWavetableSize;
    std::array<float, N> raw{};
    for (int i = 0; i < N; ++i) {
        float u = static_cast<float>(i) / N;
        float h = (u < 0.5f ? 2.0f * u : 2.0f - 2.0f * u) * (kVerticalTiers - 1);
        int i0 = std::clamp(static_cast<int>(h), 0, kVerticalTiers - 2);
        float r = profile[i0] + (h - i0) * (profile[i0 + 1] - profile[i0]);
        raw[i] = u < 0.5f ? r : -r;
    }
    static const std::array<float, N> kSine = [] {
        std::array<float, N> s{};
        for (int i = 0; i < N; ++i) s[i] = std::sin(kTwoPi * i / N);
        return s;
    }();
    // The outline jumps at floor and ceiling. Rebuild it from its harmonics so that
    // high pillars can drop the ones that would fold back below the Nyquist limit.
    constexpr int kMaxHarmonics = 1 << kWavetableLevels;
    std::array<float, kMaxHarmonics + 1> a{}, b{};
    for (int h = 1; h <= kMaxHarmonics; ++h) {
        for (int i = 0; i < N; ++i) {
            a[h] += raw[i] * kSine[(h * i + N / 4) % N];
            b[h] += raw[i] * kSine[(h * i) % N];
        }
        // Lanczos factors remove the overshoot beside each jump.
        float x = 0.5f * kTwoPi * h / (kMaxHarmonics + 1);
        a[h] *= std::sin(x) / x;
        b[h] *= std::sin(x) / x;
    }
    std::vector<float> wave(static_cast<size_t>(N) * kWavetableLevels, 0.0f);
    float peak = 1e-6f;
    for (int level = 0; level < kWavetableLevels; ++level) {
        float* table = wave.data() + static_cast<size_t>(level) * N;
        for (int h = 1; h <= (kMaxHarmonics >> level); ++h)
            for (int i = 0; i < N; ++i)
                table[i] += a[h] * kSine[(h * i + N / 4) % N] + b[h] * kSine[(h * i) % N];
        if (level == 0)
            for (int i = 0; i < N; ++i) peak = std::max(peak, std::abs(table[i]));
    }
    for (float& v : wave) v /= peak;
    return wave;
}

void PillarVoice::updateModalCoefficients() {
    // A soft air column needs time to speak. Mallets need a short, pitched attack
    // and space between fast notes. Compute the time constants off the sample loop.
    const bool flute = instrument_ == InstrumentType::BansuriFlute;
    const bool glass = instrument_ == InstrumentType::GlassMallet;
    const bool drum = instrument_ == InstrumentType::TempleDrum;
    float attack = flute ? 0.025f : (instrument_ == InstrumentType::BreathDrone ? 0.16f : 0.008f);
    float release = flute ? 0.55f : glass ? 0.32f : drum ? 0.16f : 2.8f;
    attackCoeff_ = 1.0f - std::exp(-1.0f / (attack * sampleRate_));
    sustainDecay_ = std::exp(-1.0f / (std::max(0.08f, release * params_.decayScale) * sampleRate_));
    strikeDecay_ = std::exp(-1.0f / (0.18f * sampleRate_));
    sympatheticDecay_ = std::exp(-1.0f / (0.35f * sampleRate_));

    // Classic temple bell partials blended with chloritic schist stone bar/cylinder partials.
    // The last four entries are the slightly detuned twins of modes 1, 2, 4 and 6.
    static const float kBellRatios[8]  = {0.50f, 1.00f, 1.183f, 1.506f, 2.00f, 2.514f, 2.662f, 3.011f};
    static const float kStoneRatios[8] = {1.00f, 1.003f, 2.01f, 2.756f, 3.89f, 5.404f, 6.72f, 8.933f};
    static const float kModeGains[8]   = {0.22f, 1.00f, 0.42f, 0.36f, 0.32f, 0.18f, 0.14f, 0.10f};
    static const float kModeTimes[8]   = {6.5f, 5.2f, 3.8f, 3.1f, 2.4f, 1.7f, 1.3f, 0.9f};
    // A pair of close fundamentals and progressively shorter upper partials.
    // The pillar's folds color the overtone spacing as they do for the bells.
    static const float kGlassRatios[8] = {1.003f, 1.0f, 2.0f, 3.01f, 4.12f, 5.43f, 6.8f, 8.2f};
    static const float kGlassGains[8]  = {0.25f, 1.0f, 0.34f, 0.18f, 0.21f, 0.10f, 0.07f, 0.045f};
    static const float kGlassTimes[8]  = {1.6f, 2.25f, 0.86f, 0.55f, 0.34f, 0.19f, 0.12f, 0.08f};
    // The loaded skin of a mridangam rings in whole-number ratios (C. V. Raman, 1934).
    static const float kDrumRatios[8]  = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 2.98f, 6.1f, 7.3f};
    static const float kDrumGains[8]   = {1.0f, 0.75f, 0.42f, 0.26f, 0.16f, 0.12f, 0.07f, 0.05f};
    static const float kDrumTimes[8]   = {0.85f, 0.75f, 0.52f, 0.36f, 0.26f, 0.18f, 0.12f, 0.09f};
    static const int kTwin[4] = {1, 2, 4, 6};

    const float morph = std::clamp(params_.stoneMorph, 0.0f, 1.0f);
    const float shimmer = std::clamp(params_.shimmer, 0.0f, 1.0f);
    // Higher flute count (64-point fluted star) adds delicate harmonic shimmer
    hum_ = hangs();
    const float folds = (symmetryFold_ >= 64) ? 1.015f : (symmetryFold_ >= 16) ? 1.007f : 1.0f;

    for (int k = 0; k < kNumModes; ++k) {
        const int j = k < 8 ? k : kTwin[k - 8];
        float ratio = kBellRatios[j] * (1.0f - morph) + kStoneRatios[j] * morph;
        float gain = kModeGains[j] * (j >= 4 && symmetryFold_ >= 64 ? 1.35f : 1.0f);
        float t60 = std::max(0.15f, kModeTimes[j] * params_.decayScale * (1.0f - 0.35f * morph));
        if (glass) {
            ratio = 4.0f * kGlassRatios[j];
            gain = kGlassGains[j];
            t60 = std::max(0.04f, kGlassTimes[j] * params_.decayScale);
        } else if (drum) {
            ratio = kDrumRatios[j];
            gain = kDrumGains[j];
            t60 = std::max(0.05f, kDrumTimes[j] * params_.decayScale);
        }
        if (j >= 2 && !drum) ratio *= folds;
        float f = freqHz_ * ratio;
        // A carved shaft never has two identical sides. Share each energy between a pair
        // of modes a few tenths of a hertz apart so the tone breathes as it fades.
        const bool paired = j == 1 || j == 2 || j == 4 || j == 6;
        if (k >= 8) {
            f += 0.35f + 0.0035f * f * (0.4f + 0.2f * (j % 3));
            gain *= drum ? 0.0f : 0.5f * shimmer;
            t60 *= 0.93f;
        } else if (paired && !drum) {
            gain *= 1.0f - 0.35f * shimmer;
        }
        if (hum_) {
            if (k == 0) {
                // The shaft swings from its one fixed end, slowly and for a long time.
                f = humHz_;
                gain = 1.15f;
                t60 = 7.0f * params_.decayScale;
            } else if (j == 1) {
                f *= kHangingFirst;
            }
            // A flute or a string has no stone modes of its own. Only the hum joins in.
            if (k > 0 && !usesModes(instrument_)) gain = 0.0f;
        }
        ratio_[k] = f / freqHz_;
        if (f >= sampleRate_ * 0.45f || gain == 0.0f) {
            gain_[k] = stepRe_[k] = stepIm_[k] = 0.0f;
            continue;
        }
        const float w = kTwoPi * f / sampleRate_;
        const float decay = std::exp(-6.907755f / (t60 * sampleRate_));
        stepRe_[k] = std::cos(w) * decay;
        stepIm_[k] = std::sin(w) * decay;
        gain_[k] = gain;
    }

    // String loop: one period of delay, minus what the damping filter already adds.
    const float bright = std::clamp(params_.hardness, 0.0f, 1.0f);
    stringDamp_ = 0.42f - 0.30f * bright;
    stringDelay_ = std::clamp(sampleRate_ / freqHz_ - stringDamp_ / (1.0f - stringDamp_), 2.0f,
                              static_cast<float>(string_.size()) - 3.0f);
    stringLoss_ = std::pow(10.0f, -3.0f / (freqHz_ * std::max(0.2f, 5.5f * params_.decayScale)));
}

void PillarVoice::exciteModes(float v, float brightness, float height) {
    // A soft or slow mallet stays in contact longer, which mutes partials above
    // the reciprocal of the contact time.
    const float corner = 1.6f + 9.0f * brightness * brightness;
    const bool glass = instrument_ == InstrumentType::GlassMallet;
    const float top = glass ? 4.0f : 1.0f;
    for (int k = 0; k < kNumModes; ++k) {
        const float r = ratio_[k] / (top * corner);
        const float contact = (1.0f + 1.0f / (corner * corner)) / (1.0f + r * r);
        float place = 1.0f;
        if (hum_ && k == 0) {
            // The free foot swings widest and the ceiling holds the top still.
            const float down = height < 0.0f ? 0.7f : 1.0f - height;
            place = down * down * (1.5f - 0.5f * down);
        } else if (height >= 0.0f && ratio_[k] > 1.5f * top) {
            // A stroke near a node of an overtone leaves that overtone out.
            const int j = k < 8 ? k : k - 6;
            place = 0.45f + 0.65f * std::abs(std::sin(0.5f * kTwoPi * j * (0.08f + 0.84f * height)));
        }
        // Start at a zero crossing.
        im_[k] -= v * gain_[k] * place * std::min(1.0f, contact) * (glass ? 0.55f : 0.46f);
    }
}

void PillarVoice::strike(float velocity, float height) {
    if (velocity <= 0.0f) return;
    const float v = std::min(velocity, 1.5f);
    const float brightness = std::clamp(params_.hardness + 0.45f * (v - 0.6f), 0.05f, 1.0f);
    strikeEnv_ = std::min(1.5f, strikeEnv_ + v);
    sustainEnv_ = std::max(sustainEnv_, v);
    // Rubbing starts with a scrape, not a full stroke.
    if (usesModes(instrument_) || hum_)
        exciteModes(instrument_ == InstrumentType::RubbedStone ? 0.3f * v : v, brightness, height);
    if (instrument_ == InstrumentType::ModalBell || instrument_ == InstrumentType::GlassMallet ||
        instrument_ == InstrumentType::TempleDrum) {
        const bool drum = instrument_ == InstrumentType::TempleDrum;
        tapEnv_ = std::min(1.0f, tapEnv_ + v * (drum ? 0.42f : 0.10f + 0.16f * brightness));
        tapColor_ = 0.10f + 0.55f * brightness;
        tapDecay_ = std::exp(-1.0f / ((drum ? 0.011f : 0.0045f) * sampleRate_));
    }
    if (instrument_ == InstrumentType::TempleDrum) {
        phase_ = 0.0f;
        vibPhase_ = v; // Loose skin right after the stroke
    }
    if (instrument_ == InstrumentType::PluckedString) {
        pluckLeft_ = static_cast<int>(stringDelay_);
        pluckGain_ = 0.85f * v;
        tapColor_ = 0.12f + 0.7f * brightness;
        tapLp_ = 0.0f;
    }
}

void PillarVoice::exciteSympathetic(float energy, float seconds) {
    const float e = std::clamp(energy, 0.0f, 1.0f);
    sympatheticLevel_ = std::min(1.0f, sympatheticLevel_ + 2.0f * e * seconds);
    bloom(0.25f * e * seconds);
}

void PillarVoice::bloom(float amount) {
    bloom_ = std::min(0.5f, bloom_ + amount);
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

void PillarVoice::renderModes(float* out, int count) {
    __m128 re[3], im[3], c[3], s[3];
    for (int i = 0; i < 3; ++i) {
        re[i] = _mm_load_ps(re_.data() + 4 * i);
        im[i] = _mm_load_ps(im_.data() + 4 * i);
        c[i] = _mm_load_ps(stepRe_.data() + 4 * i);
        s[i] = _mm_load_ps(stepIm_.data() + 4 * i);
    }
    for (int n = 0; n < count; ++n) {
        __m128 sum = _mm_setzero_ps();
        for (int i = 0; i < 3; ++i) {
            const __m128 nr = _mm_sub_ps(_mm_mul_ps(re[i], c[i]), _mm_mul_ps(im[i], s[i]));
            im[i] = _mm_add_ps(_mm_mul_ps(re[i], s[i]), _mm_mul_ps(im[i], c[i]));
            re[i] = nr;
            sum = _mm_add_ps(sum, nr);
        }
        alignas(16) float lane[4];
        _mm_store_ps(lane, sum);
        out[n] = (lane[0] + lane[1]) + (lane[2] + lane[3]);
    }
    for (int i = 0; i < 3; ++i) {
        _mm_store_ps(re_.data() + 4 * i, re[i]);
        _mm_store_ps(im_.data() + 4 * i, im[i]);
    }
}

void PillarVoice::processBlock(float* out, int count) {
    if (!isActive()) {
        std::fill_n(out, count, 0.0f);
        return;
    }
    const bool modal = usesModes(instrument_);
    const float dt = 1.0f / sampleRate_;
    auto advance = [](float& phase, float step) {
        phase += step;
        if (phase >= kTwoPi) phase -= kTwoPi;
    };
    auto tapNoise = [&] {
        if (tapEnv_ < 1e-5f) return 0.0f;
        tapEnv_ *= tapDecay_;
        tapLp_ += tapColor_ * (nextNoise() - tapLp_);
        return tapLp_ * tapEnv_;
    };
    // Fast path: nothing feeds the bank during this block, so run it in one go.
    const bool ringing = modal && instrument_ != InstrumentType::RubbedStone && bloom_ <= 0.0f;
    const bool hum = hum_ && !modal;
    if (ringing || hum) renderModes(out, count);

    for (int n = 0; n < count; ++n) {
        strikeEnv_ *= strikeDecay_;
        sustainEnv_ *= sustainDecay_;
        sympatheticLevel_ *= sympatheticDecay_;
        if (bloom_ > 0.0f) {
            // The neighbour's sound swells over roughly a tenth of a second.
            const float pour = bloom_ * (9.0f * dt);
            bloom_ -= pour;
            if (bloom_ < 1e-5f) bloom_ = 0.0f;
            if (modal) {
                const float push = pour * 2.2f;
                re_[1] += re_[1] >= 0.0f ? push : -push;
            }
            sympatheticLevel_ = std::min(1.0f, sympatheticLevel_ + pour * 1.5f);
        }
        const float activeAmp = std::max(sustainEnv_, sympatheticLevel_);
        smoothAmp_ += attackCoeff_ * (activeAmp - smoothAmp_);
        float y = 0.0f;

        switch (instrument_) {
        case InstrumentType::GlassMallet:
            if (ringing) y = out[n]; else renderModes(&y, 1);
            y += 0.5f * tapNoise();
            break;
        case InstrumentType::ModalBell: {
            if (ringing) y = out[n]; else renderModes(&y, 1);
            // Subtle held breath halo between strikes (10.5s period from b9oUbD2plA4)
            advance(breathPhase_, kTwoPi * dt / std::max(1.0f, params_.breathPeriodSec));
            advance(phase_, kTwoPi * freqHz_ * dt);
            const float breath = 0.5f + 0.5f * std::sin(breathPhase_);
            y = y * 0.65f + std::sin(phase_) * smoothAmp_ * (0.08f + 0.08f * breath) + 0.6f * tapNoise();
            break;
        }
        case InstrumentType::TempleDrum: {
            if (ringing) y = out[n]; else renderModes(&y, 1);
            // The skin tightens within a few milliseconds of the stroke.
            vibPhase_ -= vibPhase_ * (dt / 0.016f);
            advance(phase_, kTwoPi * freqHz_ * (1.0f + 1.4f * vibPhase_) * dt);
            y = y * 0.62f + std::sin(phase_) * strikeEnv_ * strikeEnv_ * 0.42f + 1.5f * tapNoise();
            break;
        }
        case InstrumentType::BansuriFlute: {
            // Bansuri flute: +2 octaves default, breathy chiff + warm odd/even balance + 5.2Hz vibrato
            static const float kOctaves[4] = {1.0f, 2.0f, 4.0f, 8.0f};
            const float hz = std::min(freqHz_ * kOctaves[std::clamp(params_.fluteOctaveShift, 0, 3)],
                                      sampleRate_ * 0.14f);
            advance(vibPhase_, kTwoPi * 5.2f * dt);
            // Vibrato grows after the attack. A brief under-pitch settles as the air column speaks.
            const float depth = 0.0055f * std::max(0.0f, 1.0f - strikeEnv_);
            const float vib = 1.0f + depth * std::sin(vibPhase_) - 0.022f * strikeEnv_ * strikeEnv_;
            advance(phase_, kTwoPi * hz * vib * dt);
            noiseLp_ += 0.18f * (nextNoise() - noiseLp_);
            const float jet = noiseLp_ * (0.085f * activeAmp + 0.28f * strikeEnv_);
            const float s = std::sin(phase_), c = std::cos(phase_);
            // sin, sin 2x and sin 3x from one evaluation
            const float raw = s + 0.64f * s * c + 0.11f * s * (3.0f - 4.0f * s * s);
            y = std::tanh((raw * 0.72f + jet) * (0.8f + 0.4f * smoothAmp_)) * smoothAmp_ * 0.72f;
            break;
        }
        case InstrumentType::PipeOrgan: {
            // 42-pipe temple organ (tallest pipe 2.5m = C#2)
            static const float kWeights[6] = {1.0f, 0.58f, 0.38f, 0.24f, 0.15f, 0.09f};
            advance(phase_, kTwoPi * freqHz_ * dt);
            noiseLp_ += 0.12f * (nextNoise() - noiseLp_);
            const float two = 2.0f * std::cos(phase_);
            float prev = 0.0f, cur = std::sin(phase_), sum = 0.0f;
            for (int h = 0; h < 6 && freqHz_ * (h + 1) < sampleRate_ * 0.44f; ++h) {
                sum += kWeights[h] * cur;
                const float next = two * cur - prev;
                prev = cur;
                cur = next;
            }
            y = (sum * 0.28f + noiseLp_ * strikeEnv_ * 0.25f) * smoothAmp_;
            break;
        }
        case InstrumentType::RubbedStone: {
            // 64-groove rubbed pillar friction model exciting modal resonators
            const float grooves = std::max(8.0f, static_cast<float>(symmetryFold_)) * 0.6f;
            advance(vibPhase_, kTwoPi * grooves * dt);
            const float friction = (0.5f + 0.5f * std::sin(vibPhase_)) * nextNoise() * activeAmp * 0.015f;
            re_[1] += friction;
            re_[2] += friction * 0.7f;
            re_[4] += friction * 0.5f;
            renderModes(&y, 1);
            y *= 0.85f;
            break;
        }
        case InstrumentType::ProfileWavetable: {
            // Pillar silhouette turned on its side as a single-cycle waveform
            int level = 0;
            while (level < kWavetableLevels - 1 &&
                   freqHz_ * (1 << (kWavetableLevels - level)) > sampleRate_ * 0.45f) ++level;
            if (!wave_) break;
            const float* table = wave_ + static_cast<size_t>(level) * kWavetableSize;
            phase_ += freqHz_ * dt;
            phase_ -= std::floor(phase_);
            const float at = phase_ * kWavetableSize;
            const int i0 = static_cast<int>(at) % kWavetableSize;
            const float frac = at - std::floor(at);
            const float v = table[i0] + frac * (table[(i0 + 1) % kWavetableSize] - table[i0]);
            prevOut_ += 0.35f * (v - prevOut_); // Gentle 1-pole anti-harshness filter
            y = prevOut_ * smoothAmp_ * 0.55f;
            break;
        }
        case InstrumentType::BreathDrone: {
            // Slow 10.5s breathing meditative stone drone
            advance(breathPhase_, kTwoPi * dt / std::max(1.0f, params_.breathPeriodSec));
            advance(phase_, kTwoPi * freqHz_ * dt);
            const float breath = 0.35f + 0.65f * (0.5f + 0.5f * std::sin(breathPhase_));
            const float s = std::sin(phase_), c = std::cos(phase_);
            y = (s + 0.60f * s * c + 0.14f * s * (3.0f - 4.0f * s * s)) * 0.32f * breath * smoothAmp_;
            break;
        }
        case InstrumentType::PluckedString: {
            const int size = static_cast<int>(string_.size());
            float at = static_cast<float>(stringPos_) - stringDelay_;
            if (at < 0.0f) at += size;
            const int i0 = std::min(static_cast<int>(at), size - 1);
            const float a = string_[i0], b = string_[i0 + 1 == size ? 0 : i0 + 1];
            const float wave = a + (at - i0) * (b - a);
            stringLp_ += (1.0f - stringDamp_) * (wave - stringLp_);
            float feed = stringLp_ * stringLoss_;
            if (pluckLeft_ > 0) {
                --pluckLeft_;
                tapLp_ += tapColor_ * (nextNoise() - tapLp_);
                feed += tapLp_ * pluckGain_;
            }
            if (bloom_ > 0.0f) feed += nextNoise() * bloom_ * 0.02f;
            string_[stringPos_] = feed;
            if (++stringPos_ == size) stringPos_ = 0;
            // Subtracting the slow part removes the pluck's offset.
            prevOut_ += 0.004f * (wave - prevOut_);
            y = (wave - prevOut_) * 1.5f;
            break;
        }
        }

        if (hum) y += 0.6f * out[n];
        if (declick_ != 0.0f) {
            y += declick_;
            declick_ *= 0.994f;
            if (std::abs(declick_) < 1e-6f) declick_ = 0.0f;
        }
        out[n] = y;
        const float level = std::abs(y);
        envLevel_ += (level > envLevel_ ? 0.02f : 0.0005f) * (level - envLevel_);
    }
    lastOut_ = out[count - 1];
    if (strikeEnv_ < 1e-6f) strikeEnv_ = 0.0f;
    if (sustainEnv_ < 5e-4f) sustainEnv_ = 0.0f;
    if (sympatheticLevel_ < 1e-6f) sympatheticLevel_ = 0.0f;
    if (envLevel_ < kSilent) {
        envLevel_ = 0.0f;
        if (!isActive()) silence();
    }
}

} // namespace temple
