#pragma once

#include "core/TempleModel.h"
#include <nlohmann/json_fwd.hpp>
#include <utility>

namespace temple {

// Immutable during playback. Resolve IDs and convert beats to absolute sample
// offsets before starting the audio device so simultaneous notes stay together.
struct Score {
    struct Hit {
        uint32_t frame;
        int index;
        float velocity;
        int tier; // -1 = the whole pillar
    };
    float bpm = 72;
    float climbBeats = 1;
    float durationSec = 0;
    float referenceA4Hz = 440;
    float decayScale = 1;
    float stoneMorph = 0.25f;
    int fluteOctaveShift = 2;
    float wet = 0.55f;
    float rt60Scale = 1;
    std::vector<std::pair<int, InstrumentType>> instruments;
    std::vector<Hit> hits;

    static Score parse(const nlohmann::json& args, const TempleModel& hall, uint32_t sampleRate);
};

} // namespace temple
