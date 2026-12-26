#pragma once

#include "core/Types.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace temple {

// Which pillars hang from the ceiling instead of standing on the floor
enum class Feet : int { AsBuilt = 0, AllStand = 1, AllHang = 2 };
inline constexpr std::array<const char*, 3> kFeetKeys = {"as_built", "stand", "hang"};

struct VoiceParams {
    float stoneMorph = 0.25f;       // 0 = bronze bell, 1 = chloritic schist stone
    int fluteOctaveShift = 2;       // +2 octaves default (matches wiWXbNTD-w4 bansuri)
    float breathPeriodSec = 10.5f;  // 10.5s breathing halo LFO (matches b9oUbD2plA4)
    float decayScale = 1.0f;
    float hardness = 0.55f;         // 0 = felt mallet, 1 = bare wood
    float shimmer = 0.25f;          // Beating between near-identical modes of a carved shaft
    Feet feet = Feet::AsBuilt;
};

class PillarVoice {
public:
    static constexpr int kNumModes = 12;     // Three SSE lanes of four
    static constexpr int kWavetableSize = 512;
    static constexpr int kWavetableLevels = 6; // 64, 32, 16, 8, 4 and 2 harmonics

    // A stone beam held at both ends rings at 1, 2.76, 5.40 ... times its lowest tone.
    // Free the foot and one far deeper mode appears below, while the others hardly move
    // (ratios of the beam equation for clamped and free ends).
    static constexpr float kHangingHum = 0.1572f, kHangingFirst = 0.985f;

    // What a voice speaks for: a whole pillar or one of its tiers
    struct Stone {
        uint32_t seed = 1;
        int symmetryFold = 8;
        bool hanging = false;
        InstrumentType instrument = InstrumentType::ModalBell;
        const float* wave = nullptr; // From carvedWave(), must outlive the voice
        float hz = 110.0f;
        float humHz = 0.0f;          // Deep tone of the hanging shaft
    };
    // Allocates. Call before the audio starts.
    void prepare(float sampleRate);
    // Gives the voice to another stone without allocating.
    void assign(const Stone& stone);
    // Single-cycle waves of the pillar's outline, kWavetableLevels tables in a row
    static std::vector<float> carvedWave(const std::array<float, kVerticalTiers>& profile);

    void configure(const PillarSpec& spec, float sampleRate);
    void setFrequency(float freqHz, float humHz = 0.0f);
    void setInstrument(InstrumentType type);
    void setParams(const VoiceParams& params);

    // `height` is the place of the stroke from 0 (floor) to 1 (top), below 0 = the usual place.
    void strike(float velocity = 0.85f, float height = -1.0f);
    // A sung note near this pitch, held for the given time
    void exciteSympathetic(float energy, float seconds);
    // A neighbour at a related pitch has set this pillar ringing.
    void bloom(float amount);
    void silence();

    void processBlock(float* out, int count);

    float currentFrequency() const { return freqHz_; }
    float envelopeLevel() const { return envLevel_; }
    // Includes a stroke that has not been rendered yet
    float loudness() const { return std::max({envLevel_, 0.4f * strikeEnv_, 0.1f * bloom_}); }
    bool isActive() const {
        return sustainEnv_ > 0 || sympatheticLevel_ > 0 || envLevel_ > 0 || bloom_ > 0;
    }
    InstrumentType instrument() const { return instrument_; }

private:
    void updateModalCoefficients();
    void exciteModes(float velocity, float brightness, float height);
    bool hangs() const { return params_.feet == Feet::AllHang || (params_.feet == Feet::AsBuilt && hanging_); }
    void renderModes(float* out, int count);
    float nextNoise();

    float sampleRate_ = 48000.0f;
    float freqHz_ = 110.0f, humHz_ = 0.0f;
    int symmetryFold_ = 8;
    bool hanging_ = false;
    bool hum_ = false; // The hanging shaft's deep mode sounds along
    InstrumentType instrument_ = InstrumentType::ModalBell;
    VoiceParams params_{};

    // Structure of arrays keeps the bank in SSE registers.
    alignas(16) std::array<float, kNumModes> re_{}, im_{}, stepRe_{}, stepIm_{};
    std::array<float, kNumModes> gain_{}, ratio_{};
    std::vector<float> ownWave_;
    const float* wave_ = nullptr; // kWavetableLevels tables, fewer harmonics in each

    // Plucked string delay loop
    std::vector<float> string_;
    int stringPos_ = 0;
    int pluckLeft_ = 0;
    float pluckGain_ = 0.0f;
    float stringLoss_ = 0.0f;
    float stringDamp_ = 0.0f;
    float stringDelay_ = 0.0f;
    float stringLp_ = 0.0f;

    float phase_ = 0.0f;
    float vibPhase_ = 0.0f;
    float breathPhase_ = 0.0f;
    float strikeEnv_ = 0.0f;
    float sustainEnv_ = 0.0f;
    float sympatheticLevel_ = 0.0f;
    float bloom_ = 0.0f;
    float tapEnv_ = 0.0f;
    float tapLp_ = 0.0f;
    float tapDecay_ = 0.0f;
    float tapColor_ = 0.5f;
    float noiseLp_ = 0.0f;
    float prevOut_ = 0.0f;
    float lastOut_ = 0.0f;
    float declick_ = 0.0f;
    float envLevel_ = 0.0f;
    float smoothAmp_ = 0.0f;
    float attackCoeff_ = 0.0f;
    float sustainDecay_ = 0.0f;
    float strikeDecay_ = 0.0f;
    float sympatheticDecay_ = 0.0f;
    uint32_t seed_ = 0;
    uint32_t rngState_ = 0x12345678u;
};

} // namespace temple
