#include "core/Sequencer.h"

#include <algorithm>
#include <cmath>

namespace temple {

void Sequencer::setMode(SequenceMode mode, const TempleModel&, float staggerSec) {
    const bool changed = mode != mode_;
    mode_ = mode;
    staggerSec_ = std::clamp(staggerSec, 0.0f, 2.0f);
    if (mode_ == SequenceMode::Manual) {
        running_ = false;
        schedule_.clear();
    } else if (running_) {
        // update() knows the time. A new pattern starts there. A new spacing keeps
        // its place, without replaying everything that has already sounded.
        schedule_.clear();
        nextEventIdx_ = 0;
        resume_ = !changed;
    }
}

void Sequencer::start(double currentTimeSec) {
    running_ = (mode_ != SequenceMode::Manual);
    resume_ = false;
    cycleStartSec_ = currentTimeSec;
    nextEventIdx_ = 0;
    schedule_.clear();
}

void Sequencer::stop() {
    running_ = false;
    schedule_.clear();
    nextEventIdx_ = 0;
}

void Sequencer::rebuildSchedule(double startTimeSec, const TempleModel& model) {
    schedule_.clear();
    nextEventIdx_ = 0;
    const auto& pillars = model.pillars();
    if (pillars.empty()) return;

    if (mode_ == SequenceMode::AllTogether) {
        for (size_t i = 0; i < pillars.size(); ++i) {
            schedule_.push_back({startTimeSec, static_cast<int>(i), 0.75f});
        }
        cycleDurationSec_ = 8.0;
    } else if (mode_ == SequenceMode::OutwardStagger) {
        // Center (Ring 4) -> Ring 3 -> Ring 2 -> Ring 1 -> back to Ring 4
        double t = startTimeSec;
        const int ringOrder[7] = {4, 3, 2, 1, 2, 3, 4};
        for (int r : ringOrder) {
            bool any = false;
            for (size_t i = 0; i < pillars.size(); ++i) {
                if (pillars[i].ring == r) {
                    schedule_.push_back({t, static_cast<int>(i), 0.80f});
                    t += static_cast<double>(staggerSec_);
                    any = true;
                }
            }
            if (any) t += 0.25;
        }
        cycleDurationSec_ = std::max(4.0, (t - startTimeSec) + 2.0);
    } else if (mode_ == SequenceMode::FourVoiceRound) {
        // 4 overlapping voices staggered by 2 beats (Natya Shastra 8-matra round)
        double beat = 1.0;
        for (size_t i = 0; i < pillars.size(); ++i) {
            int voice = static_cast<int>(i % 4);
            double t = startTimeSec + static_cast<double>(voice) * 2.0 * beat +
                       static_cast<double>(i / 4) * 0.5 * beat;
            schedule_.push_back({t, static_cast<int>(i), 0.78f});
        }
        std::sort(schedule_.begin(), schedule_.end(),
                  [](const ScheduledStrike& a, const ScheduledStrike& b) {
                      return a.triggerTimeSec < b.triggerTimeSec;
                  });
        cycleDurationSec_ = schedule_.empty() ? 8.0 : (schedule_.back().triggerTimeSec - startTimeSec + 3.0);
    } else if (mode_ == SequenceMode::PilgrimWalk) {
        // Clockwise through pillars 1..N (2 seconds per pillar in interactive mode)
        double step = pillars.size() > 200 ? 0.5 : 2.0;
        for (size_t i = 0; i < pillars.size(); ++i) {
            schedule_.push_back({startTimeSec + static_cast<double>(i) * step, static_cast<int>(i), 0.85f});
        }
        cycleDurationSec_ = static_cast<double>(pillars.size()) * step + 2.0;
    } else if (mode_ == SequenceMode::GamelanLayers) {
        // Pitch-stratified kotekan layering across an 8-beat cycle
        // Low pillars strike every 8 beats, mid every 4/2, high every 1
        double beat = 0.75;
        for (size_t i = 0; i < pillars.size(); ++i) {
            float hz = pillars[i].baseHzAt440;
            if (pillars.size() > 200) {
                // Of a whole temple, every fifth pillar joins in, once or twice per cycle.
                if (i % 5) continue;
                for (int step = static_cast<int>(i / 5 % 16); step < 16; step += hz < 400 ? 16 : 8)
                    schedule_.push_back({startTimeSec + .5 * step * beat + (i / 80 % 4) * .05, static_cast<int>(i), .40f});
                continue;
            }
            const bool twin = model.presetId() == TemplePresetId::Halebidu125;
            // Stagger the registers to avoid a 125-voice unison on every beat.
            if (twin) {
                const int stride = hz <= 370 ? 16 : hz < 466 ? 8 : hz < 520 ? 4 : hz < 800 ? 2 : 1;
                const int phase = int(i % stride);
                for (int step=phase; step<16; step+=stride) {
                    schedule_.push_back({startTimeSec + .5*step*beat + (i/8 % 8)*.04,
                                         static_cast<int>(i), .33f});
                }
                continue;
            }
            int strideBeats = (hz < 105.0f) ? 8 : (hz < 130.0f ? 4 : (hz < 165.0f ? 2 : 1));
            for (int b = 0; b < 8; b += strideBeats) {
                double jitter = static_cast<double>(i % 3) * 0.04;
                schedule_.push_back({startTimeSec + static_cast<double>(b) * beat + jitter,
                                     static_cast<int>(i), 0.55f});
            }
        }
        std::sort(schedule_.begin(), schedule_.end(),
                  [](const ScheduledStrike& a, const ScheduledStrike& b) {
                      return a.triggerTimeSec < b.triggerTimeSec;
                  });
        cycleDurationSec_ = 8.0 * beat;
    }
}

void Sequencer::update(double currentTimeSec,
                       const TempleModel& model,
                       const std::function<void(int, float)>& onStrike,
                       const std::function<void(const Vec3&)>& onListenerMove) {
    if (!running_ || mode_ == SequenceMode::Manual) return;

    if (schedule_.empty()) {
        if (!resume_) cycleStartSec_ = currentTimeSec;
        rebuildSchedule(cycleStartSec_, model);
        while (resume_ && nextEventIdx_ < schedule_.size() &&
               schedule_[nextEventIdx_].triggerTimeSec < currentTimeSec) ++nextEventIdx_;
        resume_ = false;
    }

    while (nextEventIdx_ < schedule_.size() &&
           schedule_[nextEventIdx_].triggerTimeSec <= currentTimeSec) {
        const auto& ev = schedule_[nextEventIdx_];
        onStrike(ev.pillarIndex, ev.velocity);

        if (mode_ == SequenceMode::PilgrimWalk && onListenerMove &&
            ev.pillarIndex >= 0 && ev.pillarIndex < static_cast<int>(model.pillars().size())) {
            // Stand 1.5m inward from the active pillar along the pilgrim walk
            const Vec3& pp = model.pillars()[ev.pillarIndex].position;
            float r = std::sqrt(pp.x * pp.x + pp.z * pp.z);
            float scale = (r > 2.0f) ? ((r - 1.6f) / r) : 0.0f;
            onListenerMove({pp.x * scale, 1.6f, pp.z * scale});
        }
        ++nextEventIdx_;
    }

    if (currentTimeSec >= cycleStartSec_ + cycleDurationSec_) {
        cycleStartSec_ = currentTimeSec;
        rebuildSchedule(cycleStartSec_, model);
    }
}

} // namespace temple
