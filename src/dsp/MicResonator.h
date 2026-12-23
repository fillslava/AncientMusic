#pragma once

#include "core/TuningSystem.h"
#include "core/Types.h"
#include <array>
#include <vector>

namespace temple {

struct MicResonanceResult {
    float detectedHz = 0.0f;
    float rmsLevel = 0.0f;
    float confidence = 0.0f;
    bool voiced = false;
    std::vector<int> excitedPillarIndices;
    std::vector<float> pillarExcitationEnergy; // parallel to pillars
};

class MicResonator {
public:
    // At 48 kHz a 70 Hz period spans 686 samples. YIN uses only half the window.
    static constexpr int kYinWindow = 2048;

    void configure(float sampleRate, size_t numPillars);
    void reset();

    void setToleranceCents(float cents) { toleranceCents_ = cents; }
    float toleranceCents() const { return toleranceCents_; }
    void setGain(float gain) { micGain_ = gain; }
    float gain() const { return micGain_; }

    // Push live mono microphone (or synthetic voice) sample and run periodic YIN pitch estimation
    void pushSample(float sample,
                    const std::vector<float>& pillarFreqsHz,
                    MicResonanceResult& outResult);

    // Built-in synthetic vocal "AUM" formant generator for mic-free & MCP testing
    float generateSyntheticVocalSample(float freqHz, float vibratoHz = 4.5f, float vibratoDepth = 0.006f);

private:
    float estimateYinPitch(float& outConfidence) const;

    float sampleRate_ = 48000.0f;
    float toleranceCents_ = 30.0f; // Default ±30 cents matching wiWXbNTD-w4
    float micGain_ = 1.0f;

    std::array<float, kYinWindow> ring_{};
    int writeIdx_ = 0;
    int hopCounter_ = 0;
    float currentHz_ = 0.0f;
    float currentConf_ = 0.0f;
    float currentRms_ = 0.0f;

    // Synthetic vocal formant oscillator states
    float synthPhase_ = 0.0f;
    float synthVibPhase_ = 0.0f;
};

} // namespace temple
