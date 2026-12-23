#pragma once

#include "core/Types.h"
#include <array>
#include <cstdint>

namespace temple {

struct VoiceParams {
    float stoneMorph = 0.25f;       // 0 = bronze bell, 1 = chloritic schist stone
    int fluteOctaveShift = 2;       // +2 octaves default (matches wiWXbNTD-w4 bansuri)
    float breathPeriodSec = 10.5f;  // 10.5s breathing halo LFO (matches b9oUbD2plA4)
    float decayScale = 1.0f;
};

class PillarVoice {
public:
    static constexpr int kNumModes = 8;
    static constexpr int kWavetableSize = 256;

    void configure(const PillarSpec& spec, float sampleRate);
    void setFrequency(float freqHz);
    void setInstrument(InstrumentType type);
    void setParams(const VoiceParams& params);

    void strike(float velocity = 0.85f);
    void exciteSympathetic(float energy, float incomingHz);
    void silence();

    float processSample();

    float currentFrequency() const { return freqHz_; }
    float lastSample() const { return lastOut_; }
    float envelopeLevel() const { return envLevel_; }
    bool isActive() const { return sustainEnv_ > 0 || sympatheticLevel_ > 0 || envLevel_ > 0; }
    InstrumentType instrument() const { return instrument_; }

private:
    struct ModeState {
        float cosW = 1.0f;
        float sinW = 0.0f;
        float decay = 0.999f;
        float re = 0.0f;
        float im = 0.0f;
        float gain = 0.0f;
    };

    void updateModalCoefficients();
    void buildProfileWavetable(const std::array<float, kVerticalTiers>& profile);
    float nextNoise();

    float sampleRate_ = 48000.0f;
    float freqHz_ = 110.0f;
    int symmetryFold_ = 8;
    InstrumentType instrument_ = InstrumentType::ModalBell;
    VoiceParams params_{};

    std::array<ModeState, kNumModes> modes_{};
    std::array<float, kWavetableSize> wavetable_{};

    // Continuous oscillator / waveguide states
    float phase_ = 0.0f;
    float vibPhase_ = 0.0f;
    float breathPhase_ = 0.0f;
    float strikeEnv_ = 0.0f;
    float sustainEnv_ = 0.0f;
    float sympatheticLevel_ = 0.0f;
    float noiseLp_ = 0.0f;
    float prevOut_ = 0.0f;
    float lastOut_ = 0.0f;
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
