#include "dsp/TempleAcoustics3D.h"

#include <algorithm>
#include <cmath>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
}

void TempleAcoustics3D::BiquadNotch::configureNotch(float sr, float f0, float q, float depthDb) {
    float A = std::pow(10.0f, depthDb / 40.0f);
    float w0 = kTwoPi * f0 / sr;
    float alpha = std::sin(w0) / (2.0f * q);
    float cosW = std::cos(w0);

    float a0 = 1.0f + alpha / A;
    b0 = (1.0f + alpha * A) / a0;
    b1 = (-2.0f * cosW) / a0;
    b2 = (1.0f - alpha * A) / a0;
    a1 = (-2.0f * cosW) / a0;
    a2 = (1.0f - alpha / A) / a0;
    z1 = z2 = 0.0f;
}

float TempleAcoustics3D::BiquadNotch::process(float x) {
    float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    if (std::abs(z1) < 1e-12f) z1 = 0.0f;
    if (std::abs(z2) < 1e-12f) z2 = 0.0f;
    return y;
}

void TempleAcoustics3D::configure(const RoomGeometry& room, size_t maxSources, float sampleRate) {
    room_ = room;
    sampleRate_ = std::max(8000.0f, sampleRate);
    params_.enableBraggChirp = room.enableBraggChirp;
    params_.enableHelmholtz = room.enableHelmholtzJars;

    // Max propagation distance ~120m => ~0.35s delay line per source (20480 samples at 48kHz)
    size_t srcBufSize = static_cast<size_t>(sampleRate_ * 0.40f) + 64;
    sourceLines_.resize(maxSources);
    for (auto& sl : sourceLines_) {
        sl.buf.assign(srcBufSize, 0.0f);
        sl.writePos = 0;
        sl.lpL = sl.lpR = 0.0f;
    }

    // 8 mutually-prime FDN delay lengths scaled by room mean free path
    const float volume = room_.lengthM * room_.widthM * room_.heightM;
    const float scale = std::clamp(std::cbrt(volume) / 14.0f, 0.55f, 2.2f);
    static const int kBasePrimesMs[kFdnChannels] = {29, 37, 43, 53, 61, 71, 83, 97};
    for (int i = 0; i < kFdnChannels; ++i) {
        size_t len = std::max<size_t>(256, static_cast<size_t>((kBasePrimesMs[i] * 0.001f * scale) * sampleRate_));
        fdn_[i].buf.assign(len, 0.0f);
        fdn_[i].writePos = 0;
        fdn_[i].lpState = 0.0f;
    }
    updateFdnCoefficients();

    // El Castillo 91-step Bragg diffraction grating: riser=0.264m, tread=0.262m, listener 18m from base
    const float d0 = 18.0f;
    const float h0 = 1.6f;
    float maxBraggSec = 0.0f;
    for (int k = 0; k < kBraggSteps; ++k) {
        float dx = d0 + static_cast<float>(k) * 0.262f;
        float dy = static_cast<float>(k) * 0.264f - h0;
        float dist = std::sqrt(dx * dx + dy * dy);
        float tau = (2.0f * dist) / kSpeedOfSound;
        braggDelaysSamples_[k] = tau * sampleRate_;
        maxBraggSec = std::max(maxBraggSec, tau);
    }
    braggBuf_.assign(static_cast<size_t>((maxBraggSec + 0.05f) * sampleRate_), 0.0f);
    braggWrite_ = 0;

    // Suleymaniye Helmholtz clay jars (63 - 250 Hz narrowband damping)
    const float jarFreqs[4] = {78.0f, 118.0f, 168.0f, 228.0f};
    for (int i = 0; i < 4; ++i) {
        helmholtzL_[i].configureNotch(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
        helmholtzR_[i].configureNotch(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
    }
}

void TempleAcoustics3D::setParams(const AcousticsParams& p) {
    params_ = p;
    updateFdnCoefficients();
}

void TempleAcoustics3D::updateFdnCoefficients() {
    float rt60 = std::clamp(room_.targetRT60 * params_.rt60Scale, 0.25f, 18.0f);
    // Stone high-frequency absorption from octaveAbsorption[4..5]
    float hfAlpha = 0.5f * (room_.octaveAbsorption[4] + room_.octaveAbsorption[5]);
    float damp = std::clamp(0.12f + hfAlpha * 5.0f + (room_.openAir ? 0.20f : 0.0f), 0.10f, 0.65f);

    for (int i = 0; i < kFdnChannels; ++i) {
        float delaySec = static_cast<float>(fdn_[i].buf.size()) / sampleRate_;
        // g = 10^(-3 * delaySec / RT60)
        fdn_[i].feedback = std::clamp(std::pow(10.0f, -3.0f * delaySec / rt60), 0.1f, 0.992f);
        fdn_[i].dampCoeff = damp;
    }
}

void TempleAcoustics3D::reset() {
    for (auto& sl : sourceLines_) {
        std::fill(sl.buf.begin(), sl.buf.end(), 0.0f);
        sl.writePos = 0;
        sl.lpL = sl.lpR = 0.0f;
    }
    for (auto& line : fdn_) {
        std::fill(line.buf.begin(), line.buf.end(), 0.0f);
        line.writePos = 0;
        line.lpState = 0.0f;
    }
    std::fill(braggBuf_.begin(), braggBuf_.end(), 0.0f);
    braggWrite_ = 0;
}

float TempleAcoustics3D::readFrac(const std::vector<float>& buf, size_t writePos, float delaySamples) const {
    const size_t n = buf.size();
    float maxDelay = static_cast<float>(n - 2);
    float d = std::clamp(delaySamples, 1.0f, maxDelay);
    float readPos = static_cast<float>(writePos) - d;
    while (readPos < 0.0f) readPos += static_cast<float>(n);
    size_t i0 = static_cast<size_t>(readPos) % n;
    size_t i1 = (i0 + 1) % n;
    float frac = readPos - std::floor(readPos);
    return buf[i0] * (1.0f - frac) + buf[i1] * frac;
}

void TempleAcoustics3D::feedSourceSample(size_t sourceIdx,
                                         float sample,
                                         const Vec3& sourcePos,
                                         const ListenerPose& listener,
                                         float& outDirectL,
                                         float& outDirectR,
                                         float& outReverbSendL,
                                         float& outReverbSendR) {
    if (sourceIdx >= sourceLines_.size()) return;
    auto& sl = sourceLines_[sourceIdx];

    // Write dry sample into source propagation delay line
    sl.buf[sl.writePos] = sample;

    // Vector from listener to source
    float dx = sourcePos.x - listener.pos.x;
    float dy = (sourcePos.y + 1.6f) - listener.pos.y; // Mid-shaft emission point
    float dz = sourcePos.z - listener.pos.z;
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    float clampedDist = std::max(0.35f, dist);

    // Transform into listener local coordinates (forward = +X rotated by yaw, right = +Z rotated by yaw)
    float cosY = std::cos(listener.yawRad);
    float sinY = std::sin(listener.yawRad);
    float localRight = -dx * sinY + dz * cosY;
    float pan = std::clamp(localRight / clampedDist, -1.0f, 1.0f); // -1 = left, +1 = right

    // Direct sound: speed-of-sound propagation delay + binaural ITD (±0.35 ms)
    float baseDelaySamp = (clampedDist / kSpeedOfSound) * sampleRate_;
    float itdSamp = pan * 0.00035f * sampleRate_;
    float sL = readFrac(sl.buf, sl.writePos, baseDelaySamp + std::max(0.0f, itdSamp));
    float sR = readFrac(sl.buf, sl.writePos, baseDelaySamp + std::max(0.0f, -itdSamp));

    // Distance attenuation + head-shadow ILD & gentle lowpass on contralateral ear
    float atten = 1.0f / (1.0f + 0.22f * clampedDist);
    float gainL = atten * std::sqrt(0.5f * (1.0f - pan * 0.72f));
    float gainR = atten * std::sqrt(0.5f * (1.0f + pan * 0.72f));

    // Subtle contralateral head-shadow 1-pole lowpass
    float shadowL = (pan > 0.0f) ? (0.45f + 0.55f * (1.0f - pan)) : 1.0f;
    float shadowR = (pan < 0.0f) ? (0.45f + 0.55f * (1.0f + pan)) : 1.0f;
    sl.lpL += shadowL * (sL - sl.lpL);
    sl.lpR += shadowR * (sR - sl.lpR);

    float dirL = sl.lpL * gainL;
    float dirR = sl.lpR * gainR;

    // 1st-order Image-Source Early Reflections (4 walls + floor + overhead dome focus)
    float earlyL = 0.0f;
    float earlyR = 0.0f;
    if (params_.earlyGain > 1e-4f) {
        const float halfL = room_.lengthM * 0.5f;
        const float halfW = room_.widthM * 0.5f;
        const float wallRefl = room_.openAir ? 0.25f : 0.72f;

        auto addImage = [&](float ix, float iy, float iz, float reflGain) {
            float idx = ix - listener.pos.x;
            float idy = iy - listener.pos.y;
            float idz = iz - listener.pos.z;
            float idist = std::max(0.8f, std::sqrt(idx * idx + idy * idy + idz * idz));
            float s = readFrac(sl.buf, sl.writePos, (idist / kSpeedOfSound) * sampleRate_);
            float g = reflGain / (1.0f + 0.20f * idist);
            float ipan = std::clamp((-idx * sinY + idz * cosY) / idist, -1.0f, 1.0f);
            earlyL += s * g * (0.5f - 0.35f * ipan);
            earlyR += s * g * (0.5f + 0.35f * ipan);
        };

        // 4 stone walls
        addImage( 2.0f * halfL - sourcePos.x, sourcePos.y + 1.6f, sourcePos.z, wallRefl);
        addImage(-2.0f * halfL - sourcePos.x, sourcePos.y + 1.6f, sourcePos.z, wallRefl);
        addImage(sourcePos.x, sourcePos.y + 1.6f,  2.0f * halfW - sourcePos.z, wallRefl);
        addImage(sourcePos.x, sourcePos.y + 1.6f, -2.0f * halfW - sourcePos.z, wallRefl);
        // Stone floor bounce
        addImage(sourcePos.x, -(sourcePos.y + 1.6f), sourcePos.z, 0.55f);

        // Overhead central lotus dome focused reflection (true two-leg path: source -> dome -> listener)
        if (room_.hasDome && params_.domeFocusGain > 1e-4f) {
            float dSrcDome = std::sqrt((sourcePos.x - room_.domeCenter.x) * (sourcePos.x - room_.domeCenter.x) +
                                       ((sourcePos.y + 1.6f) - room_.domeCenter.y) * ((sourcePos.y + 1.6f) - room_.domeCenter.y) +
                                       (sourcePos.z - room_.domeCenter.z) * (sourcePos.z - room_.domeCenter.z));
            float dDomeLis = std::sqrt((listener.pos.x - room_.domeCenter.x) * (listener.pos.x - room_.domeCenter.x) +
                                       (listener.pos.y - room_.domeCenter.y) * (listener.pos.y - room_.domeCenter.y) +
                                       (listener.pos.z - room_.domeCenter.z) * (listener.pos.z - room_.domeCenter.z));
            float domePathDist = std::max(clampedDist + 0.5f, dSrcDome + dDomeLis);
            float sDome = readFrac(sl.buf, sl.writePos, (domePathDist / kSpeedOfSound) * sampleRate_);
            float horizSrc = std::hypot(sourcePos.x - room_.domeCenter.x, sourcePos.z - room_.domeCenter.z);
            float horizLis = std::hypot(listener.pos.x - room_.domeCenter.x, listener.pos.z - room_.domeCenter.z);
            float focusBoost = 1.0f + 1.2f * std::exp(-0.08f * (horizSrc * horizSrc + horizLis * horizLis));
            float gDome = (params_.domeFocusGain * focusBoost) / (1.0f + 0.18f * domePathDist);
            earlyL += sDome * gDome * 0.5f;
            earlyR += sDome * gDome * 0.5f;
        }
    }

    outDirectL += dirL + earlyL * params_.earlyGain;
    outDirectR += dirR + earlyR * params_.earlyGain;

    // Feed late stone FDN reverb
    outReverbSendL += (dirL * 0.65f + earlyL * 0.55f);
    outReverbSendR += (dirR * 0.65f + earlyR * 0.55f);

    sl.writePos = (sl.writePos + 1) % sl.buf.size();
}

void TempleAcoustics3D::processLateField(float sendL, float sendR, float& outWetL, float& outWetR) {
    // Optional El Castillo 91-step Bragg diffraction chirp echo
    float braggOut = 0.0f;
    if (params_.enableBraggChirp && !braggBuf_.empty()) {
        float monoIn = 0.5f * (sendL + sendR);
        braggBuf_[braggWrite_] = monoIn;
        float sum = 0.0f;
        for (int k = 0; k < kBraggSteps; ++k) {
            // Slight air & distance rolloff up the 91 steps
            float stepGain = 1.0f / (1.0f + 0.012f * static_cast<float>(k));
            sum += readFrac(braggBuf_, braggWrite_, braggDelaysSamples_[k]) * stepGain;
        }
        braggOut = sum * 0.085f;
        braggWrite_ = (braggWrite_ + 1) % braggBuf_.size();
    }

    // 8x8 Hadamard Feedback Delay Network (energy-preserving orthogonal mixing)
    std::array<float, kFdnChannels> x{};
    for (int i = 0; i < kFdnChannels; ++i) {
        auto& line = fdn_[i];
        float raw = line.buf[line.writePos];
        // One-pole lowpass damping modeling stone surface absorption
        line.lpState += (1.0f - line.dampCoeff) * (raw - line.lpState);
        if (std::abs(line.lpState) < 1e-12f) line.lpState = 0.0f;
        x[i] = line.lpState * line.feedback;
    }

    // Fast Walsh-Hadamard Transform (8-point, normalized by 1/sqrt(8) = 0.35355339)
    auto butterfly = [](float& a, float& b) {
        float s = a + b;
        float d = a - b;
        a = s;
        b = d;
    };
    std::array<float, kFdnChannels> m = x;
    for (int i = 0; i < 8; i += 2) butterfly(m[i], m[i + 1]);
    for (int i = 0; i < 8; i += 4) {
        butterfly(m[i], m[i + 2]);
        butterfly(m[i + 1], m[i + 3]);
    }
    for (int i = 0; i < 4; ++i) butterfly(m[i], m[i + 4]);

    constexpr float kNorm = 0.35355339f;
    float wetL = 0.0f;
    float wetR = 0.0f;
    for (int i = 0; i < kFdnChannels; ++i) {
        float inSig = (i % 2 == 0) ? sendL : sendR;
        float nextVal = m[i] * kNorm + inSig * 0.58f;
        fdn_[i].buf[fdn_[i].writePos] = nextVal;
        fdn_[i].writePos = (fdn_[i].writePos + 1) % fdn_[i].buf.size();
        if (i % 2 == 0) wetL += x[i];
        else            wetR += x[i];
    }

    wetL = wetL * 0.52f + braggOut;
    wetR = wetR * 0.52f + braggOut;

    // Optional Suleymaniye Helmholtz clay-jar low-frequency damping (63 - 250 Hz)
    if (params_.enableHelmholtz) {
        for (int i = 0; i < 4; ++i) {
            wetL = helmholtzL_[i].process(wetL);
            wetR = helmholtzR_[i].process(wetR);
        }
    }

    outWetL = wetL * params_.reverbWet;
    outWetR = wetR * params_.reverbWet;
}

} // namespace temple
