#include "core/Patch.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>

namespace temple {
using json = nlohmann::json;

namespace {
constexpr float kDegrees = 57.2957795f;
constexpr float kLoud = 0.95f, kNormal = 0.68f, kSoft = 0.36f;

[[noreturn]] void fail(const std::string& message) { throw std::invalid_argument(message); }

// Reads one object and remembers which keys were understood, so that a typo is
// reported instead of being silently ignored.
class Section {
public:
    Section(const json& object, std::string name) : object_(object), name_(std::move(name)) {
        if (!object.is_object()) fail(name_ + " must be an object");
    }
    void done() const {
        for (const auto& [key, value] : object_.items())
            if (std::find(seen_.begin(), seen_.end(), key) == seen_.end()) {
                std::string known;
                for (const auto& s : seen_) known += (known.empty() ? "" : ", ") + s;
                fail("Unknown field " + path(key) + ". Known fields: " + known);
            }
    }
    const json* find(const char* key) {
        seen_.push_back(key);
        auto it = object_.find(key);
        return it == object_.end() || it->is_null() ? nullptr : &*it;
    }
    void number(const char* key, float& out, float low, float high) {
        if (const json* v = find(key)) out = read(*v, path(key), low, high);
    }
    void integer(const char* key, int& out, int low, int high) {
        if (const json* v = find(key)) {
            if (!v->is_number_integer()) fail(path(key) + " must be a whole number");
            const auto n = v->get<int64_t>();
            if (n < low || n > high)
                fail(path(key) + " must be between " + std::to_string(low) + " and " + std::to_string(high));
            out = static_cast<int>(n);
        }
    }
    void flag(const char* key, bool& out) {
        if (const json* v = find(key)) {
            if (!v->is_boolean()) fail(path(key) + " must be true or false");
            out = v->get<bool>();
        }
    }
    std::string path(const std::string& key) const { return name_ == "patch" ? key : name_ + "." + key; }

    static float read(const json& v, const std::string& where, float low, float high) {
        if (!v.is_number()) fail(where + " must be a number");
        const double n = v.get<double>();
        if (!(n >= low && n <= high)) {
            char range[64];
            std::snprintf(range, sizeof(range), " must be between %g and %g", low, high);
            fail(where + range);
        }
        return static_cast<float>(n);
    }

private:
    const json& object_;
    std::string name_;
    std::vector<std::string> seen_;
};

int pillarIndex(const json& id, const TempleModel& hall, const std::string& where) {
    if (!id.is_number_integer() || id.get<int64_t>() < 1 || id.get<int64_t>() > kMaxPillars)
        fail(where + " must be a pillar ID in this hall");
    const int index = hall.findPillarIndexById(id.get<int>());
    if (index < 0) fail(where + ": this hall has no pillar " + id.dump());
    return index;
}

std::string choice(const json& v, const std::string& where) {
    if (!v.is_string()) fail(where + " must be text");
    return v.get<std::string>();
}

double tidy(double x) { return std::round(x * 1000.0) / 1000.0; }

// Everything a patch can touch, checked in full before the engine hears about it.
struct Setup {
    std::optional<TempleModel> newHall;
    std::optional<ListenerPose> listener;
    TuningChoice tuning;
    AcousticsParams room;
    VoiceParams voice;
    std::vector<InstrumentType> instruments;
    std::vector<bool> touched;
    LabSettings lab;
    std::optional<std::vector<LoopNote>> loop;
};

void readReader(const json& j, LabSettings& lab, const TempleModel& hall) {
    Section s(j, "reader");
    if (const json* v = s.find("mode"))
        if (!parseReader(choice(*v, "reader.mode"), lab.reader))
            fail("reader.mode must be off, radar, ripple, sweep, carving or rise");
    s.number("beats", lab.turnBeats, 0.5f, 256.0f);
    s.integer("arms", lab.arms, 1, 8);
    s.flag("reverse", lab.reverse);
    s.flag("around_listener", lab.aroundListener);
    s.number("angle_deg", lab.sweepAngle, -360.0f, 360.0f);
    s.integer("snap", lab.snap, 0, 8);
    s.integer("density", lab.density, 1, 32);
    s.number("chance", lab.chance, 0.0f, 1.0f);
    s.number("level", lab.level, 0.0f, 1.0f);
    if (const json* v = s.find("rings")) {
        if (!v->is_array()) fail("reader.rings must be a list such as [1,4]");
        lab.rings = 0;
        for (const auto& r : *v) {
            if (!r.is_number_integer() || r < 1 || r > 4) fail("reader.rings holds numbers from 1 to 4");
            lab.rings |= 1 << (r.get<int>() - 1);
        }
    }
    if (const json* v = s.find("pillar")) lab.carvedPillar = pillarIndex(*v, hall, "reader.pillar");
    s.flag("own_stone", lab.ownStone);
    s.flag("there_and_back", lab.thereAndBack);
    if (const json* v = s.find("touch")) lab.touch = touchFromJson(*v, nullptr, "reader.touch");
    if (const json* v = s.find("shape")) {
        const auto shape = choice(*v, "reader.shape");
        const auto at = std::find(kRippleKeys.begin(), kRippleKeys.end(), shape);
        if (at == kRippleKeys.end()) fail("reader.shape must be circle, square, triangle or star");
        lab.rippleShape = static_cast<RippleShape>(at - kRippleKeys.begin());
    }
    s.done();
}

void readGrid(const json& j, LabSettings& lab, const TempleModel& hall) {
    if (!j.is_array() || j.size() > kGridRows)
        fail("grid must be a list of up to " + std::to_string(kGridRows) + " rows");
    lab.rows = {};
    for (size_t i = 0; i < j.size(); ++i) {
        const std::string name = "grid[" + std::to_string(i) + "]";
        Section s(j[i], name);
        auto& row = lab.rows[i];
        const json* pillar = s.find("pillar");
        if (!pillar) fail(name + ".pillar is required");
        row.pillar = pillarIndex(*pillar, hall, name + ".pillar");
        const json* steps = s.find("steps");
        if (!steps || !textToSteps(choice(*steps, name + ".steps"), row))
            fail(name + ".steps must be 1 to 32 characters of X, x, o and .");
        s.flag("mute", row.mute);
        s.number("chance", row.chance, 0.0f, 1.0f);
        if (const json* v = s.find("touch")) row.touch = touchFromJson(*v, &hall.pillars()[row.pillar], name + ".touch");
        s.done();
    }
    lab.grid = !j.empty();
}

void readLoop(const json& j, Setup& setup, const TempleModel& hall) {
    Section s(j, "loop");
    s.integer("bars", setup.lab.loopBars, 1, 16);
    s.integer("snap", setup.lab.loopSnap, 0, 12);
    s.flag("mute", setup.lab.loopMute);
    if (const json* v = s.find("notes")) {
        if (!v->is_array() || v->size() > MusicLab::kMaxLoopNotes) fail("loop.notes must be a list of up to 1024 notes");
        std::vector<LoopNote> notes;
        for (const auto& n : *v) {
            if (!n.is_array() || n.size() < 3 || n.size() > 5)
                fail("Each loop note must be [beat, pillar_id, velocity], optionally followed by layer and touch");
            LoopNote note{};
            note.beat = Section::read(n[0], "loop note beat", 0.0f, 63.999f);
            note.pillar = pillarIndex(n[1], hall, "loop note pillar");
            note.velocity = Section::read(n[2], "loop note velocity", 0.01f, 1.0f);
            note.layer = n.size() >= 4 ? static_cast<int>(Section::read(n[3], "loop note layer", 1, 999)) : 1;
            if (n.size() == 5) note.touch = touchFromJson(n[4], &hall.pillars()[note.pillar], "loop note touch");
            notes.push_back(note);
        }
        setup.loop = std::move(notes);
    }
    s.done();
}

void readInstruments(const json& j, Setup& setup, const TempleModel& hall) {
    if (!j.is_object()) fail("instruments must be an object such as {\"all\":\"modal_bell\"}");
    const auto& pillars = hall.pillars();
    if (j.contains("all")) {
        InstrumentType type;
        if (!parseInstrumentType(choice(j["all"], "instruments.all"), type)) fail("instruments.all names an unknown instrument");
        std::fill(setup.instruments.begin(), setup.instruments.end(), type);
        std::fill(setup.touched.begin(), setup.touched.end(), true);
    }
    auto assign = [&](const json& where, InstrumentType type, const std::string& name) {
        if (where.is_string()) {
            const auto text = where.get<std::string>();
            if (text.size() == 6 && text.starts_with("ring ") && text[5] >= '1' && text[5] <= '4') {
                for (size_t i = 0; i < pillars.size(); ++i)
                    if (pillars[i].ring == text[5] - '0') {
                        setup.instruments[i] = type;
                        setup.touched[i] = true;
                    }
                return;
            }
            fail("instruments." + name + " accepts pillar IDs and \"ring 1\" to \"ring 4\"");
        }
        const int i = pillarIndex(where, hall, "instruments." + name);
        setup.instruments[i] = type;
        setup.touched[i] = true;
    };
    // Whole rings first, single pillars last, whatever order the keys arrive in.
    for (const bool rings : {true, false})
        for (const auto& [name, targets] : j.items()) {
            if (name == "all") continue;
            InstrumentType type;
            if (!parseInstrumentType(name, type)) fail("Unknown instrument " + name);
            const json list = targets.is_array() ? targets : json::array({targets});
            for (const auto& t : list)
                if (t.is_string() == rings) assign(t, type, name);
        }
}

Setup readSetup(const AudioEngine& engine, const json& patch) {
    if (!patch.is_object()) fail("A patch must be a JSON object");
    Setup setup;
    Section s(patch, "patch");
    s.find("patch");
    s.find("name");
    s.find("note");

    if (const json* v = s.find("temple")) {
        TemplePresetId id;
        if (!parseTemplePreset(choice(*v, "temple"), id))
            fail("temple must be belur, halebidu, el_castillo, stonehenge, suleymaniye or lepakshi");
        if (id != engine.temple().presetId()) {
            setup.newHall.emplace();
            if (!setup.newHall->loadPreset(id, engine.dataDir())) fail("Cannot load temple data");
        }
    }
    const TempleModel& hall = setup.newHall ? *setup.newHall : engine.temple();
    const auto& pillars = hall.pillars();
    setup.tuning = engine.tuningChoice();
    setup.voice = engine.voiceParams();
    setup.room = engine.acousticsParams();
    if (setup.newHall) {
        setup.room.enableBraggChirp = hall.room().enableBraggChirp;
        setup.room.enableHelmholtz = hall.room().enableHelmholtzJars;
    } else {
        setup.lab = engine.lab();
    }
    for (const auto& p : pillars) setup.instruments.push_back(p.instrument);
    setup.touched.resize(pillars.size());

    if (const json* v = s.find("listener")) {
        if (!v->is_array() || v->size() < 2 || v->size() > 3) fail("listener must be [x, z, yaw_degrees]");
        ListenerPose pose = setup.newHall ? hall.defaultListener() : engine.listenerPose();
        pose.pos.x = Section::read((*v)[0], "listener x", -200, 200);
        pose.pos.z = Section::read((*v)[1], "listener z", -200, 200);
        if (v->size() == 3) pose.yawRad = Section::read((*v)[2], "listener yaw", -360, 360) / kDegrees;
        setup.listener = pose;
    }
    if (const json* v = s.find("tuning")) {
        Section t(*v, "tuning");
        t.number("a4", setup.tuning.referenceA4Hz, 380, 480);
        if (const json* k = t.find("scale")) {
            const int scale = findScale(choice(*k, "tuning.scale"));
            if (scale < 0) {
                std::string known;
                for (const auto& each : kScales) known += std::string(known.empty() ? "" : ", ") + each.key;
                fail("tuning.scale must be one of " + known);
            }
            setup.tuning.scale = scale;
        }
        if (const json* k = t.find("root")) {
            const int pc = findPitchClass(choice(*k, "tuning.root"));
            if (pc < 0) fail("tuning.root must be a note such as A or C#");
            setup.tuning.rootPc = pc;
        }
        t.flag("just", setup.tuning.just);
        t.done();
    }
    if (const json* v = s.find("room")) {
        Section r(*v, "room");
        r.flag("enabled", setup.room.roomEnabled);
        r.number("early_gain", setup.room.earlyGain, 0, 1);
        r.number("reverb_wet", setup.room.reverbWet, 0, 1);
        r.number("rt60_scale", setup.room.rt60Scale, 0.3f, 3);
        r.number("dome_focus", setup.room.domeFocusGain, 0, 1);
        r.number("sound_speed", setup.room.soundSpeed, TempleAcoustics3D::kMinSoundSpeed, TempleAcoustics3D::kMaxSoundSpeed);
        r.number("sympathy", setup.room.sympathy, 0, 1);
        r.flag("stair_chirp", setup.room.enableBraggChirp);
        r.flag("clay_jars", setup.room.enableHelmholtz);
        r.done();
    }
    if (const json* v = s.find("voice")) {
        Section r(*v, "voice");
        r.number("stone_morph", setup.voice.stoneMorph, 0, 1);
        r.number("decay_scale", setup.voice.decayScale, 0.3f, 2.5f);
        r.integer("flute_octave_shift", setup.voice.fluteOctaveShift, 0, 3);
        r.number("hardness", setup.voice.hardness, 0, 1);
        r.number("shimmer", setup.voice.shimmer, 0, 1);
        if (const json* f = r.find("feet")) {
            const auto at = std::find(kFeetKeys.begin(), kFeetKeys.end(), choice(*f, "voice.feet"));
            if (at == kFeetKeys.end()) fail("voice.feet must be as_built, stand or hang");
            setup.voice.feet = static_cast<Feet>(at - kFeetKeys.begin());
        }
        r.done();
    }
    if (const json* v = s.find("instruments")) readInstruments(*v, setup, hall);

    auto& lab = setup.lab;
    if (const json* v = s.find("tempo")) {
        Section t(*v, "tempo");
        t.number("bpm", lab.bpm, 20, 300);
        t.number("swing", lab.swing, 0, 1);
        t.number("climb_beats", lab.climbBeats, 0.05f, 16);
        t.done();
    }
    s.flag("play", lab.playing);
    s.flag("click", lab.click);
    if (const json* v = s.find("seed")) {
        if (!v->is_number_integer() || v->get<int64_t>() < 0 || v->get<int64_t>() > 0xFFFFFFFFll)
            fail("seed must be a whole number from 0 to 4294967295");
        lab.seed = v->get<uint32_t>();
    }
    if (const json* v = s.find("reader")) readReader(*v, lab, hall);
    if (const json* v = s.find("grid")) readGrid(*v, lab, hall);
    s.flag("grid_on", lab.grid);
    if (const json* v = s.find("loop")) readLoop(*v, setup, hall);
    if (const json* v = s.find("drone")) {
        Section d(*v, "drone");
        d.flag("on", lab.drone);
        d.number("level", lab.droneLevel, 0, 1);
        d.done();
    }
    s.done();
    return setup;
}

void commit(AudioEngine& engine, const Setup& setup, bool reset, const json& patch) {
    if (setup.newHall && !engine.loadTemplePreset(setup.newHall->presetId())) fail("Cannot load temple data");
    if (reset && !setup.newHall) {
        // Same hall: end patterns and scores, but let the last notes ring into the new music.
        engine.stopSequencer();
        engine.setSequenceMode(SequenceMode::Manual);
        engine.stopScore();
        if (!setup.listener) engine.resetListenerToCenter4Pillars();
        if (!setup.loop) engine.setLoop({});
    }
    const auto& pillars = engine.temple().pillars();
    for (size_t i = 0; i < pillars.size(); ++i)
        if ((setup.touched[i] || reset) && pillars[i].instrument != setup.instruments[i])
            engine.setPillarInstrument(pillars[i].id, setup.instruments[i]);
    if (patch.contains("voice") || reset) engine.setVoiceParams(setup.voice);
    if (patch.contains("room") || reset || setup.newHall) engine.setAcousticsParams(setup.room);
    if (!(setup.tuning == engine.tuningChoice())) engine.setTuning(setup.tuning);
    if (setup.listener) engine.setListenerPose(*setup.listener);
    engine.setLab(setup.lab);
    if (setup.loop) engine.setLoop(*setup.loop);
    if (setup.lab.reader == ReaderMode::Carving && setup.lab.carvedPillar >= 0)
        engine.setSelectedPillarIndex(setup.lab.carvedPillar);
}

// Small repeatable generator for the idea maker
struct Dice {
    uint32_t state;
    explicit Dice(uint32_t seed) : state(seed * 2654435761u ^ 0x9E3779B9u) { if (!state) state = 1; next(); next(); }
    uint32_t next() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
    bool chance(float p) { return unit() < p; }
    int range(int low, int high) { return low + static_cast<int>(next() % static_cast<uint32_t>(high - low + 1)); }
    template <typename T, size_t N> const T& pick(const T (&items)[N]) { return items[next() % N]; }
};

// k onsets spread as evenly as possible over n steps, the pattern behind many
// drum traditions (Euclidean rhythm).
std::string evenSteps(int onsets, int length, int turn, bool accentFirst) {
    std::string s(length, '.');
    for (int i = 0; i < onsets; ++i) {
        const int at = (i * length / onsets + turn) % length;
        s[at] = i == 0 && accentFirst ? 'X' : 'x';
    }
    return s;
}

// Pillars from low to high, one per pitch, so grid rows do not double each other.
std::vector<int> pitchLadder(const TempleModel& hall) {
    std::vector<int> order(hall.pillars().size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return hall.pillars()[a].baseHzAt440 < hall.pillars()[b].baseHzAt440;
    });
    std::vector<int> out;
    float last = 0.0f;
    for (int i : order) {
        const float hz = hall.pillars()[i].baseHzAt440;
        if (hz > last * 1.03f) { out.push_back(i); last = hz; }
    }
    return out;
}

const char* const kFirstWords[] = {"Amber", "Slow", "Hidden", "Lotus", "Monsoon", "Copper", "Nine", "River",
                                   "Midnight", "Carved", "Dust", "Salt", "Quiet", "Turning", "Ember", "Saffron"};
const char* const kLastWords[] = {"Corridor", "Lamps", "Footsteps", "Ceiling", "Procession", "Bells", "Threshold",
                                  "Echo", "Courtyard", "Shadows", "Clockwork", "Rain", "Garden", "Orbit", "Hours"};

json readerIdea(Dice& dice, const TempleModel& hall) {
    const bool crowded = hall.pillars().size() > 80;
    const char* modes[] = {"radar", "radar", "ripple", "sweep", "carving"};
    const std::string mode = dice.pick(modes);
    const float beats[] = {8, 12, 16, 16, 24, 32};
    json r = {{"mode", mode}, {"beats", dice.pick(beats)}, {"reverse", dice.chance(.35f)}};
    const int snaps[] = {1, 2, 2, 3, 4, 4};
    r["snap"] = dice.pick(snaps);
    r["density"] = dice.range(1, crowded ? 2 : 3);
    r["level"] = tidy(.38 + .22 * dice.unit());
    r["chance"] = tidy(crowded ? .35 + .4 * dice.unit() : .6 + .4 * dice.unit());
    if (mode == "radar") r["arms"] = dice.range(1, 3);
    if (mode == "sweep") r["angle_deg"] = 15 * dice.range(0, 11);
    if (mode == "carving") {
        r["pillar"] = hall.pillars()[dice.next() % hall.pillars().size()].id;
        r["chance"] = 1.0;
        r["density"] = 4;
    }
    return r;
}
} // namespace

int touchFromJson(const json& v, const PillarSpec* pillar, const std::string& where) {
    const int most = pillar ? pillar->tierCount : kMaxTiers;
    if (v.is_number_integer()) {
        const auto n = v.get<int64_t>();
        if (n >= 1 && n <= most) return static_cast<int>(n);
    } else if (v.is_string()) {
        const auto at = std::find(kTouchKeys.begin(), kTouchKeys.end(), v.get<std::string>());
        if (at != kTouchKeys.end()) return -static_cast<int>(at - kTouchKeys.begin());
    }
    fail(where + " must be whole, up, down, up_down, chord or a tier from 1 to " + std::to_string(most) +
         (pillar ? " on pillar " + std::to_string(pillar->id) : ""));
}

json touchToJson(int touch) {
    return touch > 0 ? json(touch) : json(kTouchKeys[std::clamp(-touch, 0, static_cast<int>(kTouchKeys.size()) - 1)]);
}

std::string stepsToText(const GridRow& row) {
    std::string s;
    for (int i = 0; i < std::clamp(row.length, 1, kMaxGridSteps); ++i) {
        const float v = row.level[i];
        s += v <= 0.0f ? '.' : v > .5f * (kLoud + kNormal) ? 'X' : v > .5f * (kNormal + kSoft) ? 'x' : 'o';
    }
    return s;
}

bool textToSteps(const std::string& text, GridRow& row) {
    std::array<float, kMaxGridSteps> level{};
    int n = 0;
    for (char c : text) {
        if (c == ' ' || c == '|') continue; // Bar lines and spaces are for the reader
        if (n >= kMaxGridSteps) return false;
        if (c == 'X') level[n++] = kLoud;
        else if (c == 'x') level[n++] = kNormal;
        else if (c == 'o') level[n++] = kSoft;
        else if (c == '.' || c == '-' || c == '_') level[n++] = 0.0f;
        else return false;
    }
    if (!n) return false;
    row.level = level;
    row.length = n;
    return true;
}

json patchToJson(const AudioEngine& engine) {
    const auto& hall = engine.temple();
    const auto& pillars = hall.pillars();
    const auto& tuning = engine.tuningChoice();
    const auto room = engine.acousticsParams();
    const auto voice = engine.voiceParams();
    const auto& lab = engine.lab();
    const auto pose = engine.listenerPose();

    // Name the most common voice once and list the exceptions.
    std::array<int, kInstrumentCount> uses{};
    for (const auto& p : pillars) ++uses[static_cast<int>(p.instrument)];
    const auto common = static_cast<InstrumentType>(std::max_element(uses.begin(), uses.end()) - uses.begin());
    json instruments = {{"all", instrumentTypeName(common)}};
    for (const auto& p : pillars)
        if (p.instrument != common) instruments[instrumentTypeName(p.instrument)].push_back(p.id);

    auto id = [&](int index) { return pillars[std::clamp(index, 0, static_cast<int>(pillars.size()) - 1)].id; };
    json rings = json::array();
    for (int r = 0; r < 4; ++r) if (lab.rings >> r & 1) rings.push_back(r + 1);
    json grid = json::array();
    for (const auto& row : lab.rows)
        if (row.pillar >= 0) {
            grid.push_back({{"pillar", id(row.pillar)}, {"steps", stepsToText(row)},
                            {"mute", row.mute}, {"chance", tidy(row.chance)}});
            if (row.touch) grid.back()["touch"] = touchToJson(row.touch);
        }
    json notes = json::array();
    for (const auto& n : engine.loop()) {
        notes.push_back({tidy(n.beat), id(n.pillar), tidy(n.velocity), std::max(1, n.layer)});
        if (n.touch) notes.back().push_back(touchToJson(n.touch));
    }

    return {
        {"patch", 1},
        {"temple", templePresetName(hall.presetId())},
        {"listener", {tidy(pose.pos.x), tidy(pose.pos.z), tidy(pose.yawRad * kDegrees)}},
        {"tuning", {{"a4", tidy(tuning.referenceA4Hz)}, {"scale", kScales[tuning.scale].key},
                    {"root", kPitchNames[tuning.rootPc]}, {"just", tuning.just}}},
        {"room", {{"enabled", room.roomEnabled}, {"early_gain", tidy(room.earlyGain)},
                  {"reverb_wet", tidy(room.reverbWet)}, {"rt60_scale", tidy(room.rt60Scale)},
                  {"dome_focus", tidy(room.domeFocusGain)}, {"sound_speed", tidy(room.soundSpeed)},
                  {"sympathy", tidy(room.sympathy)}, {"stair_chirp", room.enableBraggChirp},
                  {"clay_jars", room.enableHelmholtz}}},
        {"voice", {{"stone_morph", tidy(voice.stoneMorph)}, {"decay_scale", tidy(voice.decayScale)},
                   {"flute_octave_shift", voice.fluteOctaveShift}, {"hardness", tidy(voice.hardness)},
                   {"shimmer", tidy(voice.shimmer)}, {"feet", kFeetKeys[static_cast<int>(voice.feet)]}}},
        {"instruments", instruments},
        {"tempo", {{"bpm", tidy(lab.bpm)}, {"swing", tidy(lab.swing)}, {"climb_beats", tidy(lab.climbBeats)}}},
        {"play", lab.playing},
        {"seed", lab.seed},
        {"click", lab.click},
        {"reader", {{"mode", kReaderKeys[static_cast<int>(lab.reader)]}, {"beats", tidy(lab.turnBeats)},
                    {"arms", lab.arms}, {"reverse", lab.reverse}, {"around_listener", lab.aroundListener},
                    {"angle_deg", tidy(lab.sweepAngle)}, {"snap", lab.snap}, {"density", lab.density},
                    {"chance", tidy(lab.chance)}, {"level", tidy(lab.level)}, {"rings", rings},
                    {"pillar", id(lab.carvedPillar)}, {"own_stone", lab.ownStone},
                    {"touch", touchToJson(lab.touch)}, {"there_and_back", lab.thereAndBack},
                    {"shape", kRippleKeys[static_cast<int>(lab.rippleShape)]}}},
        {"grid", grid},
        {"grid_on", lab.grid},
        {"loop", {{"bars", lab.loopBars}, {"snap", lab.loopSnap}, {"mute", lab.loopMute}, {"notes", notes}}},
        {"drone", {{"on", lab.drone}, {"level", tidy(lab.droneLevel)}}},
    };
}

void applyPatch(AudioEngine& engine, const json& patch) {
    commit(engine, readSetup(engine, patch), false, patch);
}

void loadPatch(AudioEngine& engine, const json& patch) {
    auto first = readSetup(engine, patch);
    // Read it again on top of a hall nobody has touched.
    const auto onHeap = std::make_unique<AudioEngine>(); // Too large for a small stack
    AudioEngine& fresh = *onHeap;
    if (!fresh.initialize(first.newHall ? first.newHall->presetId() : engine.temple().presetId(), engine.dataDir()))
        fail("Cannot load temple data");
    auto setup = readSetup(fresh, patch);
    setup.newHall = std::move(first.newHall);
    commit(engine, setup, true, patch);
}

void loadPatchFile(AudioEngine& engine, const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) fail("Cannot open " + path.filename().string());
    json patch;
    try {
        patch = json::parse(file);
    } catch (const json::exception&) {
        fail(path.filename().string() + " is not valid JSON");
    }
    loadPatch(engine, patch);
}

json surprisePatch(const TempleModel& hall, uint32_t seed) {
    Dice dice(seed);
    const char* scales[] = {"bhupali", "malkauns", "durga", "yaman", "kafi", "bhairavi", "bhairav",
                            "minor_pent", "slendro_like", "todi", "as_built", "malkauns", "bhupali"};
    const char* roots[] = {"A", "A", "D", "C", "G", "E", "F#"};
    const std::string scale = dice.pick(scales);

    json patch = {
        {"patch", 1},
        {"name", std::string(dice.pick(kFirstWords)) + " " + dice.pick(kLastWords)},
        {"temple", templePresetName(hall.presetId())},
        {"seed", seed},
        {"play", true},
        {"tuning", {{"scale", scale}, {"root", scale == "as_built" ? "A" : dice.pick(roots)}, {"just", true}}},
    };
    const bool brisk = dice.chance(.45f);
    patch["tempo"] = {{"bpm", brisk ? dice.range(84, 126) : dice.range(46, 80)},
                      {"swing", dice.chance(.35f) ? tidy(.3 + .6 * dice.unit()) : 0.0}};

    // One voice per ring, from the walls inwards.
    static const char* const palettes[][4] = {
        {"modal_bell", "plucked_string", "modal_bell", "bansuri_flute"},
        {"temple_drum", "plucked_string", "glass_mallet", "modal_bell"},
        {"glass_mallet", "modal_bell", "plucked_string", "temple_drum"},
        {"modal_bell", "modal_bell", "glass_mallet", "plucked_string"},
        {"plucked_string", "glass_mallet", "bansuri_flute", "modal_bell"},
        {"temple_drum", "glass_mallet", "plucked_string", "bansuri_flute"},
        {"modal_bell", "profile_wavetable", "glass_mallet", "modal_bell"},
    };
    const auto& palette = palettes[dice.next() % std::size(palettes)];
    json instruments = {{"all", palette[0]}};
    for (int ring = 2; ring <= 4; ++ring) instruments[palette[ring - 1]].push_back("ring " + std::to_string(ring));

    const bool useReader = dice.chance(.85f);
    if (useReader) {
        json& r = patch["reader"] = readerIdea(dice, hall);
        // Many pillars are stacks of blocks. Let some ideas run through them.
        const bool large = hall.pillars().size() > 200;
        if (dice.chance(large ? .30f : .12f)) {
            r["mode"] = "rise";
            for (const char* key : {"arms", "angle_deg", "pillar"}) r.erase(key);
            r["density"] = dice.range(2, 4);
        }
        const std::string mode = r["mode"];
        if (mode == "carving") r["own_stone"] = dice.chance(.4f);
        else if (mode != "rise" && dice.chance(.4f)) {
            const char* touches[] = {"up", "down", "up", "up_down", "chord"};
            const float climbs[] = {.5f, .5f, 1, 2};
            r["touch"] = dice.pick(touches);
            r["density"] = 1;
            patch["tempo"]["climb_beats"] = dice.pick(climbs);
        }
        if (mode == "ripple") r["shape"] = kRippleKeys[dice.next() % kRippleShapeCount];
        r["there_and_back"] = dice.chance(mode == "rise" ? .6f : .2f);
        if (large && mode != "carving") {
            const json zones[] = {{4}, {3, 4}, {4}, {2, 4}, {1, 2, 3, 4}, {2}};
            r["rings"] = zones[dice.next() % std::size(zones)];
            r["snap"] = std::max(1, r["snap"].get<int>());
        }
    }
    if (!useReader || dice.chance(.6f)) {
        const auto ladder = pitchLadder(hall);
        const int voices = std::min<int>(dice.range(3, 5), static_cast<int>(ladder.size()));
        json grid = json::array();
        const int lengths[] = {16, 16, 12, 10, 14, 7};
        for (int v = 0; v < voices; ++v) {
            const auto& pillar = hall.pillars()[ladder[v * (ladder.size() - 1) / std::max(1, voices - 1)]];
            const int length = v == 0 ? 16 : dice.pick(lengths);
            const int hits = v == 0 ? dice.range(2, 5) : dice.range(1, std::max(2, length / 4));
            grid.push_back({{"pillar", pillar.id},
                            {"steps", evenSteps(hits, length, v == 0 ? 0 : dice.range(0, length - 1), true)},
                            {"chance", v == 0 ? 1.0 : tidy(.7 + .3 * dice.unit())}});
            if (v && dice.chance(.35f)) grid.back()["touch"] = dice.range(1, pillar.tierCount);
            if (v == 0) instruments["temple_drum"].push_back(pillar.id);
        }
        patch["grid"] = grid;
    }
    patch["instruments"] = instruments;
    // A lone reader may take a while to reach its first pillar.
    patch["drone"] = {{"on", !patch.contains("grid") || dice.chance(.6f)}, {"level", tidy(.25 + .2 * dice.unit())}};
    patch["voice"] = {{"hardness", tidy(.25 + .55 * dice.unit())}, {"shimmer", tidy(.1 + .5 * dice.unit())},
                      {"stone_morph", tidy(dice.unit())}, {"decay_scale", tidy(brisk ? .5 + .5 * dice.unit() : .9 + .7 * dice.unit())},
                      {"flute_octave_shift", dice.range(1, 2)}};
    patch["room"] = {{"sympathy", tidy(.15 + .4 * dice.unit())},
                     {"sound_speed", dice.chance(.2f) ? 170.0 : 343.0},
                     {"reverb_wet", tidy(.4 + .25 * dice.unit())}};
    return patch;
}

json variationPatch(const AudioEngine& engine, uint32_t seed) {
    Dice dice(seed ^ 0x5bd1e995u);
    const auto& hall = engine.temple();
    json now = patchToJson(engine);
    json patch = {{"play", true}, {"seed", seed}};
    const json idea = surprisePatch(hall, seed);

    // Two or three changes are enough to sound new and still related.
    int changes = dice.range(2, 3);
    if (now["reader"]["mode"] != "off" && dice.chance(.8f)) {
        json& r = patch["reader"];
        switch (dice.range(0, 4)) {
            case 0: r["reverse"] = !now["reader"]["reverse"].get<bool>(); break;
            case 1: r["arms"] = 1 + now["reader"]["arms"].get<int>() % 3; break;
            case 3: r["touch"] = now["reader"]["touch"] == "whole" ? dice.chance(.5f) ? "up" : "chord" : "whole"; break;
            case 2: r["beats"] = std::clamp(now["reader"]["beats"].get<float>() * (dice.chance(.5f) ? .5f : 2.f), 4.f, 64.f); break;
            default: r["snap"] = now["reader"]["snap"].get<int>() == 3 ? 4 : 3; break;
        }
        --changes;
    }
    if (!now["grid"].empty() && changes > 0) {
        json grid = now["grid"];
        auto& row = grid[dice.next() % grid.size()];
        std::string steps = row["steps"];
        std::rotate(steps.begin(), steps.begin() + dice.range(1, std::max(1, static_cast<int>(steps.size()) - 1)) % steps.size(), steps.end());
        row["steps"] = steps;
        patch["grid"] = grid;
        patch["grid_on"] = now["grid_on"];
        --changes;
    }
    if (changes > 0 && dice.chance(.6f)) {
        const char* voices[] = {"modal_bell", "glass_mallet", "plucked_string", "bansuri_flute", "temple_drum"};
        patch["instruments"] = {{dice.pick(voices), "ring " + std::to_string(dice.range(1, 4))}};
        --changes;
    }
    if (changes > 0) patch["tuning"] = idea["tuning"];
    return patch;
}

} // namespace temple
