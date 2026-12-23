#pragma once

#include "core/TempleModel.h"
#include "core/Types.h"
#include <functional>
#include <vector>

namespace temple {

struct ScheduledStrike {
    double triggerTimeSec = 0.0;
    int pillarIndex = 0;
    float velocity = 0.85f;
};

class Sequencer {
public:
    void setMode(SequenceMode mode, const TempleModel& model, float staggerSec = 0.10f);
    SequenceMode mode() const { return mode_; }
    float staggerSec() const { return staggerSec_; }
    bool isRunning() const { return running_; }

    void start(double currentTimeSec);
    void stop();

    // Advance sequencer by dtSec; invokes onStrike(pillarIndex, velocity) and optional listener update
    void update(double currentTimeSec,
                const TempleModel& model,
                const std::function<void(int, float)>& onStrike,
                const std::function<void(const Vec3&)>& onListenerMove = nullptr);

private:
    void rebuildSchedule(double startTimeSec, const TempleModel& model);

    SequenceMode mode_ = SequenceMode::Manual;
    float staggerSec_ = 0.10f;
    bool running_ = false;
    double cycleStartSec_ = 0.0;
    double cycleDurationSec_ = 8.0;
    size_t nextEventIdx_ = 0;
    std::vector<ScheduledStrike> schedule_;
};

} // namespace temple
