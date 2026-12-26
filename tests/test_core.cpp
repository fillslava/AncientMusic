#include "core/Patch.h"
#include "core/PillarShape.h"
#include "dsp/AudioEngine.h"
#include "dsp/WavWriter.h"
#include "live/LiveLink.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <nlohmann/json.hpp>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void check(bool cond, const std::string& msg) {
    if (cond) {
        std::cout << "[PASS] " << msg << "\n";
    } else {
        std::cerr << "[FAIL] " << msg << "\n";
        ++gFailures;
    }
}

bool isBufferFiniteAndNonZero(const std::vector<float>& buf, float& outRms, float& outPeak) {
    double sumSq = 0.0;
    float peak = 0.0f;
    for (float s : buf) {
        if (!std::isfinite(s)) return false;
        float a = std::abs(s);
        peak = std::max(peak, a);
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }
    outRms = static_cast<float>(std::sqrt(sumSq / std::max<size_t>(1, buf.size())));
    outPeak = peak;
    return outRms > 1e-4f && peak <= 1.0001f;
}

// Strikes seen by the display during a stretch of rendering
size_t strikesIn(temple::AudioEngine& engine, float seconds, std::vector<float>* keep = nullptr) {
    std::vector<float> audio;
    const double from = engine.snapshotTelemetry().audioTimeSec;
    engine.renderOffline(seconds, audio, false);
    size_t n = 0;
    for (const auto& w : engine.snapshotTelemetry().activeWavefronts) n += w.startTimeSec >= from;
    if (keep) *keep = std::move(audio);
    return n;
}

float rmsOf(const std::vector<float>& buf) {
    double sum = 0;
    for (float s : buf) sum += double(s) * s;
    return static_cast<float>(std::sqrt(sum / std::max<size_t>(1, buf.size())));
}

bool refuses(temple::AudioEngine& engine, const char* patch, const char* word) {
    const auto before = temple::patchToJson(engine);
    try {
        temple::applyPatch(engine, nlohmann::json::parse(patch));
    } catch (const std::invalid_argument& e) {
        return std::string(e.what()).find(word) != std::string::npos && temple::patchToJson(engine) == before;
    }
    return false;
}

// Strength of one frequency in the left ear
float toneIn(const std::vector<float>& stereo, float hz) {
    double re = 0, im = 0;
    const size_t frames = stereo.size() / 2;
    for (size_t i = 0; i < frames; ++i) {
        const double hann = .5 - .5 * std::cos(6.283185307 * i / frames);
        re += hann * stereo[2 * i] * std::cos(6.283185307 * hz * i / 48000);
        im += hann * stereo[2 * i] * std::sin(6.283185307 * hz * i / 48000);
    }
    return static_cast<float>(std::hypot(re, im) / frames);
}

// Pillars as stacks of blocks, and the temple of 781 of them
void checkBlocks() {
    using namespace temple;
    using nlohmann::json;
    AudioEngine engine;
    engine.initialize(TemplePresetId::Belur42, "data");
    std::vector<float> audio;

    // Shape: every hall, every pillar
    bool stacked = true, wideIsLow = true, found = true;
    for (int h = 0; h < kTemplePresetCount; ++h) {
        TempleModel hall;
        hall.loadPreset(static_cast<TemplePresetId>(h), engine.dataDir());
        for (const auto& p : hall.pillars()) {
            stacked &= p.tierCount >= 1 && p.tierCount <= kMaxTiers && p.tiers[0].low == 0 &&
                       std::abs(p.tiers[p.tierCount - 1].high - 1) < 1e-5f;
            for (int i = 0; i < p.tierCount; ++i) {
                const auto& t = p.tiers[i];
                stacked &= t.high > t.low && t.width > 0 && (!i || t.low == p.tiers[i - 1].high);
                found &= tierAt(p, t.middle()) == i;
                for (int k = 0; k < i; ++k)
                    wideIsLow &= (t.width >= p.tiers[k].width) == (t.ratio <= p.tiers[k].ratio) || std::abs(t.ratio - p.tiers[k].ratio) < 1e-4f;
            }
        }
    }
    check(stacked && found, "Blocks fill every pillar from floor to top without a gap");
    check(wideIsLow, "Wider blocks have lower notes");

    // Touches
    const auto& pillar = engine.temple().pillars()[40];
    auto runs = [&](int touch) {
        std::vector<int> order;
        float last = -1;
        bool rising = true;
        spreadTouch(pillar, touch, [&](int tier, float wait, float) { order.push_back(tier); rising &= wait >= last; last = wait; });
        if (!rising) order.clear();
        return order;
    };
    const auto up = runs(Touch::Up);
    auto down = runs(Touch::Down);
    std::reverse(down.begin(), down.end());
    check(up.size() == static_cast<size_t>(pillar.tierCount) && up.front() == 0 && up == down &&
          runs(Touch::Whole) == std::vector<int>{-1} && runs(2) == std::vector<int>{1} &&
          runs(Touch::Chord).size() == up.size() && runs(Touch::UpDown).size() == 2 * up.size() - 1,
          "A touch plays one block, runs through them both ways or strikes all");

    // Sound of single blocks, without hall or neighbours
    auto dry = engine.acousticsParams();
    dry.roomEnabled = false;
    dry.sympathy = 0;
    engine.setAcousticsParams(dry);
    int low = 0, high = 0;
    for (int i = 0; i < pillar.tierCount; ++i) {
        if (pillar.tiers[i].ratio < pillar.tiers[low].ratio) low = i;
        if (pillar.tiers[i].ratio > pillar.tiers[high].ratio) high = i;
    }
    auto block = [&](int tier) {
        engine.silenceAll();
        engine.strikePillarByIndex(40, .8f, 0, tier + 1);
        engine.renderOffline(1.0f, audio, false);
        return toneIn(audio, engine.tierHz(pillar, tier)) / (1e-9f + toneIn(audio, engine.tierHz(pillar, tier == low ? high : low)));
    };
    check(engine.tierHz(pillar, high) > 1.1f * engine.tierHz(pillar, low) && block(low) > 3 && block(high) > 3,
          "Each block rings at its own frequency");
    engine.silenceAll();
    engine.strikePillarByIndex(40, .8f, 0, Touch::Chord);
    engine.renderOffline(.2f, audio, false);
    std::set<int> ringing;
    for (const auto& t : engine.snapshotTelemetry().ringingTiers) if (t.pillar == 40) ringing.insert(t.tier);
    check(ringing.size() == static_cast<size_t>(pillar.tierCount), "All blocks of a pillar can ring together");

    // The temple of the hanging pillar
    check(engine.loadTemplePreset(TemplePresetId::Lepakshi), "Loaded Lepakshi");
    const auto& hall = engine.temple();
    std::map<std::string, int> zones;
    std::set<int> ids;
    int hanging = 0;
    bool apart = true;
    for (size_t i = 0; i < hall.pillars().size(); ++i) {
        const auto& p = hall.pillars()[i];
        ++zones[p.ringName];
        ids.insert(p.id);
        hanging += p.hanging;
        for (size_t k = 0; k < i; ++k)
            apart &= std::hypot(p.position.x - hall.pillars()[k].position.x, p.position.z - hall.pillars()[k].position.z) > 1.6f;
    }
    check(ids.size() == 781 && zones.size() == 8 && zones["dance hall"] == 70 && zones["cloister"] == 363 &&
          zones["marriage hall"] == 38 && zones["hall of creepers"] == 42 && zones["swing pavilion"] == 4,
          "781 pillars in eight parts of the temple");
    check(apart && hanging == 1 && hall.findPillarById(34)->hanging, "One pillar hangs, and none stand in each other");

    engine.setAcousticsParams(dry);
    const int sky = hall.findPillarIndexById(34);
    const float whole = engine.pillarHz(hall.pillars()[sky]), hum = whole * PillarVoice::kHangingHum;
    auto humOf = [&](Feet feet) {
        engine.silenceAll();
        auto voice = engine.voiceParams();
        voice.feet = feet;
        engine.setVoiceParams(voice);
        engine.setListenerPose({{hall.pillars()[sky].position.x + 1.5f, 1.6f, hall.pillars()[sky].position.z}, 0});
        engine.strikePillarByIndex(sky, .9f);
        engine.renderOffline(1.5f, audio, false);
        return toneIn(audio, hum);
    };
    const float hangs = humOf(Feet::AsBuilt), stands = humOf(Feet::AllStand);
    check(hangs > 20 * stands && hangs > 1e-4f, "The hanging pillar hums, and stops when it stands on the floor");

    engine.setVoiceParams({});
    engine.silenceAll();
    engine.strikeAllPillars(.5f);
    engine.renderOffline(.5f, audio, false);
    float rms = 0, peak = 0;
    const bool alive = isBufferFiniteAndNonZero(audio, rms, peak);
    check(alive && peak <= 1 && engine.voicesInUse() <= AudioEngine::kVoices, "Striking all 781 at once stays within the voices there are");
    engine.renderOffline(1.0f, audio, false);
    engine.silenceAll();
    engine.renderOffline(.2f, audio, false);
    check(rmsOf(audio) == 0 && engine.voicesInUse() == 0, "Silence frees every voice");

    // Each reader meets each pillar once per pass, whatever parts of the temple take part
    const std::vector<float> pitches(hall.pillars().size(), 440.0f);
    auto strikes = std::make_unique<std::array<MusicLab::Strike, MusicLab::kMaxStrikes>>();
    bool fair = true;
    for (int mode : {1, 2, 3, 5})
        for (int rings = 1; rings < 16; ++rings)
            for (bool back : {false, true}) {
                MusicLab lab;
                lab.reset(hall);
                LabSettings s;
                s.playing = true;
                s.bpm = 60;
                s.turnBeats = 8;
                s.snap = 0;
                s.reader = static_cast<ReaderMode>(mode);
                s.rippleShape = static_cast<RippleShape>(rings % kRippleShapeCount);
                s.rings = rings;
                s.thereAndBack = back;
                lab.configure(s);
                size_t hits = 0, expected = 0;
                for (int i = 0; i < 400; ++i) hits += lab.advance(.02, hall, pitches, {}, *strikes);
                for (const auto& p : hall.pillars())
                    if (rings >> (p.ring - 1) & 1) expected += mode != 5 ? 1 + back : back ? 2 * p.tierCount - 1 : p.tierCount;
                // On the way there and back, a stone on the starting line of the arm counts once.
                fair &= hits + (back ? 8 : 2) >= expected && hits <= expected + 2;
            }
    check(fair, "Every reader meets each stone once per pass in every part of the temple");
    engine.setListenerPose({{0, 1.6f, -8}, 0});

    // Patches carry all of it
    const auto wish = json::parse(R"({"temple":"lepakshi","voice":{"feet":"hang"},"tempo":{"climb_beats":2.5},
        "reader":{"mode":"ripple","shape":"star","touch":"up_down","there_and_back":true,"own_stone":true},
        "grid":[{"pillar":34,"steps":"X...","touch":3},{"pillar":1,"steps":"x...","touch":"down"}],
        "loop":{"bars":2,"notes":[[0,34,0.8,1,"chord"],[1,34,0.8,1,2],[2,34,0.8]]}})");
    loadPatch(engine, wish);
    engine.renderOffline(.01f, audio, false);
    const auto kept = patchToJson(engine);
    bool same = kept["voice"]["feet"] == "hang" && kept["tempo"]["climb_beats"] == 2.5;
    for (const auto& [key, value] : wish["reader"].items()) same &= kept["reader"][key] == value;
    same &= kept["grid"][0]["touch"] == 3 && kept["grid"][1]["touch"] == "down" &&
            kept["loop"]["notes"][0][4] == "chord" && kept["loop"]["notes"][1][4] == 2 && kept["loop"]["notes"][2].size() == 4;
    loadPatch(engine, kept);
    engine.renderOffline(.01f, audio, false);
    check(same && patchToJson(engine) == kept, "Touches, climbs and feet survive saving and loading");
    check(refuses(engine, R"({"grid":[{"pillar":34,"steps":"x","touch":99}]})", "touch") &&
          refuses(engine, R"({"reader":{"touch":"sideways"}})", "up_down") &&
          refuses(engine, R"({"voice":{"feet":"fly"}})", "hang"), "A wrong touch is explained and changes nothing");
}

// Patterns, tuning, loop, patches and the live link
void checkMusicLab() {
    using namespace temple;
    using nlohmann::json;
    AudioEngine engine;
    engine.initialize(TemplePresetId::Belur42, "data");
    std::vector<float> audio;

    engine.setSequenceMode(SequenceMode::PilgrimWalk);
    engine.startSequencer();
    engine.renderOffline(6.0f, audio, false);
    engine.setSequenceMode(SequenceMode::OutwardStagger, 0.1f);
    check(strikesIn(engine, 0.05f) <= 2, "Changing the pattern while it plays does not fire everything at once");
    engine.setSequenceMode(SequenceMode::OutwardStagger, 0.2f);
    check(strikesIn(engine, 0.05f) <= 2, "Changing the spacing keeps the place in the pattern");
    engine.silenceAll();

    // Scales
    TuningChoice choice;
    choice.scale = findScale("malkauns");
    choice.rootPc = findPitchClass("D");
    engine.setTuning(choice);
    bool inScale = true;
    for (const auto& p : engine.temple().pillars()) {
        const float steps = 12.0f * std::log2(engine.pillarHz(p) / choice.fromSa(24));
        const int pc = ((static_cast<int>(std::lround(steps)) % 12) + 12) % 12;
        inScale &= std::abs(steps - std::round(steps)) < 0.2f && (kScales[choice.scale].mask >> pc & 1);
        inScale &= std::abs(12.0f * std::log2(engine.pillarHz(p) / p.baseHzAt440)) < 2.6f;
    }
    check(inScale, "A scale moves every pillar to its nearest allowed note");
    engine.setTuning({});
    check(engine.pillarHz(engine.temple().pillars()[0]) == engine.temple().pillars()[0].baseHzAt440,
          "As built restores the measured pitches");

    // Readers
    LabSettings lab;
    lab.playing = true;
    lab.bpm = 120;
    lab.turnBeats = 4;
    lab.snap = 0;
    lab.density = 32;
    lab.reader = ReaderMode::Radar;
    lab.level = 0;
    engine.setLab(lab);
    engine.renderOffline(1.0f, audio, false);
    check(std::all_of(audio.begin(), audio.end(), [](float v) { return std::abs(v) < 1e-6f; }), "Loudness 0 is silent");
    lab.level = LabSettings{}.level;
    engine.silenceAll();
    const char* readers[] = {"radar", "ripple", "sweep"};
    for (int mode = 1; mode <= 3; ++mode) {
        engine.silenceAll();
        lab.reader = static_cast<ReaderMode>(mode);
        engine.setLab(lab);
        const size_t n = strikesIn(engine, 1.999f);
        check(n >= 41 && n <= 42, std::string("One pass of the ") + readers[mode - 1] +
              " reader strikes each pillar once (" + std::to_string(n) + ")");
    }
    engine.silenceAll();
    lab.reader = ReaderMode::Carving;
    lab.carvedPillar = 40;
    engine.setLab(lab);
    const size_t mouldings = strikesIn(engine, 1.999f);
    check(mouldings >= 4 && mouldings == static_cast<size_t>(engine.snapshotTelemetry().lab.carvedCount),
          "The carving reader plays each moulding of one shaft (" + std::to_string(mouldings) + ")");
    engine.silenceAll();
    lab.reader = ReaderMode::Radar;
    lab.snap = 4;
    lab.density = 1;
    engine.setLab(lab);
    check(strikesIn(engine, 1.99f) <= 16, "Density limits strikes per step");

    // Grid: exact step times and drifting row lengths
    engine.silenceAll();
    const double start = std::ceil(engine.snapshotTelemetry().audioTimeSec * 1500) / 1500; // Next control tick
    applyPatch(engine, json::parse(R"({"play":true,"tempo":{"bpm":150,"swing":0},"reader":{"mode":"off"},
        "grid":[{"pillar":39,"steps":"X..."},{"pillar":7,"steps":"x.."}]})"));
    engine.renderOffline(1.25f, audio, false); // 12.5 sixteenths of 0.1 s
    int a = 0, b = 0;
    bool onTime = true;
    for (const auto& w : engine.snapshotTelemetry().activeWavefronts) {
        if (w.startTimeSec < start) continue;
        (w.pillarId == 39 ? a : b)++;
        const double grid = (w.startTimeSec - start) * 10;
        onTime &= std::abs(grid - std::round(grid)) < 0.02;
    }
    check(a == 4 && b == 5 && onTime, "Grid rows of different lengths repeat on their own cycle, on time");

    // Loop: the first note starts the clock, repeats follow, undo removes the layer
    engine.silenceAll();
    applyPatch(engine, json::parse(R"({"play":true,"grid_on":false,"tempo":{"bpm":240},"loop":{"bars":1,"snap":4,"notes":[]}})"));
    engine.toggleLoopRecord();
    engine.playPillar(3, .8f);
    size_t first = strikesIn(engine, .5f);
    engine.playPillar(5, .7f);
    first += strikesIn(engine, .45f);
    engine.toggleLoopRecord();
    engine.renderOffline(.01f, audio, false);
    const auto loop = engine.loop();
    check(first == 2 && loop.size() == 2 && loop[0].beat == 0 && loop[1].beat == 2, "The loop keeps played notes on the beat");
    check(strikesIn(engine, 2.0f) == 4, "The loop repeats both notes on every pass");
    const auto saved = patchToJson(engine);
    engine.toggleLoopRecord();
    engine.playPillar(8, .8f);
    engine.renderOffline(.2f, audio, false);
    engine.toggleLoopRecord();
    engine.undoLoopLayer();
    engine.renderOffline(.05f, audio, false);
    check(engine.loop().size() == 2, "Undo removes only the newest layer");

    // Patches
    loadPatch(engine, saved);
    engine.renderOffline(.01f, audio, false);
    check(patchToJson(engine) == saved, "A saved patch loads back unchanged");
    check(refuses(engine, R"({"tempo":{"bpm":100},"raeder":{}})", "raeder") &&
          refuses(engine, R"({"tempo":{"bpm":9000}})", "tempo.bpm") &&
          refuses(engine, R"({"tempo":{"bpm":99},"grid":[{"pillar":77,"steps":"x"}]})", "77") &&
          refuses(engine, R"({"tuning":{"scale":"nope"}})", "malkauns"),
          "A faulty patch names its mistake and changes nothing");
    for (const auto& file : std::filesystem::directory_iterator(engine.dataDir() / "patches")) {
        loadPatchFile(engine, file.path());
        engine.renderOffline(1.0f, audio, false);
        engine.renderOffline(5.0f, audio, false);
        float rms = 0, peak = 0;
        const bool good = isBufferFiniteAndNonZero(audio, rms, peak);
        const float db = 20 * std::log10(rms);
        check(good && db > -38 && db < -12 && peak < .99f,
              "Patch " + file.path().stem().string() + " plays (" + std::to_string(db) + " dB)");
    }
    engine.loadTemplePreset(TemplePresetId::Belur42);
    bool allPlay = true, repeatable = true;
    for (uint32_t seed = 1; seed <= 24; ++seed) {
        if (seed == 17) engine.loadTemplePreset(TemplePresetId::ElCastillo);
        const auto idea = surprisePatch(engine.temple(), seed);
        repeatable &= idea == surprisePatch(engine.temple(), seed);
        loadPatch(engine, idea);
        applyPatch(engine, variationPatch(engine, seed));
        engine.renderOffline(3.0f, audio, false);
        float rms = 0, peak = 0;
        allPlay &= isBufferFiniteAndNonZero(audio, rms, peak) && rms > .002f && peak < .995f;
    }
    check(allPlay && repeatable, "Twenty-four surprise ideas and their variations all make sound");

    // Sound that belongs to nobody must end
    engine.loadTemplePreset(TemplePresetId::Belur42);
    applyPatch(engine, json::parse(R"({"play":true,"drone":{"on":true,"level":0.5}})"));
    engine.renderOffline(3.0f, audio, false);
    check(rmsOf(audio) > .003f, "The drone sounds on its own");
    engine.silenceAll();
    engine.renderOffline(.5f, audio, false);
    check(rmsOf(audio) == 0 && !engine.lab().playing && !engine.lab().drone, "Silence stops the lab and the drone");

    // Sympathetic answers: more late energy when related pillars may ring along
    auto tail = [&](float sympathy) {
        engine.silenceAll();
        auto room = engine.acousticsParams();
        room.sympathy = sympathy;
        engine.setAcousticsParams(room);
        engine.strikePillarById(39, .9f);
        engine.renderOffline(1.0f, audio, false);
        int ringing = 0;
        for (float e : engine.snapshotTelemetry().pillarEnvelopes) ringing += e > 1e-5f;
        return ringing;
    };
    check(tail(0) == 1 && tail(.5f) >= 4, "Related pillars answer a strike only when sympathy is on");

    // Live link, through the real pipe under a private name
    _putenv("TEMPLE_LIVE_PIPE=ancient-temple-tests");
    bool refused = false;
    try { liveRequest({{"cmd", "status"}}); } catch (const std::runtime_error&) { refused = true; }
    LiveServer server;
    server.start();
    std::atomic<bool> done{false};
    json status, applied, bad, played;
    std::thread client([&] {
        try {
            status = liveRequest({{"cmd", "status"}});
            applied = liveRequest({{"cmd", "apply"}, {"patch", {{"tempo", {{"bpm", 111}}}}}});
            bad = liveRequest({{"cmd", "apply"}, {"patch", {{"tempo", {{"bpm", 1}}}}}});
            played = liveRequest({{"cmd", "play"}, {"bpm", 60}, {"events", {{0, 39, .8}, {.25, 41, .8}}}});
        } catch (const std::exception& e) {
            std::cerr << e.what() << "\n";
        }
        done = true;
    });
    while (!done) {
        server.poll([&](const json& request) { return handleLiveRequest(engine, request); });
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    client.join();
    check(refused && status.value("ok", false) && status["patch"]["temple"] == "belur-chennakeshava" &&
          applied.value("ok", false) && engine.lab().bpm == 111 && !bad.value("ok", true) &&
          bad["error"].get<std::string>().find("tempo.bpm") != std::string::npos && strikesIn(engine, .3f) == 2,
          "The live link reads, changes and plays the running engine");
    server.stop();
    check(!server.running(), "The live link closes cleanly");
}

} // namespace

// `temple_tests lab` and `temple_tests hall` run one half each, side by side if wanted.
int main(int argc, char** argv) {
    using namespace temple;
    const std::string part = argc > 1 ? argv[1] : "";
    if (part.empty() || part == "lab") checkMusicLab();
    if (part.empty() || part == "blocks") checkBlocks();
    if (part == "lab" || part == "blocks") {
        std::cout << "\nTotal failures: " << gFailures << "\n";
        return gFailures == 0 ? 0 : 1;
    }
    AudioEngine engine;

    // 1. Belur 42-pillar dataset & pitch distribution verification
    check(engine.initialize(TemplePresetId::Belur42, "data"), "Loaded Belur 42-pillar preset");
    const auto& pillars = engine.temple().pillars();
    check(pillars.size() == 42, "Belur has exactly 42 free-standing pillars");

    double sumLogHz = 0.0;
    int countA = 0, countCs = 0, countE = 0, countF = 0;
    for (const auto& p : pillars) {
        sumLogHz += std::log(static_cast<double>(p.baseHzAt440));
        std::string pc = p.noteAt440.substr(0, (p.noteAt440.size() > 1 && p.noteAt440[1] == '#') ? 2 : 1);
        if (pc == "A") ++countA;
        else if (pc == "C#") ++countCs;
        else if (pc == "E") ++countE;
        else if (pc == "F") ++countF;
    }
    double geoMeanHz = std::exp(sumLogHz / 42.0);
    check(std::abs(geoMeanHz - 123.3) < 2.0, "Belur geometric mean pillar tone near 123.3 Hz B2 (got " + std::to_string(geoMeanHz) + ")");
    check(countA == 7 && countCs == 7 && countE == 0 && countF == 0,
          "Belur harmonic fingerprint: 7xA, 7xC#, 0xE (Pa), 0xF (komal dha)");

    const auto* narasimha = engine.temple().findPillarById(31);
    check(narasimha != nullptr && std::abs(narasimha->baseHzAt440 - 75.9f) < 0.1f,
          "Narasimha Pillar (#31) measured at 75.9 Hz");

    // 2. Center of the 4 central pillars listener placement
    ListenerPose lp = engine.listenerPose();
    check(std::abs(lp.pos.x) < 1e-4f && std::abs(lp.pos.z) < 1e-4f && std::abs(lp.pos.y - 1.6f) < 1e-4f,
          "Default listener positioned at exact center of the 4 central pillars (0, 1.6, 0)");

    float d39 = std::hypot(engine.temple().findPillarById(39)->position.x - lp.pos.x,
                           engine.temple().findPillarById(39)->position.z - lp.pos.z);
    float d40 = std::hypot(engine.temple().findPillarById(40)->position.x - lp.pos.x,
                           engine.temple().findPillarById(40)->position.z - lp.pos.z);
    float d41 = std::hypot(engine.temple().findPillarById(41)->position.x - lp.pos.x,
                           engine.temple().findPillarById(41)->position.z - lp.pos.z);
    float d42 = std::hypot(engine.temple().findPillarById(42)->position.x - lp.pos.x,
                           engine.temple().findPillarById(42)->position.z - lp.pos.z);
    check(std::abs(d39 - d40) < 1e-3f && std::abs(d40 - d41) < 1e-3f && std::abs(d41 - d42) < 1e-3f,
          "Listener at center is equidistant from all 4 central pillars (Ring 4)");

    // 3. 432 Hz tuning math verification
    engine.setReferenceA4Hz(432.0f);
    float a2At432 = engine.tuning().scaleFreq(110.0f);
    float shiftCents = engine.tuning().referenceShiftCents();
    check(std::abs(a2At432 - 108.0f) < 0.01f && std::abs(shiftCents - (-31.7666f)) < 0.1f,
          "432 Hz tuning shifts A2 from 110.0 Hz to 108.0 Hz (-31.77 cents)");
    engine.setReferenceA4Hz(440.0f);

    // 4. All 7 swappable pillar instrument models produce clean stereo audio
    const InstrumentType allInst[] = {
        InstrumentType::ModalBell, InstrumentType::BansuriFlute, InstrumentType::PipeOrgan,
        InstrumentType::RubbedStone, InstrumentType::ProfileWavetable, InstrumentType::BreathDrone, InstrumentType::GlassMallet
    };
    for (InstrumentType inst : allInst) {
        engine.silenceAll();
        engine.setGlobalInstrument(inst);
        engine.strikePillarById(39, 0.90f);
        std::vector<float> buf;
        engine.renderOffline(0.6f, buf, true);
        float rms = 0.0f, peak = 0.0f;
        check(isBufferFiniteAndNonZero(buf, rms, peak),
              std::string("Instrument ") + instrumentTypeName(inst) + " produces finite non-zero stereo audio");
    }
    engine.setGlobalInstrument(InstrumentType::ModalBell);

    // 5. 3D propagation delay & stereo panning (far right vs near left)
    {
        engine.silenceAll();
        std::vector<float> irNear, irFar;
        AcousticMetrics mNear, mFar;
        engine.renderImpulseResponse({0.0f, 1.6f, 2.0f}, 1.5f, irNear, mNear);
        engine.renderImpulseResponse({0.0f, 1.6f, 12.0f}, 1.5f, irFar, mFar);

        auto firstPeakFrame = [](const std::vector<float>& stereo) -> int {
            for (size_t i = 0; i < stereo.size() / 2; ++i) {
                if (std::abs(stereo[i * 2]) > 0.02f || std::abs(stereo[i * 2 + 1]) > 0.02f) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };
        int fNear = firstPeakFrame(irNear);
        int fFar = firstPeakFrame(irFar);
        check(fNear > 0 && fFar > fNear + 1000,
              "3D speed-of-sound propagation delay verified (near frame=" + std::to_string(fNear) +
              ", far frame=" + std::to_string(fFar) + ")");
        check(std::abs(fNear - 48000*2.0/343) < 1.1 && std::abs(fFar - 48000*12.0/343) < 1.1,
              "Impulse height is absolute, within one frame of the physical path");
        check(mNear.estimatedRT60 > 0.5f, "Belur stone hall impulse response has realistic RT60 (" +
              std::to_string(mNear.estimatedRT60) + " s)");
    }

    {
        AudioEngine voice;
        voice.initialize(TemplePresetId::Belur42, "data");
        voice.setMicEnabled(true); // Offline test input, no OS capture.
        voice.setVoiceResonance(false);
        std::vector<float> mic(48000), stereo(96000);
        for (size_t n=0;n<9600;++n) mic[n] = .15f*std::sin(float(n)*6.2831853f*180/48000);
        auto listen = [&](bool hall, float wet, float gain, float offset) {
            voice.silenceAll();
            voice.setListenerPose({{offset,1.6f,0},0});
            voice.setMicGain(gain);
            voice.setMicVoiceWetMix(wet);
            auto settings=voice.acousticsParams();
            settings.roomEnabled=hall;
            voice.setAcousticsParams(settings);
            voice.processRealtimeBlock(mic.data(),stereo.data(),48000);
            double tail=0;
            for(size_t i=28800;i<stereo.size();++i) tail+=stereo[i]*stereo[i];
            return tail;
        };
        check(listen(false,0,1,0)==0 && std::abs(stereo[160])>.001f,"Dry microphone monitor");
        auto dry=stereo;
        listen(false,0,.5f,0);
        check(std::abs(stereo[160]/dry[160]-.5f)<.005f,"Gain affects monitored voice");
        check(listen(false,1,1,0)==0 && stereo[160]==0,"Room-only monitor suppresses dry voice");
        check(listen(true,1,1,0)>.0001 && stereo[160]==0,"Reflected mic audible after singing stops");
        auto centre=stereo;
        check(listen(true,1,1,9)>.0001 && centre!=stereo,"Singing near a wall changes room response");
        voice.setListenerPose({{99,1.6f,-99},0});
        check(voice.listenerPose().pos.x<12 && voice.listenerPose().pos.z>-12,"Stay inside the room");
        voice.setListenerPose({{2.4f,1.6f,2.4f},0});
        check(voice.listenerPose().pos.x>2.9f,"Cannot enter a central pillar");
    }

    // 6. Sympathetic vocal resonance (C3=130.81 Hz @ 440, and A2=108.0 Hz @ 432)
    {
        engine.silenceAll();
        engine.setReferenceA4Hz(440.0f);
        engine.setMicToleranceCents(30.0f);
        engine.setSyntheticVocal(true, 130.81f, false);
        std::vector<float> buf;
        engine.renderOffline(0.8f, buf, true);
        auto snap = engine.snapshotTelemetry();
        engine.setSyntheticVocal(false);
        check(snap.micVoiced && !snap.sympatheticallyExcitedPillars.empty(),
              "Vocal 130.81 Hz (C3) sympathetically excites Belur C3 pillars (" +
              std::to_string(snap.sympatheticallyExcitedPillars.size()) + " pillars)");

        engine.silenceAll();
        engine.setReferenceA4Hz(432.0f);
        engine.setSyntheticVocal(true, 108.0f, false);
        engine.renderOffline(0.8f, buf, true);
        auto snap432 = engine.snapshotTelemetry();
        engine.setSyntheticVocal(false);
        check(snap432.micVoiced && snap432.sympatheticallyExcitedPillars.size() >= 3,
              "Vocal 108.0 Hz at A4=432 Hz sympathetically excites central A2 dome pillars (" +
              std::to_string(snap432.sympatheticallyExcitedPillars.size()) + " pillars)");
    }

    // 7. Vertical Sound Wave field dynamics
    {
        engine.setReferenceA4Hz(440.0f);
        engine.silenceAll();
        engine.setSelectedPillarIndex(38);
        engine.strikePillarById(39, 1.0f);
        std::vector<float> buf;
        engine.renderOffline(0.4f, buf, true);
        const auto& amp = engine.waveField().waveAmp(38);
        float maxW = 0.0f;
        for (float v : amp) maxW = std::max(maxW, std::abs(v));
        check(maxW > 0.05f, "VerticalWaveField propagates non-zero vertical sound wave along pillar shaft");
    }

    {
        engine.silenceAll();
        engine.setSyntheticVocal(true, 73.42f);
        std::vector<float> audio;
        engine.renderOffline(0.5f, audio);
        check(std::abs(engine.snapshotTelemetry().detectedMicHz - 73.42f) < 1.0f, "YIN tracks low D2");
        engine.setSyntheticVocal(false);
        engine.renderOffline(0.1f, audio);
        auto end = engine.snapshotTelemetry();
        check(!end.micVoiced && end.sympatheticallyExcitedPillars.empty(), "Disabling chant clears mic display");
        engine.setSequenceMode(SequenceMode::AllTogether);
        engine.startSequencer();
        engine.silenceAll();
        engine.renderOffline(.1f, audio);
        check(!engine.sequencerRunning() && std::all_of(audio.begin(), audio.end(), [](float s) { return s == 0; }),
              "Silence stops the sequencer and clears the room");
    }
    {
        std::ifstream file(engine.dataDir() / "river-of-steps.json");
        auto example = Score::parse(nlohmann::json::parse(file), engine.temple(), 48000);
        engine.loadScore(example, false);
        std::vector<float> audio;
        engine.renderOffline(0.1f, audio);
        check(!example.hits.empty() && engine.temple().findPillarById(41)->instrument == InstrumentType::GlassMallet &&
              std::all_of(audio.begin(), audio.end(), [](float s) { return s == 0; }),
              "Load sounds maps the example without playing it");
        nlohmann::json args = {
            {"bpm",120}, {"duration_sec",1.0}, {"voices", {{"glass_mallet", {39,41}}}},
            {"events", {{1,39,0.5}, {0.5,41,0.6}, {0.5,39,0.4}}}
        };
        auto score = Score::parse(args, engine.temple(), 48000);
        check(score.hits.size() == 3 && score.hits[0].frame == 12000 && score.hits[1].frame == 12000 &&
              score.hits[2].frame == 24000, "Fractional beats, chords and unsorted score events");
        engine.loadScore(score, true);
        engine.renderOffline(1, audio);
        check(std::all_of(audio.begin(), audio.begin()+24000, [](float s) { return s == 0; }) &&
              !engine.snapshotTelemetry().scorePlaying && engine.snapshotTelemetry().activeWavefronts.size() == 3,
              "Score respects a leading rest, plays all three strikes and finishes");
        engine.loadScore(score, true);
        engine.recorder().start(48000);
        std::vector<float> block(2*375);
        for (int i = 0; i < 128; ++i) engine.processRealtimeBlock(nullptr, block.data(), 375);
        auto take = engine.recorder().finish();
        check(take == audio && !engine.recorder().recording(), "Recorded live callback matches offline score across block sizes");
        TakeRecorder small;
        small.start(1);
        small.capture(block.data(), 375);
        check(small.full() && small.finish().size() == 360, "Recorder caps length at three minutes");
        auto& waves = engine.waveField();
        float untouched = 0;
        for (int col = 0; col < kWaveHistoryFrames; ++col)
            for (int y = 0; y < kVerticalTiers; ++y)
                untouched += std::abs(waves.historySample(y, col, 0));
        check(untouched == 0, "Untouched pillar has independent zero wave history");
    }

    {
        check(engine.loadTemplePreset(TemplePresetId::Halebidu125), "Loaded Halebidu");
        const auto& hall=engine.temple();
        check(hall.pillars().size()==125 && hall.room().mirrorDomeAcrossZ, "Twin canopy and 125 voices");
        bool valid=true;
        for (const auto& p : hall.pillars()) {
            auto pos=hall.walkablePosition({p.position.x,1.6f,p.position.z});
            valid &= std::hypot(pos.x-p.position.x,pos.z-p.position.z) > p.baseRadiusM;
            valid &= std::abs(p.position.x)<hall.room().lengthM*.5f &&
                     std::abs(p.position.z)<hall.room().widthM*.5f;
            for (const auto& q : hall.pillars())
                if (q.id!=p.id) valid &= std::hypot(p.position.x-q.position.x,p.position.z-q.position.z)
                                          > 1.74f*(p.baseRadiusM+q.baseRadiusM);
        }
        check(valid, "Separate playable posts with clearance for the listener");
        engine.strikeAllPillars(.4f);
        std::vector<float> chord;
        engine.renderOffline(.6f,chord,true);
        float rms=0,peak=0;
        check(isBufferFiniteAndNonZero(chord,rms,peak) && engine.snapshotTelemetry().activeWavefronts.size()==125,
              "All 125 strikes survive audio and visual processing");
        engine.loadTemplePreset(TemplePresetId::Stonehenge);
        const auto& stones=engine.temple().pillars();
        bool pairs=stones.size()==40 && engine.temple().bluestones().size()==66;
        for (size_t i=30;i+1<stones.size();i+=2)
            pairs &= stones[i].heightM==stones[i+1].heightM &&
                     std::abs(std::hypot(stones[i].position.x-stones[i+1].position.x,
                                         stones[i].position.z-stones[i+1].position.z)-2.7f)<.001f;
        check(pairs, "Five paired trilithons and two bluestone settings");
    }

    // 8. El Castillo 91-step Bragg chirp preset
    {
        check(engine.loadTemplePreset(TemplePresetId::ElCastillo), "Loaded El Castillo preset");
        std::vector<float> ir;
        AcousticMetrics m;
        engine.renderImpulseResponse({0.0f, 1.6f, 0.0f}, 1.0f, ir, m);
        float rms = 0.0f, peak = 0.0f;
        check(isBufferFiniteAndNonZero(ir, rms, peak), "El Castillo 91-step Bragg chirp IR produces clean finite audio");
    }

    std::cout << "\nTotal failures: " << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
