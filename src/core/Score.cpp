#include "core/Score.h"
#include "core/Patch.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace temple {
using json = nlohmann::json;

Score Score::parse(const json& args, const TempleModel& hall, uint32_t sampleRate) {
    auto number = [](const json& val, double lo, double hi, const char* field) {
        if (!val.is_number() || !(val.get<double>() >= lo && val.get<double>() <= hi))
            throw std::invalid_argument(std::string("Invalid or out-of-range ") + field);
        return val.get<double>();
    };
    auto index = [&](const json& id) {
        if (!id.is_number_integer() || id < 1 || id > kMaxPillars)
            throw std::invalid_argument("Pillar ID must be an integer in this hall");
        int idx = hall.findPillarIndexById(id.get<int>());
        if (idx < 0) throw std::invalid_argument("Unknown pillar " + id.dump());
        return idx;
    };
    auto setting = [&](const char* key, float fallback, float low, float high) {
        return args.contains(key) ? static_cast<float>(number(args.at(key), low, high, key)) : fallback;
    };
    Score s;
    s.bpm = setting("bpm", s.bpm, 20, 300);
    s.durationSec = static_cast<float>(number(args.at("duration_sec"), 0.5, 180, "duration_sec"));
    s.referenceA4Hz = setting("reference_a4_hz", s.referenceA4Hz, 380, 480);
    s.decayScale = setting("decay_scale", s.decayScale, 0.3f, 2.5f);
    s.stoneMorph = setting("stone_morph", s.stoneMorph, 0, 1);
    s.climbBeats = setting("climb_beats", s.climbBeats, 0.05f, 16);
    s.wet = setting("reverb_wet", s.wet, 0, 1);
    s.rt60Scale = setting("rt60_scale", s.rt60Scale, 0.3f, 3);
    if (args.contains("flute_octave_shift")) {
        if (!args.at("flute_octave_shift").is_number_integer())
            throw std::invalid_argument("flute_octave_shift must be an integer");
        s.fluteOctaveShift = static_cast<int>(setting("flute_octave_shift", 2, 0, 3));
    }

    const auto& groups = args.at("voices");
    if (!groups.is_object()) throw std::invalid_argument("Expected instrument to pillar IDs mapping");
    std::vector<bool> assigned(hall.pillars().size());
    for (const auto& [name, ids] : groups.items()) {
        InstrumentType type;
        if (!parseInstrumentType(name, type) || !ids.is_array())
            throw std::invalid_argument("Invalid voice group " + name);
        for (const auto& id : ids) {
            int idx = index(id);
            if (assigned[idx]) throw std::invalid_argument("Duplicate voice assignment " + id.dump());
            assigned[idx] = true;
            s.instruments.emplace_back(id.get<int>(), type);
        }
    }
    const auto& events = args.at("events");
    if (!events.is_array() || events.empty() || events.size() > 4096)
        throw std::invalid_argument("Supply 1 to 4096 events");
    const auto frames = static_cast<uint32_t>(s.durationSec * sampleRate);
    for (const auto& row : events) {
        if (!row.is_array() || row.size() < 3 || row.size() > 4)
            throw std::invalid_argument("Each event must be [beat, pillar_id, velocity] or [beat, pillar_id, velocity, touch]");
        double beat = number(row[0], 0, 900, "beat");
        auto frame = std::llround(beat * 60.0 * sampleRate / s.bpm);
        if (frame >= frames) throw std::invalid_argument("Event falls outside duration_sec");
        int idx = index(row[1]);
        if (!assigned[idx]) throw std::invalid_argument("Missing voice for pillar " + row[1].dump());
        float velocity = static_cast<float>(number(row[2], 0.001, 1, "velocity"));
        const auto& pillar = hall.pillars()[idx];
        const int touch = row.size() == 4 ? touchFromJson(row[3], &pillar, "Event touch") : Touch::Whole;
        spreadTouch(pillar, touch, [&](int tier, float at, float gain) {
            const auto when = frame + std::llround(at * s.climbBeats * 60.0 * sampleRate / s.bpm);
            if (when < frames) s.hits.push_back({static_cast<uint32_t>(when), idx, velocity * gain, tier});
        });
    }
    std::stable_sort(s.hits.begin(), s.hits.end(),
                     [](const Hit& a, const Hit& b) { return a.frame < b.frame; });
    return s;
}

} // namespace temple
