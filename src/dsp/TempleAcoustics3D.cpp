#include "dsp/TempleAcoustics3D.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kHeadRadius = 0.0875f;
constexpr int kGlide = 32;  // Samples between path updates while something moves
constexpr int kFade = 1200; // Crossfade after a jump to another part of the hall

bool same(const Vec3& a, const Vec3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
}

void TempleAcoustics3D::Biquad::peak(float sr, float f0, float q, float gainDb) {
    float A = std::pow(10.0f, gainDb / 40.0f);
    float w0 = kTwoPi * f0 / sr;
    float alpha = std::sin(w0) / (2.0f * q);
    float cosW = std::cos(w0);
    float a0 = 1.0f + alpha / A;
    b0 = (1.0f + alpha * A) / a0;
    b1 = a1 = (-2.0f * cosW) / a0;
    b2 = (1.0f - alpha * A) / a0;
    a2 = (1.0f - alpha / A) / a0;
    z1 = z2 = 0.0f;
}

float TempleAcoustics3D::Biquad::process(float x) {
    float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
}

void TempleAcoustics3D::configure(const RoomGeometry& room, size_t maxSources, float sampleRate) {
    room_ = room;
    started_ = false;
    roomMix_ = params_.roomEnabled ? 1.f : 0.f;
    sampleRate_ = std::max(8000.0f, sampleRate);
    params_.enableBraggChirp = room.enableBraggChirp;
    params_.enableHelmholtz = room.enableHelmholtzJars;

    // A power of two gives a cheap wrap and about 1.3 s of travel at 48 kHz.
    const uint32_t size = std::bit_ceil(static_cast<uint32_t>(sampleRate_ * 1.25f));
    mask_ = size - 1;
    sources_.assign(maxSources, {});
    for (auto& s : sources_) s.buf.assign(size, 0.0f);

    // 16 delay lengths without common factors, scaled by the room's mean free path
    const float volume = room_.liveVolumeM3 > 0 ? room_.liveVolumeM3 : room_.lengthM * room_.widthM * room_.heightM;
    const float scale = std::clamp(std::cbrt(volume) / 14.0f, 0.55f, 1.9f);
    static const float kLineMs[kFdnChannels] = {
        23.1f, 27.7f, 31.3f, 35.9f, 41.1f, 44.9f, 49.7f, 53.9f,
        59.3f, 64.7f, 69.1f, 74.3f, 79.9f, 86.3f, 92.9f, 99.7f};
    for (int i = 0; i < kFdnChannels; ++i) {
        auto& line = fdn_[i];
        line.length = static_cast<size_t>(kLineMs[i] * 0.001f * scale * sampleRate_) | 1;
        line.buf.assign(line.length + 32, 0.0f);
        line.lfoStep = kTwoPi * (0.11f + 0.037f * i) / sampleRate_;
    }
    static const float kDiffuseMs[2][3] = {{4.7f, 7.9f, 12.3f}, {5.3f, 8.9f, 11.1f}};
    for (int i = 0; i < 3; ++i) {
        diffuseL_[i].buf.assign(static_cast<size_t>(kDiffuseMs[0][i] * 0.001f * sampleRate_) | 1, 0.0f);
        diffuseR_[i].buf.assign(static_cast<size_t>(kDiffuseMs[1][i] * 0.001f * sampleRate_) | 1, 0.0f);
    }
    setParams(params_);

    scatterBuf_.assign(size, 0.f);
    scatter_.reserve(kBraggSteps + room_.reflectors.size());

    // Suleymaniye Helmholtz clay jars (63 - 250 Hz narrowband damping)
    const float jarFreqs[4] = {78.0f, 118.0f, 168.0f, 228.0f};
    for (int i = 0; i < 4; ++i) {
        helmholtzL_[i].peak(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
        helmholtzR_[i].peak(sampleRate_, jarFreqs[i], 3.5f, -5.5f);
    }
    reset();
}

void TempleAcoustics3D::setParams(const AcousticsParams& p) {
    const bool retrace = p.soundSpeed != params_.soundSpeed || p.domeFocusGain != params_.domeFocusGain;
    params_ = p;
    params_.soundSpeed = std::clamp(p.soundSpeed, kMinSoundSpeed, kMaxSoundSpeed);
    if (retrace)
        for (auto& s : sources_) s.ears.y += 100.f; // Out of date, crossfade to the new path
    scatterValid_ = false;
    if (!started_) roomMix_ = p.roomEnabled ? 1.f : 0.f;
    // The longest first reflection crosses the room twice in every direction.
    const float longest = 2.f * std::sqrt(room_.lengthM * room_.lengthM + room_.widthM * room_.widthM +
                                          room_.heightM * room_.heightM);
    tail_ = std::min(mask_, static_cast<uint32_t>(longest * sampleRate_ / params_.soundSpeed) + 64u);
    updateFdnCoefficients();
}

void TempleAcoustics3D::updateFdnCoefficients() {
    // The network's cross-coupling and diffusers stretch a long decay by about an
    // eighth, so aim that much lower. In the open sites the strong first echoes shorten
    // the measured decay instead.
    const float aim = room_.targetRT60 < 1.5f ? 1.2f : 0.88f;
    const float mid = std::clamp(aim * room_.targetRT60 * params_.rt60Scale, 0.2f, 18.0f);
    const auto& alpha = room_.octaveAbsorption;
    // Stone holds bass longer than treble. Air takes its own share above 2 kHz
    // however hard the walls are (about 0.023 dB per metre at 4 kHz).
    const float low = mid * std::clamp(std::sqrt(alpha[2] / alpha[0]), 1.0f, 1.25f);
    const float wall = mid * std::clamp(alpha[2] / alpha[4], 0.45f, 1.0f);
    const float high = 1.0f / (1.0f / wall + 1.0f / 7.6f);
    const float w = std::cos(kTwoPi * 4000.0f / sampleRate_);

    float total = 0.0f;
    for (auto& line : fdn_) {
        const float seconds = static_cast<float>(line.length) / sampleRate_;
        total += static_cast<float>(line.length);
        line.gain = std::pow(10.0f, -3.0f * seconds / low);
        // One-pole filter whose loss per pass gives `low` at DC and `high` at 4 kHz.
        const float ratio = std::pow(10.0f, -3.0f * seconds / high) / line.gain;
        const float r2 = std::min(0.9999f, ratio * ratio);
        const float a = 1.0f - r2, b = 1.0f - r2 * w;
        line.damp = std::clamp((b - std::sqrt(std::max(0.0f, b * b - a * a))) / a, 0.0f, 0.95f);
    }
    // The steady level of a diffuse field grows with decay time and falls with volume.
    // Compress that range a little so the mosque still answers a single bell.
    const float volume = std::max(100.0f, room_.liveVolumeM3 > 0 ? room_.liveVolumeM3
                                                                 : room_.lengthM * room_.widthM * room_.heightM);
    float level = 0.95f * std::pow(312.0f * mid / volume, 0.42f);
    if (room_.openAir) level *= 0.10f;
    // Remove the network's own gain, which depends on its total length and decay.
    const float network = 0.5f * kFdnChannels / total * mid * sampleRate_ / 13.8f;
    lateGain_ = std::sqrt(level / std::max(1e-6f, network * 0.5f * kFdnChannels));
}

void TempleAcoustics3D::reset() {
    started_ = false;
    roomMix_ = params_.roomEnabled ? 1.f : 0.f;
    for (auto& f : helmholtzL_) f.z1 = f.z2 = 0.0f;
    for (auto& f : helmholtzR_) f.z1 = f.z2 = 0.0f;
    for (auto& s : sources_) {
        // Clear only lines that carried sound. There can be 30 MB of them.
        if (s.dirty) std::fill(s.buf.begin(), s.buf.end(), 0.0f);
        s.dirty = s.valid = s.fading = false;
        s.writePos = 0;
        s.left = 0;
        s.lp.fill(0.0f);
    }
    for (int i = 0; i < kFdnChannels; ++i) {
        auto& line = fdn_[i];
        std::fill(line.buf.begin(), line.buf.end(), 0.0f);
        line.writePos = 0;
        line.lpState = 0.0f;
        line.lfo = 0.39f * i;
    }
    for (auto* bank : {&diffuseL_, &diffuseR_})
        for (auto& a : *bank) {
            std::fill(a.buf.begin(), a.buf.end(), 0.0f);
            a.pos = 0;
        }
    std::fill(scatterBuf_.begin(), scatterBuf_.end(), 0.0f);
    scatterWrite_ = 0;
    scatterValid_ = false;
}

TempleAcoustics3D::Taps TempleAcoustics3D::traceTaps(const Vec3& src, const ListenerPose& listener) {
    Taps t{};
    const float perMetre = sampleRate_ / params_.soundSpeed;
    const float limit = static_cast<float>(mask_) - 64.0f;
    const float cosY = std::cos(listener.yawRad), sinY = std::sin(listener.yawRad);

    const float dx = src.x - listener.pos.x;
    // Callers supply the actual emission height, including for impulse tests and voice.
    const float dy = src.y - listener.pos.y;
    const float dz = src.z - listener.pos.z;
    const float dist = std::max(0.35f, std::sqrt(dx * dx + dy * dy + dz * dz));

    // Listener coordinates: forward = +X rotated by yaw, right = +Z rotated by yaw
    const float pan = std::clamp((-dx * sinY + dz * cosY) / dist, -1.0f, 1.0f); // -1 left, +1 right
    // Woodworth's path around a rigid head, up to 0.66 ms for a source at the side.
    const float side = std::asin(std::abs(pan));
    const float around = kHeadRadius / kSpeedOfSound * sampleRate_ * (side + std::abs(pan));
    const float base = dist * perMetre;
    t[0] = std::min(limit, base + (pan > 0.0f ? around : 0.0f));
    t[1] = std::min(limit, base + (pan < 0.0f ? around : 0.0f));

    const float atten = 1.0f / (1.0f + 0.22f * dist);
    t[2] = atten * std::sqrt(0.5f * (1.0f - pan * 0.72f));
    t[3] = atten * std::sqrt(0.5f * (1.0f + pan * 0.72f));
    // The far ear sits in the head's shadow. A source behind loses treble at both ears.
    const float rear = std::max(0.f, -(dx * cosY + dz * sinY) / dist);
    const float air = 1.f / (1.f + .015f * dist + .52f * rear);
    t[4] = air * (1.0f - 0.55f * std::max(0.0f, pan));
    t[5] = air * (1.0f - 0.55f * std::max(0.0f, -pan));
    // The room hears a source about equally from anywhere. The slight fall keeps
    // very distant pillars from flooding the hall.
    t[6] = 1.0f / (1.0f + 0.02f * dist);

    int e = 7;
    auto image = [&](float ix, float iy, float iz, float gain) {
        const float x = ix - listener.pos.x, y = iy - listener.pos.y, z = iz - listener.pos.z;
        const float d = std::max(0.8f, std::sqrt(x * x + y * y + z * z));
        const float g = gain / (1.0f + 0.20f * d);
        const float p = std::clamp((-x * sinY + z * cosY) / d, -1.0f, 1.0f);
        t[e++] = std::min(limit, d * perMetre);
        t[e++] = g * (.5f - .35f * p);
        t[e++] = g * (.5f + .35f * p);
    };
    const auto& wall = room_.wallReflection;
    if (wall[0] > 0) image( room_.lengthM - src.x, src.y, src.z, wall[0]);
    if (wall[1] > 0) image(-room_.lengthM - src.x, src.y, src.z, wall[1]);
    if (wall[2] > 0) image(src.x, src.y,  room_.widthM - src.z, wall[2]);
    if (wall[3] > 0) image(src.x, src.y, -room_.widthM - src.z, wall[3]);
    image(src.x, -src.y, src.z, room_.floorReflection);
    if (!room_.openAir) image(src.x, 2.f * room_.heightM - src.y, src.z, .63f);
    if (room_.hasDome) {
        // Each canopy contributes a path via its own spring centre.
        auto dome = [&](Vec3 c) {
            auto away2 = [&](const Vec3& p) {
                return (p.x - c.x) * (p.x - c.x) + (p.z - c.z) * (p.z - c.z);
            };
            const float a = away2(src), b = away2(listener.pos);
            const float up = c.y - src.y, down = c.y - listener.pos.y;
            const float d = std::max(dist + .5f, std::sqrt(a + up * up) + std::sqrt(b + down * down));
            const float focus = 1.f + 1.2f * std::exp(-.08f * (a + b));
            t[e++] = std::min(limit, d * perMetre);
            t[e] = t[e + 1] = .5f * params_.domeFocusGain * focus / (1.f + .18f * d);
            e += 2;
        };
        Vec3 c = room_.domeCenter;
        dome(c);
        if (room_.mirrorDomeAcrossZ) {
            c.z = -c.z;
            dome(c);
        }
    }
    echoCount_ = (e - 7) / 3;
    return t;
}

void TempleAcoustics3D::readTaps(const Source& s, const Taps& taps, const Taps* slope, int count,
                                 float* dirL, float* dirR, float* earL, float* earR) const {
    const float* buf = s.buf.data();
    const uint32_t mask = mask_, start = s.writePos;
    if (!slope) {
        // Still listener: each tap is a fixed two-point filter.
        auto fixed = [&](float delay, auto&& sink) {
            const uint32_t whole = static_cast<uint32_t>(delay);
            const float f = delay - whole;
            const uint32_t at = start - whole;
            for (int n = 0; n < count; ++n) {
                const float a = buf[(at + n) & mask], b = buf[(at + n - 1) & mask];
                sink(n, a + f * (b - a));
            }
        };
        fixed(taps[0], [&](int n, float v) { dirL[n] = v; });
        fixed(taps[1], [&](int n, float v) { dirR[n] = v; });
        for (int e = 0; e < echoCount_; ++e) {
            const float l = taps[8 + 3 * e], r = taps[9 + 3 * e];
            fixed(taps[7 + 3 * e], [&](int n, float v) { earL[n] += v * l; earR[n] += v * r; });
        }
        return;
    }
    auto moving = [&](int k, auto&& sink) {
        for (int n = 0; n < count; ++n) {
            const float delay = taps[k] + (*slope)[k] * n;
            const uint32_t whole = static_cast<uint32_t>(delay);
            const float f = delay - whole;
            const uint32_t at = start + n - whole;
            const float a = buf[at & mask], b = buf[(at - 1) & mask];
            sink(n, a + f * (b - a));
        }
    };
    moving(0, [&](int n, float v) { dirL[n] = v; });
    moving(1, [&](int n, float v) { dirR[n] = v; });
    for (int e = 0; e < echoCount_; ++e) {
        const int k = 7 + 3 * e;
        moving(k, [&](int n, float v) {
            earL[n] += v * (taps[k + 1] + (*slope)[k + 1] * n);
            earR[n] += v * (taps[k + 2] + (*slope)[k + 2] * n);
        });
    }
}

void TempleAcoustics3D::feedSource(size_t sourceIdx, const float* dry, int count, const Vec3& sourcePos,
                                   const ListenerPose& listener, Bus& bus, float directGain) {
    if (sourceIdx >= sources_.size()) return;
    auto& s = sources_[sourceIdx];
    s.dirty = true;
    s.soundSpeed = params_.soundSpeed;

    int done = 0;
    while (done < count) {
        const bool moved = !s.valid || !same(sourcePos, s.source) || !same(listener.pos, s.ears) ||
                           listener.yawRad != s.yaw;
        if (moved && s.left == 0) {
            const auto next = traceTaps(sourcePos, listener);
            if (!s.valid) {
                s.now = next;
            } else {
                auto far = [](const Vec3& a, const Vec3& b) {
                    return std::abs(a.x - b.x) + std::abs(a.y - b.y) + std::abs(a.z - b.z) > .12f;
                };
                // Glide during a walk. Crossfade after a jump, because sliding a delay
                // across the hall in a millisecond would shriek.
                s.fading = far(listener.pos, s.ears) || far(sourcePos, s.source);
                s.left = s.fading ? kFade : kGlide;
                for (int k = 0; k < kTapValues; ++k) s.step[k] = (next[k] - s.now[k]) / s.left;
            }
            s.next = next;
            s.valid = true;
            s.source = sourcePos;
            s.ears = listener.pos;
            s.yaw = listener.yawRad;
        }
        int n = std::min(count - done, kMaxBlock);
        if (s.left) n = std::min(n, s.left);
        for (int i = 0; i < n; ++i) s.buf[(s.writePos + i) & mask_] = dry[done + i];

        std::array<float, kMaxBlock> dirL, dirR, earL{}, earR{};
        std::array<float, kMaxBlock> oldL, oldR, oldEarL{}, oldEarR{};
        if (s.left && s.fading) {
            readTaps(s, s.next, nullptr, n, dirL.data(), dirR.data(), earL.data(), earR.data());
            readTaps(s, s.now, nullptr, n, oldL.data(), oldR.data(), oldEarL.data(), oldEarR.data());
        } else {
            readTaps(s, s.now, s.left ? &s.step : nullptr, n, dirL.data(), dirR.data(),
                     earL.data(), earR.data());
        }

        const float early = params_.earlyGain * roomMix_;
        const auto& t = s.now;
        const bool glide = s.left && !s.fading;
        for (int i = 0; i < n; ++i) {
            const float along = glide ? float(i) : 0.f;
            float gl = t[2] + s.step[2] * along, gr = t[3] + s.step[3] * along;
            float sl = t[4], sr = t[5], send = t[6];
            float l = dirL[i], r = dirR[i], el = earL[i], er = earR[i];
            if (s.fading && s.left) {
                const float mix = 1.f - float(s.left - i) / kFade;
                gl += (s.next[2] - gl) * mix;
                gr += (s.next[3] - gr) * mix;
                sl += (s.next[4] - sl) * mix;
                sr += (s.next[5] - sr) * mix;
                send += (s.next[6] - send) * mix;
                l = oldL[i] + (l - oldL[i]) * mix;
                r = oldR[i] + (r - oldR[i]) * mix;
                el = oldEarL[i] + (el - oldEarL[i]) * mix;
                er = oldEarR[i] + (er - oldEarR[i]) * mix;
            }
            s.lp[0] += sl * (l - s.lp[0]);
            s.lp[1] += sr * (r - s.lp[1]);
            // Stone returns slightly less treble than it receives.
            s.lp[2] += .72f * (el - s.lp[2]);
            s.lp[3] += .72f * (er - s.lp[3]);
            const int at = done + i;
            bus.ownL[at] += directGain * s.lp[0] * gl + s.lp[2] * early;
            bus.ownR[at] += directGain * s.lp[1] * gr + s.lp[3] * early;
            bus.sendL[at] += l * send;
            bus.sendR[at] += r * send;
        }
        if (s.left) {
            s.left -= n;
            if (s.left == 0) {
                s.now = s.next;
                s.fading = false;
            } else if (!s.fading) {
                for (int k = 0; k < kTapValues; ++k) s.now[k] += s.step[k] * n;
            }
        }
        s.writePos = (s.writePos + n) & mask_;
        done += n;
    }
}

void TempleAcoustics3D::wake(size_t sourceIdx) {
    if (sourceIdx >= sources_.size()) return;
    auto& s = sources_[sourceIdx];
    // The line has been flushed with silence for tail_ samples. That is only too
    // short if the air has slowed down since.
    if (s.dirty && s.soundSpeed > params_.soundSpeed) std::fill(s.buf.begin(), s.buf.end(), 0.0f);
    s.valid = s.fading = false;
    s.left = 0;
    s.lp.fill(0.0f);
}

void TempleAcoustics3D::updateScatter(const ListenerPose& listener) {
    // The late send stands in for a sound made near the ears, so each surface
    // returns it after a round trip.
    scatterPose_ = listener;
    scatterValid_ = true;
    scatter_.clear();
    const float perMetre = sampleRate_ / params_.soundSpeed;
    const float cosY = std::cos(listener.yawRad), sinY = std::sin(listener.yawRad);
    const auto& ear = listener.pos;
    auto add = [&](float x, float y, float z, float gain) {
        const float dx = x - ear.x, dy = y - ear.y, dz = z - ear.z;
        const float d = std::max(1.f, std::sqrt(dx * dx + dy * dy + dz * dz));
        const float pan = std::clamp((-dx * sinY + dz * cosY) / d, -1.f, 1.f);
        const float delay = std::min(2.f * d * perMetre, static_cast<float>(mask_) - 2.f);
        scatter_.push_back({delay, gain * (1.f - .6f * pan), gain * (1.f + .6f * pan)});
    };
    if (params_.enableBraggChirp) {
        // El Castillo: 91 evenly spaced steps turn a clap into a falling chirp.
        for (int k = 0; k < kBraggSteps; ++k) {
            const float t = static_cast<float>(k) / kBraggSteps;
            add(kStairFoot + t * kStairRun, t * kStairRise, 0.f, 0.030f / (1.0f + 0.012f * k));
        }
    }
    for (const auto& stone : room_.reflectors) {
        // Broad sarsens answer strongly from close by and fade with the round trip.
        const float dx = stone.x - ear.x, dz = stone.z - ear.z;
        add(stone.x, stone.y, stone.z, 0.25f / (3.f + std::sqrt(dx * dx + dz * dz)));
    }
}

void TempleAcoustics3D::processLateField(const Bus& bus, int count, const ListenerPose& listener,
                                         float* outWetL, float* outWetR) {
    const bool scatter = params_.enableBraggChirp || !room_.reflectors.empty();
    if (scatter && (!scatterValid_ || !same(scatterPose_.pos, listener.pos) ||
                    scatterPose_.yawRad != listener.yawRad)) updateScatter(listener);

    for (int n = 0; n < count; ++n) {
        const float sendL = bus.sendL[n], sendR = bus.sendR[n];
        float stoneL = 0.0f, stoneR = 0.0f;
        if (scatter) {
            scatterBuf_[scatterWrite_ & mask_] = 0.5f * (sendL + sendR);
            for (const auto& tap : scatter_) {
                const uint32_t whole = static_cast<uint32_t>(tap.delay);
                const float f = tap.delay - whole;
                const uint32_t at = scatterWrite_ - whole;
                const float a = scatterBuf_[at & mask_], b = scatterBuf_[(at - 1) & mask_];
                const float v = a + f * (b - a);
                stoneL += v * tap.left;
                stoneR += v * tap.right;
            }
            ++scatterWrite_;
        }

        // Break up the attack before it enters the network, otherwise a dry strike
        // comes back as a flutter of separate clicks.
        float inL = sendL, inR = sendR;
        for (int i = 0; i < 3; ++i) {
            inL = diffuseL_[i].process(inL);
            inR = diffuseR_[i].process(inR);
        }

        std::array<float, kFdnChannels> x;
        for (int i = 0; i < kFdnChannels; ++i) {
            auto& line = fdn_[i];
            const size_t size = line.buf.size();
            float raw;
            if (i & 1) {
                // Slowly drifting lengths keep long tails from settling into a metallic ring.
                line.lfo += line.lfoStep;
                if (line.lfo > kTwoPi) line.lfo -= kTwoPi;
                const float u = line.lfo < 0.5f * kTwoPi ? line.lfo : line.lfo - kTwoPi;
                const float wave = u * (1.27324f - 0.405285f * std::abs(u)); // parabolic sine
                const float delay = static_cast<float>(line.length) + 9.0f * wave + 9.0f;
                const size_t whole = static_cast<size_t>(delay);
                const float f = delay - whole;
                size_t at = line.writePos + size - whole;
                if (at >= size) at -= size;
                const float a = line.buf[at], b = line.buf[at ? at - 1 : size - 1];
                raw = a + f * (b - a);
            } else {
                size_t at = line.writePos + size - line.length;
                if (at >= size) at -= size;
                raw = line.buf[at];
            }
            line.lpState = raw + line.damp * (line.lpState - raw);
            x[i] = line.lpState * line.gain;
        }

        // Fast Walsh-Hadamard transform: every line feeds every other, energy preserved
        std::array<float, kFdnChannels> m = x;
        for (int half = 1; half < kFdnChannels; half <<= 1)
            for (int i = 0; i < kFdnChannels; i += 2 * half)
                for (int j = i; j < i + half; ++j) {
                    const float a = m[j], b = m[j + half];
                    m[j] = a + b;
                    m[j + half] = a - b;
                }
        float wetL = 0.0f, wetR = 0.0f;
        for (int i = 0; i < kFdnChannels; ++i) {
            auto& line = fdn_[i];
            line.buf[line.writePos] = m[i] * 0.25f + ((i & 1) ? inR : inL) * ((i & 4) ? -1.f : 1.f);
            if (++line.writePos == line.buf.size()) line.writePos = 0;
            const float v = (i & 2) ? -x[i] : x[i];
            if (i & 1) wetR += v; else wetL += v;
        }
        wetL = wetL * lateGain_ + stoneL;
        wetR = wetR * lateGain_ + stoneR;

        // Optional Suleymaniye Helmholtz clay-jar low-frequency damping (63 - 250 Hz)
        if (params_.enableHelmholtz) {
            for (int i = 0; i < 4; ++i) {
                wetL = helmholtzL_[i].process(wetL);
                wetR = helmholtzR_[i].process(wetR);
            }
        }
        outWetL[n] = wetL * params_.reverbWet * roomMix_;
        outWetR[n] = wetR * params_.reverbWet * roomMix_;
        // Crossfade the return over 20 ms while the hall continues to ring.
        started_ = true;
        roomMix_ = std::clamp(roomMix_ + (params_.roomEnabled ? 50.f : -50.f) / sampleRate_, 0.f, 1.f);
    }
}

} // namespace temple
