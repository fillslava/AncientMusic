#pragma once

#include "core/Types.h"
#include <array>
#include <cstdint>
#include <vector>

namespace temple {

struct AcousticsParams {
    bool roomEnabled = true;
    float reverbWet = 0.55f;
    float rt60Scale = 1.0f;
    float earlyGain = 0.45f;
    float domeFocusGain = 0.42f;
    bool enableBraggChirp = false;
    bool enableHelmholtz = false;
    float soundSpeed = kSpeedOfSound; // Slower air turns distance into rhythm
    float sympathy = 0.3f;            // How strongly related pillars answer each other
};

class TempleAcoustics3D {
public:
    static constexpr int kFdnChannels = 16;
    static constexpr int kBraggSteps = kStairCount;
    static constexpr int kMaxBlock = 32;
    static constexpr float kMinSoundSpeed = 85.0f, kMaxSoundSpeed = 1000.0f;

    void configure(const RoomGeometry& room, size_t maxSources, float sampleRate);
    void setParams(const AcousticsParams& p);
    const AcousticsParams& params() const { return params_; }
    void reset();

    // Stereo sums for one short block. "own" is what the ears receive directly,
    // "send" feeds the shared late field.
    struct Bus {
        alignas(16) std::array<float, kMaxBlock> ownL, ownR, sendL, sendR;
        void clear() { ownL.fill(0); ownR.fill(0); sendL.fill(0); sendR.fill(0); }
    };

    // Spatialize a dry mono source at a 3D position (direct sound + first reflections + late send)
    void feedSource(size_t sourceIdx, const float* dry, int count, const Vec3& sourcePos,
                    const ListenerPose& listener, Bus& bus, float directGain = 1.f);

    // Late field: standing stones or stairs, diffusion, 16-line feedback network and clay jars
    void processLateField(const Bus& bus, int count, const ListenerPose& listener,
                          float* outWetL, float* outWetR);

    // Call before a source that has been idle sounds again.
    void wake(size_t sourceIdx);
    // Samples until anything emitted in this room has reached the ears from anywhere
    uint32_t tailSamples() const { return tail_; }

private:
    static constexpr int kMaxEchoes = 8; // four walls, floor, ceiling, two canopies
    static constexpr int kTapValues = 7 + 3 * kMaxEchoes;
    // delayL, delayR, gainL, gainR, shadowL, shadowR, send, then delay/left/right per echo
    using Taps = std::array<float, kTapValues>;
    struct Source {
        std::vector<float> buf;
        uint32_t writePos = 0;
        bool dirty = false, valid = false, fading = false;
        float soundSpeed = 0; // Of the air this line was last filled in
        Vec3 source{}, ears{};
        float yaw = 0;
        Taps now{}, step{}, next{};
        int left = 0; // samples until `next` is fully in place
        std::array<float, 4> lp{}; // direct left/right, early left/right
    };
    Taps traceTaps(const Vec3& sourcePos, const ListenerPose& listener);
    void readTaps(const Source& s, const Taps& taps, const Taps* slope, int count,
                  float* dirL, float* dirR, float* earL, float* earR) const;

    struct FdnLine {
        std::vector<float> buf;
        size_t length = 0, writePos = 0;
        float lpState = 0.0f, gain = 0.8f, damp = 0.2f;
        float lfo = 0.0f, lfoStep = 0.0f;
    };
    struct Allpass {
        std::vector<float> buf;
        size_t pos = 0;
        float process(float x) {
            constexpr float g = 0.62f;
            const float d = buf[pos], v = x - g * d;
            buf[pos] = v;
            if (++pos == buf.size()) pos = 0;
            return d + g * v;
        }
    };
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1 = 0, z2 = 0;
        void peak(float sr, float f0, float q, float gainDb);
        float process(float x);
    };
    // Repeated reflections from many separate surfaces, shared by all sources
    struct Scatter { float delay, left, right; };
    void updateScatter(const ListenerPose& listener);
    void updateFdnCoefficients();

    float roomMix_ = 1.0f;
    bool started_ = false;
    RoomGeometry room_{};
    AcousticsParams params_{};
    float sampleRate_ = 48000.0f;

    std::vector<Source> sources_;
    uint32_t mask_ = 0, tail_ = 0;
    int echoCount_ = 0;
    std::array<FdnLine, kFdnChannels> fdn_{};
    std::array<Allpass, 3> diffuseL_{}, diffuseR_{};
    float lateGain_ = 0.5f;

    std::vector<Scatter> scatter_;
    ListenerPose scatterPose_{};
    bool scatterValid_ = false;
    std::vector<float> scatterBuf_;
    uint32_t scatterWrite_ = 0;

    // Suleymaniye Helmholtz clay jar absorber bank (63 - 250 Hz)
    std::array<Biquad, 4> helmholtzL_{};
    std::array<Biquad, 4> helmholtzR_{};
};

} // namespace temple
