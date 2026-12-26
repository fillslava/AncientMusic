#pragma once

#include "core/Types.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace temple {

// Tracks vertical sound waves (signal strength in the time dimension) traveling up & down each 3D pillar
class VerticalWaveField {
public:
    void resize(size_t numPillars) {
        pillars_.assign(numPillars, PillarWaveState{});
        history_.assign(numPillars * kVerticalTiers * kWaveHistoryFrames, 0.0f);
        selected_ = 0;
        historyWriteCol_ = 0;
    }

    void triggerPulse(int pillarIdx, float velocity, float tierNorm = 0.15f) {
        if (pillarIdx < 0 || pillarIdx >= static_cast<int>(pillars_.size())) return;
        auto& st = pillars_[pillarIdx];
        int center = std::clamp(static_cast<int>(tierNorm * (kVerticalTiers - 1)), 1, kVerticalTiers - 2);
        for (int i = -3; i <= 3; ++i) {
            int idx = std::clamp(center + i, 1, kVerticalTiers - 2);
            float w = std::exp(-0.45f * static_cast<float>(i * i));
            st.u[idx] += velocity * w * 0.9f;
        }
        st.playheadNorm = 0.0f;
        st.playheadActive = true;
        st.still = 0;
    }

    // Advance 1D damped wave equation along each pillar shaft (called at ~60–120 Hz visual/control rate)
    void step(float dtSec,
              const std::vector<float>& pillarSignalStrengths,
              const std::vector<float>& pillarFreqsHz,
              int selectedPillarIdx) {
        const float c2 = 0.22f;       // Stable Courant number (c*dt/dx)^2 < 0.5
        const float damping = 0.965f; // Stone dissipation along shaft
        const size_t n = std::min(pillars_.size(), pillarSignalStrengths.size());

        for (size_t p = 0; p < n; ++p) {
            auto& st = pillars_[p];
            float sig = pillarSignalStrengths[p];
            float hz = (p < pillarFreqsHz.size()) ? pillarFreqsHz[p] : 110.0f;
            // A silent pillar whose history has run empty has nothing left to compute.
            if (sig > 1e-4f) st.still = 0;
            else if (st.still > kWaveHistoryFrames) continue;

            // Inject live audio signal strength at base & standing harmonic antinode
            float phaseStep = 6.2831853f * std::clamp(hz / 55.0f, 1.0f, 8.0f) * dtSec;
            st.phase += phaseStep;
            if (st.phase > 6.2831853f) st.phase -= 6.2831853f;

            if (sig > 1e-4f) {
                float drive = sig * 1.6f * std::sin(st.phase);
                st.u[2] += drive * 0.35f;
                // Sweep playhead upward over 8-second Natya Shastra cycle
                if (st.playheadActive) {
                    st.playheadNorm += dtSec / 8.0f;
                    if (st.playheadNorm >= 1.0f) {
                        st.playheadNorm = 0.0f;
                        st.playheadActive = false;
                    }
                    int phIdx = std::clamp(static_cast<int>(st.playheadNorm * (kVerticalTiers - 1)), 1, kVerticalTiers - 2);
                    st.u[phIdx] += sig * 0.45f;
                }
            }

            // 1D wave PDE with reflective floor (y=0) and capital (y=H) boundaries
            std::array<float, kVerticalTiers> uNext{};
            for (int i = 1; i < kVerticalTiers - 1; ++i) {
                float lap = st.u[i - 1] - 2.0f * st.u[i] + st.u[i + 1];
                uNext[i] = (2.0f * st.u[i] - st.uPrev[i] + c2 * lap) * damping;
                uNext[i] = std::clamp(uNext[i], -2.0f, 2.0f);
            }
            uNext[0] = uNext[1] * 0.85f;
            uNext[kVerticalTiers - 1] = uNext[kVerticalTiers - 2] * 0.85f;

            st.uPrev = st.u;
            st.u = uNext;

            float most = 0.0f;
            for (int i = 0; i < kVerticalTiers; ++i) {
                float a = std::abs(st.u[i]);
                st.envelope[i] = st.envelope[i] * 0.88f + a * 0.12f;
                most = std::max({most, a, std::abs(st.uPrev[i]), st.envelope[i]});
            }
            if (most < 1e-4f) {
                st.u.fill(0.0f);
                st.uPrev.fill(0.0f);
                st.envelope.fill(0.0f);
                ++st.still;
            } else st.still = 0;
        }

        // Keep separate columns so changing selection never relabels another
        // pillar's history. MCP can also inspect a different ID after a render.
        selected_ = selectedPillarIdx;
        for (size_t p = 0; p < n; ++p) {
            if (pillars_[p].still > kWaveHistoryFrames) continue;
            size_t base = (p * kWaveHistoryFrames + historyWriteCol_) * kVerticalTiers;
            std::copy_n(pillars_[p].u.data(), kVerticalTiers, history_.data() + base);
        }
        historyWriteCol_ = (historyWriteCol_ + 1) % kWaveHistoryFrames;
    }

    const std::array<float, kVerticalTiers>& waveAmp(int pillarIdx) const {
        static const std::array<float, kVerticalTiers> kEmpty{};
        if (pillarIdx < 0 || pillarIdx >= static_cast<int>(pillars_.size())) return kEmpty;
        return pillars_[pillarIdx].u;
    }

    const std::array<float, kVerticalTiers>& waveEnvelope(int pillarIdx) const {
        static const std::array<float, kVerticalTiers> kEmpty{};
        if (pillarIdx < 0 || pillarIdx >= static_cast<int>(pillars_.size())) return kEmpty;
        return pillars_[pillarIdx].envelope;
    }

    // Read history in chronological order: col 0 = oldest, col kWaveHistoryFrames-1 = newest
    float historySample(int tierY, int chronologicalCol, int index = -1) const {
        if (index < 0) index = selected_;
        if (index < 0 || index >= static_cast<int>(pillars_.size())) return 0;
        int y = std::clamp(tierY, 0, kVerticalTiers - 1);
        int c = (historyWriteCol_ + std::clamp(chronologicalCol, 0, kWaveHistoryFrames - 1)) % kWaveHistoryFrames;
        return history_[(index * kWaveHistoryFrames + c) * kVerticalTiers + y];
    }

    size_t pillarCount() const { return pillars_.size(); }

private:
    struct PillarWaveState {
        std::array<float, kVerticalTiers> u{};
        std::array<float, kVerticalTiers> uPrev{};
        std::array<float, kVerticalTiers> envelope{};
        float phase = 0.0f;
        float playheadNorm = 0.0f;
        bool playheadActive = false;
        int still = 0; // Steps since the last movement
    };

    std::vector<PillarWaveState> pillars_;
    std::vector<float> history_;
    int selected_ = 0;
    int historyWriteCol_ = 0;
};

} // namespace temple
