#pragma once

#include "core/Types.h"
#include <array>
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
};

class TempleAcoustics3D {
public:
    static constexpr int kFdnChannels = 8;
    static constexpr int kBraggSteps = kStairCount;

    void configure(const RoomGeometry& room, size_t maxSources, float sampleRate);
    void setParams(const AcousticsParams& p);
    const AcousticsParams& params() const { return params_; }
    void reset();

    // Spatialize one dry mono source sample at 3D position into stereo (direct + early reflections + reverb send)
    void feedSourceSample(size_t sourceIdx,
                          float sample,
                          const Vec3& sourcePos,
                          const ListenerPose& listener,
                          float& outDirectL,
                          float& outDirectR,
                          float& outReverbSendL,
                          float& outReverbSendR,
                          float directGain = 1.f);

    // Process accumulated reverb send through 8x8 Hadamard FDN (+ optional Bragg chirp & Helmholtz jars)
    void processLateField(float sendL, float sendR, float& outWetL, float& outWetR);

private:
    struct Echo {
        float delay, left, right;
    };
    struct Path {
        bool valid = false;
        Vec3 source{}, ears{};
        float yaw = 0;
        float delayL, delayR, shadowL, shadowR, gainL, gainR, spread;
        std::array<Echo,8> echoes; // four walls, floor, ceiling, two canopies
        int count = 0;
    };
    void updatePath(Path& path, const Vec3& sourcePos, const ListenerPose& listener);
    struct SourceDelayLine {
        Path path{};
        std::vector<float> buf;
        size_t writePos = 0;
        float lpL = 0.0f;
        float lpR = 0.0f;
    };

    struct FdnLine {
        std::vector<float> buf;
        size_t writePos = 0;
        float lpState = 0.0f;
        float feedback = 0.8f;
        float dampCoeff = 0.25f;
    };

    struct BiquadNotch {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1 = 0, z2 = 0;
        void configureNotch(float sr, float f0, float q, float depthDb);
        float process(float x);
    };

    float readFrac(const std::vector<float>& buf, size_t writePos, float delaySamples) const;
    void updateFdnCoefficients();

    float roomMix_ = 1.0f;
    bool started_ = false;
    RoomGeometry room_{};
    AcousticsParams params_{};
    float sampleRate_ = 48000.0f;

    std::vector<SourceDelayLine> sourceLines_;
    std::array<FdnLine, kFdnChannels> fdn_{};

    // El Castillo 91-step Bragg diffraction chirp line
    void updateChirp(Vec3 listener);
    Vec3 chirpListener_{};
    std::vector<float> braggBuf_;
    size_t braggWrite_ = 0;
    std::array<float, kBraggSteps> braggDelaysSamples_{};

    // Suleymaniye Helmholtz clay jar absorber bank (63 - 250 Hz)
    std::array<BiquadNotch, 4> helmholtzL_{};
    std::array<BiquadNotch, 4> helmholtzR_{};
};

} // namespace temple
