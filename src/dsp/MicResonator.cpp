#include "dsp/MicResonator.h"

#include <algorithm>
#include <cmath>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
}

void MicResonator::configure(float sampleRate, size_t /*numPillars*/) {
    sampleRate_ = std::max(8000.0f, sampleRate);
    reset();
}

void MicResonator::reset() {
    ring_.fill(0.0f);
    writeIdx_ = 0;
    hopCounter_ = 0;
    currentHz_ = 0.0f;
    currentConf_ = 0.0f;
    currentRms_ = 0.0f;
    synthPhase_ = 0.0f;
    synthVibPhase_ = 0.0f;
}

float MicResonator::estimateYinPitch(float& outConfidence) const {
    // Classic YIN difference function + cumulative mean normalized difference (CMNDF)
    // Search range: 60 Hz .. 1200 Hz
    const int minLag = std::max(4, static_cast<int>(sampleRate_ / 1200.0f));
    const int maxLag = std::min(kYinWindow / 2 - 2, static_cast<int>(sampleRate_ / 60.0f));
    if (maxLag <= minLag) {
        outConfidence = 0.0f;
        return 0.0f;
    }

    // Linearize ring buffer oldest -> newest
    std::array<float, kYinWindow> x{};
    for (int i = 0; i < kYinWindow; ++i) {
        x[i] = ring_[(writeIdx_ + i) % kYinWindow];
    }

    std::array<float, kYinWindow / 2> cmndf{};
    cmndf[0] = 1.0f;
    float runningSum = 0.0f;
    const int halfN = kYinWindow / 2;

    for (int tau = 1; tau <= maxLag; ++tau) {
        float diffSum = 0.0f;
        for (int j = 0; j < halfN; ++j) {
            float d = x[j] - x[j + tau];
            diffSum += d * d;
        }
        runningSum += diffSum;
        cmndf[tau] = (runningSum > 1e-12f) ? (diffSum * static_cast<float>(tau) / runningSum) : 1.0f;
    }

    // Find first dip below threshold 0.18
    int bestTau = -1;
    float bestVal = 1.0f;
    constexpr float kThreshold = 0.18f;
    for (int tau = minLag; tau < maxLag; ++tau) {
        if (cmndf[tau] < kThreshold) {
            while (tau + 1 < maxLag && cmndf[tau + 1] < cmndf[tau]) {
                ++tau;
            }
            bestTau = tau;
            bestVal = cmndf[tau];
            break;
        }
    }
    if (bestTau < 0) {
        for (int tau = minLag; tau < maxLag; ++tau) {
            if (cmndf[tau] < bestVal) {
                bestVal = cmndf[tau];
                bestTau = tau;
            }
        }
    }

    if (bestTau <= minLag || bestTau >= maxLag || bestVal > 0.35f) {
        outConfidence = 0.0f;
        return 0.0f;
    }

    // Parabolic interpolation around bestTau
    float s0 = cmndf[bestTau - 1];
    float s1 = cmndf[bestTau];
    float s2 = cmndf[bestTau + 1];
    float denom = (s0 - 2.0f * s1 + s2);
    float shift = (std::abs(denom) > 1e-8f) ? (0.5f * (s0 - s2) / denom) : 0.0f;
    float refinedTau = static_cast<float>(bestTau) + std::clamp(shift, -0.5f, 0.5f);

    outConfidence = std::clamp(1.0f - bestVal, 0.0f, 1.0f);
    return sampleRate_ / refinedTau;
}

void MicResonator::pushSample(float sample,
                              const std::vector<float>& pillarFreqsHz,
                              MicResonanceResult& outResult) {
    float s = sample * micGain_;
    ring_[writeIdx_] = s;
    writeIdx_ = (writeIdx_ + 1) % kYinWindow;
    ++hopCounter_;

    // Update pitch & sympathetic pillar matching every 512 samples (~10.7 ms at 48 kHz)
    if (hopCounter_ >= 512) {
        hopCounter_ = 0;

        float sumSq = 0.0f;
        for (float v : ring_) sumSq += v * v;
        currentRms_ = std::sqrt(sumSq / static_cast<float>(kYinWindow));

        if (currentRms_ > 0.008f) {
            currentHz_ = estimateYinPitch(currentConf_);
        } else {
            currentHz_ = 0.0f;
            currentConf_ = 0.0f;
        }

        outResult.detectedHz = currentHz_;
        outResult.rmsLevel = currentRms_;
        outResult.confidence = currentConf_;
        outResult.voiced = (currentHz_ > 50.0f && currentConf_ > 0.65f);
        outResult.excitedPillarIndices.clear();
        if (outResult.pillarExcitationEnergy.size() != pillarFreqsHz.size()) {
            outResult.pillarExcitationEnergy.assign(pillarFreqsHz.size(), 0.0f);
        } else {
            std::fill(outResult.pillarExcitationEnergy.begin(), outResult.pillarExcitationEnergy.end(), 0.0f);
        }

        if (outResult.voiced) {
            // Check fundamental f0, 2*f0, and 3*f0 against every pillar within toleranceCents (default ±30c)
            const float harmonics[3] = {currentHz_, currentHz_ * 2.0f, currentHz_ * 3.0f};
            const float harmWeights[3] = {1.0f, 0.55f, 0.30f};

            for (size_t i = 0; i < pillarFreqsHz.size(); ++i) {
                float pHz = pillarFreqsHz[i];
                float bestEnergy = 0.0f;
                for (int h = 0; h < 3; ++h) {
                    float c = std::abs(TuningSystem::centsBetween(harmonics[h], pHz));
                    if (c <= toleranceCents_) {
                        float prox = 1.0f - (c / std::max(1.0f, toleranceCents_));
                        float e = prox * prox * harmWeights[h] * std::min(1.0f, currentRms_ * 4.5f);
                        bestEnergy = std::max(bestEnergy, e);
                    }
                }
                if (bestEnergy > 0.01f) {
                    outResult.pillarExcitationEnergy[i] = bestEnergy;
                    outResult.excitedPillarIndices.push_back(static_cast<int>(i));
                }
            }
        }
    }
}

float MicResonator::generateSyntheticVocalSample(float freqHz, float vibratoHz, float vibratoDepth) {
    synthVibPhase_ += kTwoPi * vibratoHz / sampleRate_;
    if (synthVibPhase_ >= kTwoPi) synthVibPhase_ -= kTwoPi;
    float f = freqHz * (1.0f + vibratoDepth * std::sin(synthVibPhase_));
    synthPhase_ += kTwoPi * f / sampleRate_;
    if (synthPhase_ >= kTwoPi) synthPhase_ -= kTwoPi;

    // Warm "AUM" vowel-like harmonic series (strong fundamental, 2nd, 3rd, gentle upper formants)
    float v = 0.55f * std::sin(synthPhase_) +
              0.28f * std::sin(2.0f * synthPhase_) +
              0.16f * std::sin(3.0f * synthPhase_) +
              0.08f * std::sin(4.0f * synthPhase_) +
              0.04f * std::sin(5.0f * synthPhase_);
    return v * 0.42f;
}

} // namespace temple
