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
    started_ = false;
    roomMix_ = params_.roomEnabled ? 1.f : 0.f;
    sampleRate_ = std::max(8000.0f, sampleRate);
    params_.enableBraggChirp = room.enableBraggChirp;
    params_.enableHelmholtz = room.enableHelmholtzJars;

    // Max propagation distance ~120m => ~0.35s delay line per source (20480 samples at 48kHz)
    size_t srcBufSize = static_cast<size_t>(sampleRate_ * 0.40f) + 64;
    sourceLines_.resize(maxSources);
    for (auto& sl : sourceLines_) {
        sl.buf.assign(srcBufSize, 0.0f);
        sl.path.valid = false;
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

    // Long enough for the walkable corners of the plaza and the summit.
    braggBuf_.assign(static_cast<size_t>(.45f*sampleRate_),0.f);
    updateChirp({0,1.6f,0});
    braggWrite_ = 0;

    // Suleymaniye Helmholtz clay jars (63 - 250 Hz narrowband damping)
    const float jarFreqs[4] = {78.0f, 118.0f, 168.0f, 228.0f};
    for (int i = 0; i < 4; ++i) {
        helmholtzL_[i].configureNotch(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
        helmholtzR_[i].configureNotch(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
    }
}

void TempleAcoustics3D::updateChirp(Vec3 listener) {
    // Shared reflection of the room send, approximated by a source at the ears.
    chirpListener_=listener;
    for (int k=0; k<kBraggSteps; ++k) {
        float t=float(k)/kBraggSteps;
        float dx=kStairFoot+t*kStairRun-listener.x;
        float dy=t*kStairRise-listener.y;
        float distance=std::sqrt(dx*dx+dy*dy+listener.z*listener.z);
        braggDelaysSamples_[k]=2.f*distance*sampleRate_/kSpeedOfSound;
    }
}

void TempleAcoustics3D::setParams(const AcousticsParams& p) {
    for (auto& sl : sourceLines_) sl.path.valid = false;
    params_ = p;
    if (!started_) roomMix_ = p.roomEnabled ? 1.f : 0.f;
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
    started_ = false;
    roomMix_ = params_.roomEnabled ? 1.f : 0.f;
    for (auto& f : helmholtzL_) f.z1 = f.z2 = 0.0f;
    for (auto& f : helmholtzR_) f.z1 = f.z2 = 0.0f;
    for (auto& sl : sourceLines_) {
        std::fill(sl.buf.begin(), sl.buf.end(), 0.0f);
        sl.path.valid = false;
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
    if (readPos < 0.f) readPos += static_cast<float>(n);
    size_t i0 = static_cast<size_t>(readPos);
    float frac = readPos - static_cast<float>(i0);
    if (i0 >= n) i0 = 0;
    size_t i1 = i0 + 1 == n ? 0 : i0 + 1;
    return buf[i0] * (1.0f - frac) + buf[i1] * frac;
}

void TempleAcoustics3D::updatePath(Path& path, const Vec3& sourcePos, const ListenerPose& listener) {
    path.valid = true;
    path.source = sourcePos;
    path.ears = listener.pos;
    path.yaw = listener.yawRad;
    path.count = 0;
    // Vector from listener to source
    float dx = sourcePos.x - listener.pos.x;
    // Callers supply the actual emission height, including for impulse tests and voice.
    float dy = sourcePos.y - listener.pos.y;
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
    path.delayL = baseDelaySamp + std::max(0.0f, itdSamp);
    path.delayR = baseDelaySamp + std::max(0.0f, -itdSamp);

    // Distance attenuation + head-shadow ILD & gentle lowpass on contralateral ear
    float atten = 1.0f / (1.0f + 0.22f * clampedDist);
    float gainL = atten * std::sqrt(0.5f * (1.0f - pan * 0.72f));
    float gainR = atten * std::sqrt(0.5f * (1.0f + pan * 0.72f));

    // Subtle contralateral head-shadow 1-pole lowpass
    float shadowL = (pan > 0.0f) ? (0.45f + 0.55f * (1.0f - pan)) : 1.0f;
    float shadowR = (pan < 0.0f) ? (0.45f + 0.55f * (1.0f + pan)) : 1.0f;
    // A source behind the listener loses treble at both ears.
    const float rear = std::max(0.f, -(dx*cosY + dz*sinY) / clampedDist);
    const float air = 1.f / (1.f + .015f * clampedDist + .52f * rear);
    path.shadowL = shadowL * air;
    path.shadowR = shadowR * air;
    path.gainL = gainL;
    path.gainR = gainR;
    path.spread = 1.f + .045f * std::min(clampedDist, 16.f);

    if (params_.earlyGain > 1e-4f) {
        const float halfL = room_.lengthM * 0.5f;
        const float halfW = room_.widthM * 0.5f;
        const float wallRefl = room_.openAir ? 0.25f : 0.72f;

        auto addImage = [&](float ix, float iy, float iz, float reflGain) {
            float idx = ix - listener.pos.x;
            float idy = iy - listener.pos.y;
            float idz = iz - listener.pos.z;
            float idist = std::max(0.8f, std::sqrt(idx * idx + idy * idy + idz * idz));
            float g = reflGain / (1.0f + 0.20f * idist);
            float ipan = std::clamp((-idx * sinY + idz * cosY) / idist, -1.0f, 1.0f);
            path.echoes[path.count++] = {(idist / kSpeedOfSound) * sampleRate_,
                                          g*(.5f-.35f*ipan), g*(.5f+.35f*ipan)};
        };

        // 4 stone walls
        addImage( 2.0f * halfL - sourcePos.x, sourcePos.y, sourcePos.z, wallRefl);
        addImage(-2.0f * halfL - sourcePos.x, sourcePos.y, sourcePos.z, wallRefl);
        addImage(sourcePos.x, sourcePos.y,  2.0f * halfW - sourcePos.z, wallRefl);
        addImage(sourcePos.x, sourcePos.y, -2.0f * halfW - sourcePos.z, wallRefl);
        // Stone floor bounce
        addImage(sourcePos.x, -sourcePos.y, sourcePos.z, 0.55f);

        if (!room_.openAir)
            addImage(sourcePos.x, 2.f * room_.heightM - sourcePos.y, sourcePos.z, .63f);

        // Each canopy contributes a path via its own spring centre.
        if (room_.hasDome && params_.domeFocusGain > 1e-4f) {
            auto reflectDome = [&](Vec3 center) {
                auto horizontal2 = [&](Vec3 p) {
                    const float dx = p.x-center.x, dz = p.z-center.z;
                    return dx*dx + dz*dz;
                };
                const float a = horizontal2(sourcePos), b = horizontal2(listener.pos);
                const float dy = center.y-sourcePos.y, ey = center.y-listener.pos.y;
                float distance = std::max(clampedDist+.5f, std::sqrt(a+dy*dy)+std::sqrt(b+ey*ey));
                float focus = 1.f + 1.2f * std::exp(-.08f * (a+b));
                float gain = .5f * params_.domeFocusGain * focus / (1.f+.18f*distance);
                path.echoes[path.count++] = {(distance / kSpeedOfSound) * sampleRate_,gain,gain};
            };
            Vec3 center = room_.domeCenter;
            reflectDome(center);
            if (room_.mirrorDomeAcrossZ) {
                center.z = -center.z;
                reflectDome(center);
            }
        }
    }
}

void TempleAcoustics3D::feedSourceSample(size_t sourceIdx,
                                         float sample,
                                         const Vec3& sourcePos,
                                         const ListenerPose& listener,
                                         float& outDirectL,
                                         float& outDirectR,
                                         float& outReverbSendL,
                                         float& outReverbSendR,
                                         float directGain) {
    if (sourceIdx >= sourceLines_.size()) return;
    auto& sl = sourceLines_[sourceIdx];

    // Write dry sample into source propagation delay line
    sl.buf[sl.writePos] = sample;

    // Reuse the delay taps while the listener is still. Motion retains sample-rate updates.
    auto same = [](Vec3 a, Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; };
    if (params_.enableBraggChirp && !same(chirpListener_,listener.pos))
        updateChirp(listener.pos);
    auto& path = sl.path;
    if (!path.valid || !same(sourcePos,path.source) || !same(listener.pos,path.ears) ||
        listener.yawRad!=path.yaw) updatePath(path,sourcePos,listener);
    sl.lpL += path.shadowL * (readFrac(sl.buf,sl.writePos,path.delayL)-sl.lpL);
    sl.lpR += path.shadowR * (readFrac(sl.buf,sl.writePos,path.delayR)-sl.lpR);
    float dirL = sl.lpL*path.gainL, dirR = sl.lpR*path.gainR;
    float earlyL = 0, earlyR = 0;
    for (int i=0; i<path.count; ++i) {
        const auto& echo = path.echoes[i];
        float delayed = readFrac(sl.buf,sl.writePos,echo.delay);
        earlyL += delayed*echo.left;
        earlyR += delayed*echo.right;
    }

    outDirectL += directGain * dirL + earlyL * params_.earlyGain * roomMix_;
    outDirectR += directGain * dirR + earlyR * params_.earlyGain * roomMix_;

    // Diffuse energy drops more slowly with distance than the direct path.
    float spread = path.spread;
    outReverbSendL += (dirL * spread * 0.65f + earlyL * 0.55f);
    outReverbSendR += (dirR * spread * 0.65f + earlyR * 0.55f);

    if (++sl.writePos == sl.buf.size()) sl.writePos = 0;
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

    outWetL = wetL * params_.reverbWet * roomMix_;
    outWetR = wetR * params_.reverbWet * roomMix_;
    // Crossfade the return over 20 ms while the hall continues to ring.
    started_ = true;
    roomMix_ = std::clamp(roomMix_ + (params_.roomEnabled ? 50.f : -50.f) / sampleRate_, 0.f, 1.f);
}

} // namespace temple
