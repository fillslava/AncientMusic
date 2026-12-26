#include "mcp/McpServer.h"
#include "core/Patch.h"
#include "dsp/WavWriter.h"
#include "live/LiveLink.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

namespace temple {

using json = nlohmann::json;

bool McpServer::initialize(const std::filesystem::path& dataDir,
                           const std::filesystem::path& rendersDir) {
    dataDir_ = TempleModel::resolveDataDir(dataDir);
    rendersDir_ = rendersDir;
    std::filesystem::create_directories(rendersDir_);
    return engine_.initialize(TemplePresetId::Belur42, dataDir_);
}

std::filesystem::path McpServer::outputPath(const std::string& name, const char* extension) const {
    namespace fs = std::filesystem;
    fs::path rel(name);
    if (rel.has_root_path() || rel.extension() != extension || name.find(':') != std::string::npos ||
        name.find('\0') != std::string::npos)
        throw std::invalid_argument(std::string("Use a relative ") + extension + " filename under renders");
    auto root = fs::weakly_canonical(rendersDir_);
    for (const auto& part : rel) {
        auto str = part.string();
        if (str.empty() || str.back() == '.' || str.back() == ' ')
            throw std::invalid_argument("Invalid output path component");
    }
    auto path = fs::weakly_canonical(root / rel);
    auto inside = path.lexically_relative(root);
    if (inside.empty() || *inside.begin() == ".." || path.extension() != extension || fs::is_directory(path))
        throw std::invalid_argument("Invalid render destination");
    return path;
}

json McpServer::metricsToJson(const AcousticMetrics& m) {
    json peaks = json::array();
    for (const auto& [hz, db] : m.dominantPeaksHzDb) {
        peaks.push_back({{"freq_hz", hz}, {"db", db}});
    }
    return {
        {"peak_dbfs", m.peakDbfs},
        {"rms_dbfs", m.rmsDbfs},
        {"estimated_rt60_s", m.estimatedRT60},
        {"edt_s", m.edtSeconds},
        {"clarity_c80_db", m.clarityC80Db},
        {"spectral_centroid_hz", m.spectralCentroidHz},
        {"dominant_peaks", peaks}
    };
}

json McpServer::buildToolsList() const {
    return json::array({
        {
            {"name", "get_temple_state"},
            {"description", "Return the current temple, listener pose, tuning, room and its pillars with pitch, shape and position. Zones group the pillars. A hall with more than 150 pillars lists them only for a zone or for pillar_ids."},
            {"inputSchema", {{"type", "object"}, {"properties", {
                {"zone", {{"type", "string"}, {"description", "Name of a zone, such as 'dance hall'"}}},
                {"pillar_ids", {{"type", "array"}, {"items", {{"type", "integer"}}}}}
            }}}}
        },
        {
            {"name", "describe_pillar"},
            {"description", "Show how one pillar is built: its blocks (tiers) from the floor up, each with height, width, frequency and note. Wide blocks ring low and loud, narrow ones high and soft. Use the tier numbers as a touch in scores, patches and live_play."},
            {"inputSchema", {{"type", "object"}, {"properties", {{"pillar_id", {{"type", "integer"}}}}},
                             {"required", json::array({"pillar_id"})}}}
        },
        {
            {"name", "set_temple_preset"},
            {"description", "Switch active 3D temple preset (belur-chennakeshava, halebidu-hoysaleswara, chichen-itza-el-castillo, stonehenge, istanbul-suleymaniye, lepakshi-veerabhadra)."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {{"preset", {{"type", "string"}}}}},
                {"required", json::array({"preset"})}
            }}
        },
        {
            {"name", "set_listener_position"},
            {"description", "Move the 3D listener/singer inside the temple. Pass preset='center_4_pillars' or x, y, z, yaw_deg."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"preset", {{"type", "string"}}},
                    {"x", {{"type", "number"}}},
                    {"y", {{"type", "number"}}},
                    {"z", {{"type", "number"}}},
                    {"yaw_deg", {{"type", "number"}}}
                }}
            }}
        },
        {
            {"name", "set_room_acoustics"},
            {"description", "Switch reflections on or off. Adjust early reflections, late level and decay. Explicit score wet and decay values take precedence."},
            {"inputSchema", {{"type","object"}, {"properties", {
                {"enabled", {{"type","boolean"}}},
                {"early_gain", {{"type","number"},{"minimum",0},{"maximum",1}}},
                {"reverb_wet", {{"type","number"},{"minimum",0},{"maximum",1}}},
                {"rt60_scale", {{"type","number"},{"minimum",0.3},{"maximum",3}}},
                {"sound_speed", {{"type","number"},{"minimum",85},{"maximum",1000},
                                 {"description","Metres per second, 343 in real air. Slow air turns distance into rhythm."}}},
                {"sympathy", {{"type","number"},{"minimum",0},{"maximum",1},
                              {"description","How strongly pillars at related pitches answer a strike."}}}
            }}}}
        },
        {
            {"name", "set_tuning"},
            {"description", "Set the reference pitch A4 (380-480 Hz) and, if wanted, move every pillar to the nearest note of a scale. scale='as_built' returns to the measured pitches. describe_music_lab lists the scales. Use get_temple_state for the resulting frequencies and swaras."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"reference_a4_hz", {{"type", "number"}}},
                    {"scale", {{"type", "string"}}},
                    {"root", {{"type", "string"}, {"description", "Sa, the home note, such as A or C#"}}},
                    {"just", {{"type", "boolean"}, {"description", "Whole-number ratios instead of equal steps"}}}
                }}
            }}
        },
        {
            {"name", "set_pillar_instrument"},
            {"description", "Swap pillar synthesis instrument (modal_bell, bansuri_flute, pipe_organ, rubbed_stone, profile_wavetable, breath_drone, glass_mallet, plucked_string, temple_drum) globally or for specific pillar IDs."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"instrument", {{"type", "string"}}},
                    {"pillar_ids", {{"type", "array"}, {"items", {{"type", "integer"}}}}},
                    {"flute_octave_shift", {{"type", "integer"}}},
                    {"stone_morph", {{"type", "number"}}},
                    {"decay_scale", {{"type","number"},{"minimum",0.3},{"maximum",2.5}}},
                    {"hardness", {{"type","number"},{"minimum",0},{"maximum",1},{"description","0 felt mallet, 1 bare wood"}}},
                    {"shimmer", {{"type","number"},{"minimum",0},{"maximum",1},{"description","Slow beating inside each struck note"}}}
                }},
                {"required", json::array({"instrument"})}
            }}
        },
        {
            {"name", "render_score"},
            {"description", "Render timed music in the current hall at the current listener. Each event is [beat from zero, pillar ID, velocity 0.001..1] with an optional fourth item, the touch: \"whole\" (default), \"up\", \"down\", \"up_down\", \"chord\" or a tier number from describe_pillar. climb_beats is the time a climb takes. Map instrument names to pillar IDs in voices, e.g. {\"glass_mallet\":[39,41]}. Uses independent score settings (default A4 440, BPM 72). Include decay time in duration_sec. Writes a stereo WAV under renders."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"output_name", {{"type","string"}}},
                    {"bpm", {{"type","number"},{"minimum",20},{"maximum",300}}},
                    {"duration_sec", {{"type","number"},{"minimum",0.5},{"maximum",180}}},
                    {"climb_beats", {{"type","number"},{"minimum",0.05},{"maximum",16}}},
                    {"normalize_peak_dbfs", {{"type","number"},{"minimum",-24},{"maximum",-1}}},
                    {"reference_a4_hz", {{"type","number"},{"minimum",380},{"maximum",480}}},
                    {"decay_scale", {{"type","number"},{"minimum",0.3},{"maximum",2.5}}},
                    {"flute_octave_shift", {{"type","integer"},{"minimum",0},{"maximum",3}}},
                    {"stone_morph", {{"type","number"},{"minimum",0},{"maximum",1}}},
                    {"reverb_wet", {{"type","number"},{"minimum",0},{"maximum",1}}},
                    {"rt60_scale", {{"type","number"},{"minimum",0.3},{"maximum",3}}},
                    {"voices", {{"type","object"},{"additionalProperties", {{"type","array"},{"items",{{"type","integer"}}}}}}},
                    {"events", {{"type","array"},{"minItems",1},{"maxItems",4096},
                                {"items", {{"type","array"},{"minItems",3},{"maxItems",4},{"items",{{"type",{"number","string"}}}}}}}}
                }},
                {"required", json::array({"duration_sec", "voices", "events"})}
            }}
        },
        {
            {"name", "simulate_strike_experiment"},
            {"description", "Run an offline 3D acoustic strike experiment (specific pillar IDs or pattern: outward_stagger, all_together, four_voice_round, pilgrim_walk, gamelan_layers), write stereo WAV, and return acoustic metrics."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"output_name", {{"type", "string"}}},
                    {"pattern", {{"type", "string"}}},
                    {"pillar_ids", {{"type", "array"}, {"items", {{"type", "integer"}}}}},
                    {"stagger_sec", {{"type", "number"}}},
                    {"duration_sec", {{"type", "number"}}}
                }}
            }}
        },
        {
            {"name", "simulate_vocal_resonance"},
            {"description", "Simulate singing/chanting a pitch (e.g. 130.81 Hz C3 or 108.0 Hz A2@432) from the listener's 3D position, report sympathetically resonating pillars within tolerance_cents, and render stereo WAV."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"freq_hz", {{"type", "number"}}},
                    {"duration_sec", {{"type", "number"}}},
                    {"tolerance_cents", {{"type", "number"}}},
                    {"sweep", {{"type", "boolean"}}},
                    {"output_name", {{"type", "string"}}}
                }}
            }}
        },
        {
            {"name", "compare_tuning_432_vs_440"},
            {"description", "Run a controlled side-by-side acoustic experiment comparing A4=432 Hz vs A4=440 Hz for a given vocal pitch or pillar strike, rendering both WAVs and comparing spectral & resonance metrics."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"vocal_freq_hz", {{"type", "number"}}},
                    {"pillar_ids", {{"type", "array"}, {"items", {{"type", "integer"}}}}},
                    {"duration_sec", {{"type", "number"}}},
                    {"output_prefix", {{"type", "string"}}}
                }}
            }}
        },
        {
            {"name", "measure_room_impulse_response"},
            {"description", "Fire an ideal Dirac impulse at (sx, sy, sz) and capture the stereo 3D temple impulse response at the current listener location, returning RT60, EDT, C80 clarity, and WAV path."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"sx", {{"type", "number"}}},
                    {"sy", {{"type", "number"}}},
                    {"sz", {{"type", "number"}}},
                    {"duration_sec", {{"type", "number"}}},
                    {"output_name", {{"type", "string"}}}
                }}
            }}
        },
        {
            {"name", "get_vertical_wave_snapshot"},
            {"description", "Return the 64-tier vertical sound wave signal strength array and time-height wave summary for a target pillar."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"pillar_id", {{"type", "integer"}}}
                }}
            }}
        },
        {
            {"name", "render_acoustic_map_png"},
            {"description", "Render a 1024x768 PNG showing the 2D temple pillar layout, current listener, sympathetically glowing pillars, and the selected pillar's vertical sound wave signal-strength heatmap."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"pillar_id", {{"type", "integer"}}},
                    {"output_name", {{"type", "string"}}}
                }}
            }}
        },
        {
            {"name", "describe_music_lab"},
            {"description", "Start here to compose with the building. Explains patches: JSON objects that hold hall, tuning, instruments, playheads that read the architecture as a score, a step grid, a loop and a drone. Lists every field, scale and ready-made patch."},
            {"inputSchema", {{"type", "object"}, {"properties", json::object()}}}
        },
        {
            {"name", "surprise_patch"},
            {"description", "Return a complete random musical idea as a patch. The same seed gives the same idea. Nothing plays until you pass it to render_patch or live_apply_patch."},
            {"inputSchema", {{"type", "object"}, {"properties", {
                {"seed", {{"type","integer"},{"minimum",0}}},
                {"temple", {{"type","string"},{"description","Defaults to the current hall"}}}
            }}}}
        },
        {
            {"name", "render_patch"},
            {"description", "Render a patch offline to a stereo WAV under renders and return acoustic metrics. Pass either patch (JSON) or name (a ready-made patch). Does not disturb this server's hall or the running app."},
            {"inputSchema", {{"type", "object"}, {"properties", {
                {"patch", {{"type","object"}}},
                {"name", {{"type","string"}}},
                {"duration_sec", {{"type","number"},{"minimum",1},{"maximum",180}}},
                {"output_name", {{"type","string"}}}
            }}}}
        },
        {
            {"name", "live_status"},
            {"description", "Look at the temple app the user has open right now: its full current patch, beat, loop state, loudest pillars and the pitch being sung. Fails with a clear message if the app is closed."},
            {"inputSchema", {{"type", "object"}, {"properties", json::object()}}}
        },
        {
            {"name", "live_apply_patch"},
            {"description", "Change the music in the user's open app while it plays. Only the fields you send change, so {\"tempo\":{\"bpm\":90}} is a complete request. Pass name for a ready-made patch, and fresh=true to start from a clean hall. The user can undo it in the app."},
            {"inputSchema", {{"type", "object"}, {"properties", {
                {"patch", {{"type","object"}}},
                {"name", {{"type","string"}}},
                {"fresh", {{"type","boolean"}}}
            }}}}
        },
        {
            {"name", "live_play"},
            {"description", "Strike pillars in the user's open app now, on top of whatever is playing. Each event is [beat from now, pillar ID, velocity 0..1] with an optional touch: \"up\", \"down\", \"up_down\", \"chord\" or a tier number. Up to 512 events within two minutes."},
            {"inputSchema", {{"type", "object"}, {"properties", {
                {"bpm", {{"type","number"},{"minimum",20},{"maximum",300}}},
                {"events", {{"type","array"},{"minItems",1},{"maxItems",512},
                            {"items", {{"type","array"},{"minItems",3},{"maxItems",4},{"items",{{"type",{"number","string"}}}}}}}}
            }}, {"required", json::array({"events"})}}}
        },
        {
            {"name", "live_stop"},
            {"description", "Stop all sound in the user's open app."},
            {"inputSchema", {{"type", "object"}, {"properties", json::object()}}}
        }
    });
}

json McpServer::buildResourcesList() const {
    return json::array({
        {
            {"uri", "temple://data/belur-42-pillars.json"},
            {"name", "Belur 42 Pillars Dataset"},
            {"mimeType", "application/json"}
        },
        {
            {"uri", "temple://data/temples.json"},
            {"name", "All Featured Temples Acoustic & Architectural Catalog"},
            {"mimeType", "application/json"}
        },
        {
            {"uri", "temple://data/river-of-steps.json"},
            {"name", "River of Steps | Belur example for render_score"},
            {"mimeType", "application/json"}
        }
    });
}

json McpServer::toolDescribePillar(const json& args) {
    const auto* p = engine_.temple().findPillarById(args.at("pillar_id").get<int>());
    if (!p) return {{"error", "This hall has no such pillar"}};
    json tiers = json::array();
    for (int i = 0; i < p->tierCount; ++i) {
        const auto& t = p->tiers[i];
        const float hz = engine_.tierHz(*p, i);
        tiers.push_back({{"tier", i + 1}, {"from_m", t.low * p->heightM}, {"to_m", t.high * p->heightM},
                         {"width_m", 2 * t.width}, {"freq_hz", hz}, {"loudness", t.level},
                         {"note", engine_.tuning().analyzeFrequency(hz).noteName}});
    }
    const float hz = engine_.pillarHz(*p);
    json result = {{"id", p->id}, {"temple", templePresetName(engine_.temple().presetId())}, {"shape", p->shape},
                   {"zone", p->ringName}, {"ring", p->ring}, {"height_m", p->heightM}, {"freq_hz", hz},
                   {"note", engine_.tuning().analyzeFrequency(hz).noteName},
                   {"instrument", instrumentTypeName(p->instrument)}, {"hanging", p->hanging}, {"tiers", tiers}};
    if (p->hanging) result["hum_hz"] = hz * PillarVoice::kHangingHum;
    return result;
}

json McpServer::toolGetTempleState(const json& args) {
    auto snap = engine_.snapshotTelemetry();
    const auto& t = engine_.temple();
    const auto zone = args.value("zone", std::string());
    std::vector<int> wanted;
    if (args.contains("pillar_ids")) wanted = args.at("pillar_ids").get<std::vector<int>>();
    json zones = json::array();
    std::vector<std::string> names;
    for (const auto& p : t.pillars())
        if (std::find(names.begin(), names.end(), p.ringName) == names.end()) names.push_back(p.ringName);
    for (const auto& name : names) {
        int count = 0, ring = 0;
        float low = 1e9f, high = 0;
        json ranges = json::array();
        std::map<std::string, int> shapes;
        for (const auto& p : t.pillars()) {
            if (p.ringName != name) continue;
            ++count;
            ring = p.ring;
            low = std::min(low, engine_.pillarHz(p));
            high = std::max(high, engine_.pillarHz(p));
            ++shapes[p.shape];
            if (!ranges.empty() && ranges.back()[1] == p.id - 1) ranges.back()[1] = p.id;
            else ranges.push_back({p.id, p.id});
        }
        zones.push_back({{"zone", name}, {"ring", ring}, {"count", count}, {"ids", ranges}, {"shapes", shapes},
                         {"lowest_hz", low}, {"highest_hz", high}});
    }
    if (!zone.empty() && std::find(names.begin(), names.end(), zone) == names.end())
        return {{"error", "No zone called " + zone}, {"zones", zones}};
    const bool listed = t.pillars().size() <= 150 || !zone.empty() || !wanted.empty();
    json pillarsJson = json::array();
    for (size_t i = 0; i < t.pillars().size() && listed; ++i) {
        const auto& p = t.pillars()[i];
        if (!zone.empty() && p.ringName != zone) continue;
        if (!wanted.empty() && std::find(wanted.begin(), wanted.end(), p.id) == wanted.end()) continue;
        float hz = engine_.pillarHz(p);
        auto nInfo = engine_.tuning().analyzeFrequency(hz);
        pillarsJson.push_back({
            {"id", p.id},
            {"ring", p.ring},
            {"ring_name", p.ringName},
            {"shape", p.shape},
            {"instrument", instrumentTypeName(p.instrument)},
            {"freq_hz", hz},
            {"note", nInfo.noteName},
            {"swara", nInfo.swaraName},
            {"tiers", p.tierCount},
            {"pos", {p.position.x, p.position.y, p.position.z}}
        });
        if (p.hanging) pillarsJson.back()["hanging"] = true;
    }
    json state = {
        {"temple", t.name()},
        {"preset", templePresetName(t.presetId())},
        {"location", t.location()},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"reference_shift_cents", engine_.tuning().referenceShiftCents()},
        {"central_dome_sa_hz", engine_.tuning().saHz()},
        {"room_enabled", engine_.acousticsParams().roomEnabled},
        {"early_gain", engine_.acousticsParams().earlyGain},
        {"reverb_wet", engine_.acousticsParams().reverbWet},
        {"rt60_scale", engine_.acousticsParams().rt60Scale},
        {"sound_speed", engine_.acousticsParams().soundSpeed},
        {"sympathy", engine_.acousticsParams().sympathy},
        {"scale", kScales[engine_.tuningChoice().scale].key},
        {"scale_root", kPitchNames[engine_.tuningChoice().rootPc]},
        {"listener", {
            {"x", snap.listener.pos.x},
            {"y", snap.listener.pos.y},
            {"z", snap.listener.pos.z},
            {"yaw_deg", snap.listener.yawRad * 57.29578f}
        }},
        {"pillar_count", t.pillars().size()},
        {"zones", zones},
        {"pillars", pillarsJson}
    };
    if (!listed) state["hint"] = "Too many pillars for one list. Pass zone or pillar_ids to see them.";
    return state;
}

json McpServer::toolSetTemplePreset(const json& args) {
    std::string name = args.value("preset", "belur-chennakeshava");
    TemplePresetId pid;
    if (!parseTemplePreset(name, pid)) {
        return {{"error", "Unknown temple preset: " + name}};
    }
    if (!engine_.loadTemplePreset(pid)) {
        return {{"error", "Failed to load preset: " + name}};
    }
    return {
        {"status", "ok"},
        {"preset", templePresetName(pid)},
        {"temple", engine_.temple().name()},
        {"pillar_count", engine_.temple().pillars().size()}
    };
}

json McpServer::toolSetListenerPosition(const json& args) {
    if (args.contains("preset")) {
        if (args.at("preset") != "center_4_pillars") return {{"error", "Unknown listener preset"}};
        engine_.resetListenerToCenter4Pillars();
    } else {
        ListenerPose lp = engine_.listenerPose();
        lp.pos.x = args.value("x", lp.pos.x);
        lp.pos.y = args.value("y", lp.pos.y);
        lp.pos.z = args.value("z", lp.pos.z);
        if (args.contains("yaw_deg")) {
            lp.yawRad = args["yaw_deg"].get<float>() * 0.01745329f;
        }
        engine_.setListenerPose(lp);
    }
    auto lp = engine_.listenerPose();
    return {{"status", "ok"}, {"listener", {{"x", lp.pos.x}, {"y", lp.pos.y}, {"z", lp.pos.z},
                                            {"yaw_deg", lp.yawRad * 57.29578f}}}};
}

json McpServer::toolSetTuning(const json& args) {
    json tuning = json::object();
    if (args.contains("reference_a4_hz")) tuning["a4"] = args["reference_a4_hz"];
    for (const char* key : {"scale", "root", "just"})
        if (args.contains(key)) tuning[key] = args[key];
    if (tuning.empty()) return {{"error", "Pass reference_a4_hz, scale, root or just"}};
    applyPatch(engine_, {{"tuning", tuning}});
    return {
        {"status", "ok"},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"shift_cents_vs_440", engine_.tuning().referenceShiftCents()},
        {"central_sa_hz", engine_.tuning().saHz()},
        {"belur_mean_hz", engine_.tuning().scaleFreq(123.3f)},
        {"scale", kScales[engine_.tuningChoice().scale].key},
        {"root", kPitchNames[engine_.tuningChoice().rootPc]}
    };
}

json McpServer::toolSetPillarInstrument(const json& args) {
    std::string instStr = args.at("instrument").get<std::string>();
    InstrumentType inst;
    if (!parseInstrumentType(instStr, inst)) {
        return {{"error", "Unknown instrument: " + instStr}};
    }
    VoiceParams vp = engine_.voiceParams();
    if (args.contains("flute_octave_shift")) {
        const auto& shift = args.at("flute_octave_shift");
        if (!shift.is_number_integer() || shift < 0 || shift > 3) return {{"error", "Flute shift must be 0-3"}};
        vp.fluteOctaveShift = shift.get<int>();
    }
    if (args.contains("stone_morph")) vp.stoneMorph = args["stone_morph"].get<float>();
    if (vp.stoneMorph < 0 || vp.stoneMorph > 1) return {{"error", "Stone morph must be 0-1"}};
    vp.decayScale = args.value("decay_scale", vp.decayScale);
    vp.hardness = args.value("hardness", vp.hardness);
    vp.shimmer = args.value("shimmer", vp.shimmer);
    if (vp.decayScale < .3f || vp.decayScale > 2.5f || vp.hardness < 0 || vp.hardness > 1 ||
        vp.shimmer < 0 || vp.shimmer > 1) return {{"error", "Invalid decay_scale, hardness or shimmer"}};
    engine_.setVoiceParams(vp);

    if (args.contains("pillar_ids") && args["pillar_ids"].is_array() && !args["pillar_ids"].empty()) {
        for (const auto& id : args["pillar_ids"]) {
            engine_.setPillarInstrument(id.get<int>(), inst);
        }
    } else {
        engine_.setGlobalInstrument(inst);
    }
    return {{"status", "ok"}, {"instrument", instrumentTypeName(inst)}};
}

json McpServer::toolRenderScore(const json& args) {
    auto path = outputPath(args.value("output_name", "score.wav"), ".wav");
    const float target = args.value("normalize_peak_dbfs", -2.0f);
    if (target < -24 || target > -1) return {{"error","normalize_peak_dbfs must be -24 to -1"}};
    auto score = Score::parse(args, engine_.temple(), AudioEngine::kDefaultSampleRate);
    auto count = score.hits.size();
    float duration = score.durationSec;
    // Keep an experiment's tuning, voices and wave history intact across score renders.
    const auto onHeap = std::make_unique<AudioEngine>(); // Too large for a small stack
    AudioEngine& take = *onHeap;
    if (!take.initialize(engine_.temple().presetId(), dataDir_))
        return {{"error", "Could not load hall for score"}};
    take.setListenerPose(engine_.listenerPose());
    const auto room = engine_.acousticsParams();
    take.setAcousticsParams(room);
    if (!args.contains("reverb_wet")) score.wet = room.reverbWet;
    if (!args.contains("rt60_scale")) score.rt60Scale = room.rt60Scale;
    take.loadScore(std::move(score), true);
    std::vector<float> audio;
    take.renderOffline(duration, audio, false);
    // Short output ramp protects against an abrupt cut if the last note is still ringing.
    constexpr size_t fadeFrames = AudioEngine::kDefaultSampleRate / 20;
    for (size_t i = 0; i < fadeFrames; ++i) {
        float gain = static_cast<float>(i) / fadeFrames;
        audio[audio.size() - 2*i - 1] *= gain;
        audio[audio.size() - 2*i - 2] *= gain;
    }
    if (args.contains("normalize_peak_dbfs")) {
        float peak = 0;
        for (float sample : audio) peak = std::max(peak, std::abs(sample));
        if (peak > 1e-6f) {
            float gain = std::pow(10.0f, target / 20.0f) / peak;
            for (float& sample : audio) sample *= gain;
        }
    }
    if (!writeStereoWav16(path, audio)) return {{"error", "Could not save score WAV"}};
    auto metrics = AudioEngine::analyzeAudioBuffer(audio, AudioEngine::kDefaultSampleRate);
    return {{"status", "ok"}, {"wav_path", path.string()}, {"event_count", count},
            {"duration_sec", duration}, {"reference_a4_hz", take.referenceA4Hz()},
            {"metrics", metricsToJson(metrics)}};
}

json McpServer::toolSimulateStrikeExperiment(const json& args) {
    auto wavPath = outputPath(args.value("output_name", "strike_experiment.wav"), ".wav");
    std::string pattern = args.value("pattern", "");
    float stagger = args.value("stagger_sec", 0.10f);
    float duration = std::clamp(args.value("duration_sec", 4.0f), 0.5f, 20.0f);

    engine_.silenceAll();
    engine_.stopSequencer();
    engine_.setSyntheticVocal(false);

    if (!pattern.empty()) {
        SequenceMode mode;
        if (!parseSequenceMode(pattern, mode) || mode == SequenceMode::Manual)
            return {{"error", "Unknown or non-playing pattern " + pattern}};
        engine_.setSequenceMode(mode, stagger);
        engine_.startSequencer();
    } else if (args.contains("pillar_ids") && args["pillar_ids"].is_array() && !args["pillar_ids"].empty()) {
        int firstIdx = -1;
        for (const auto& id : args["pillar_ids"]) {
            int pid = id.get<int>();
            engine_.strikePillarById(pid, 0.90f);
            if (firstIdx < 0) firstIdx = engine_.temple().findPillarIndexById(pid);
        }
        if (firstIdx >= 0) engine_.setSelectedPillarIndex(firstIdx);
    } else {
        int count = 0;
        for (const auto& p : engine_.temple().pillars()) {
            if (p.ring == 4 && count++ < 4) engine_.strikePillarById(p.id, 0.85f);
        }
        if (!count) return {{"error", "No central pillars in this hall"}};
    }

    std::vector<float> audio;
    engine_.renderOffline(duration, audio, true);
    engine_.stopSequencer();

    if (!writeStereoWav16(wavPath, audio)) return {{"error", "Could not write WAV"}};
    auto metrics = AudioEngine::analyzeAudioBuffer(audio, AudioEngine::kDefaultSampleRate);

    return {
        {"status", "ok"},
        {"wav_path", wavPath.string()},
        {"duration_sec", duration},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"metrics", metricsToJson(metrics)}
    };
}

json McpServer::toolSimulateVocalResonance(const json& args) {
    float freqHz = args.value("freq_hz", 130.81f);
    float duration = std::clamp(args.value("duration_sec", 3.0f), 0.5f, 15.0f);
    float tolCents = args.value("tolerance_cents", 30.0f);
    bool sweep = args.value("sweep", false);
    auto wavPath = outputPath(args.value("output_name", "vocal_resonance.wav"), ".wav");

    engine_.silenceAll();
    engine_.stopSequencer();
    engine_.setMicToleranceCents(tolCents);
    engine_.setSyntheticVocal(true, freqHz, sweep);

    std::vector<float> audio;
    engine_.renderOffline(duration, audio, true);
    auto snap = engine_.snapshotTelemetry();
    engine_.setSyntheticVocal(false);

    if (!writeStereoWav16(wavPath, audio)) return {{"error", "Could not write WAV"}};
    auto metrics = AudioEngine::analyzeAudioBuffer(audio, AudioEngine::kDefaultSampleRate);

    json excited = json::array();
    const auto& pillars = engine_.temple().pillars();
    for (int idx : snap.sympatheticallyExcitedPillars) {
        if (idx >= 0 && idx < static_cast<int>(pillars.size())) {
            float pHz = engine_.pillarHz(pillars[idx]);
            excited.push_back({
                {"id", pillars[idx].id},
                {"ring", pillars[idx].ring},
                {"shape", pillars[idx].shape},
                {"freq_hz", pHz},
                {"cents_diff", TuningSystem::centsBetween(freqHz, pHz)}
            });
        }
    }

    return {
        {"status", "ok"},
        {"wav_path", wavPath.string()},
        {"vocal_freq_hz", freqHz},
        {"detected_pitch_hz", snap.detectedMicHz},
        {"tolerance_cents", tolCents},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"excited_pillar_count", excited.size()},
        {"excited_pillars", excited},
        {"metrics", metricsToJson(metrics)}
    };
}

json McpServer::toolCompareTuning432Vs440(const json& args) {
    float duration = std::clamp(args.value("duration_sec", 3.0f), 0.5f, 12.0f);
    std::string prefix = args.value("output_prefix", "compare");
    bool hasVocal = args.contains("vocal_freq_hz");
    float origA4 = engine_.referenceA4Hz();

    auto runForA4 = [&](float a4, const std::string& tag) -> json {
        engine_.setReferenceA4Hz(a4);
        if (hasVocal) {
            return toolSimulateVocalResonance({
                {"freq_hz", args["vocal_freq_hz"]},
                {"duration_sec", duration},
                {"output_name", prefix + "_" + tag + ".wav"}
            });
        }
        return toolSimulateStrikeExperiment({
            {"pillar_ids", args.value("pillar_ids", json::array())},
            {"duration_sec", duration},
            {"output_name", prefix + "_" + tag + ".wav"}
        });
    };

    json res440, res432;
    try {
        res440 = runForA4(440.0f, "440hz");
        res432 = runForA4(432.0f, "432hz");
    } catch (...) {
        engine_.setReferenceA4Hz(origA4);
        throw;
    }
    engine_.setReferenceA4Hz(origA4);
    if (res440.contains("error")) return res440;
    if (res432.contains("error")) return res432;

    return {
        {"status", "ok"},
        {"shift_cents", TuningSystem::centsBetween(432.0f, 440.0f)},
        {"result_440hz", res440},
        {"result_432hz", res432}
    };
}

json McpServer::toolMeasureRoomImpulseResponse(const json& args) {
    Vec3 src{args.value("sx", 2.4f), args.value("sy", 1.6f), args.value("sz", 2.4f)};
    float duration = std::clamp(args.value("duration_sec", 3.5f), 0.5f, 10.0f);
    auto wavPath = outputPath(args.value("output_name", "temple_ir.wav"), ".wav");

    std::vector<float> ir;
    AcousticMetrics m;
    engine_.renderImpulseResponse(src, duration, ir, m);

    if (!writeStereoWav16(wavPath, ir)) return {{"error", "Could not write impulse WAV"}};

    return {
        {"status", "ok"},
        {"wav_path", wavPath.string()},
        {"source_pos", {src.x, src.y, src.z}},
        {"listener_pos", {engine_.listenerPose().pos.x, engine_.listenerPose().pos.y, engine_.listenerPose().pos.z}},
        {"metrics", metricsToJson(m)}
    };
}

json McpServer::toolGetVerticalWaveSnapshot(const json& args) {
    int idx = args.contains("pillar_id") ? engine_.temple().findPillarIndexById(args.at("pillar_id").get<int>())
                                         : engine_.selectedPillarIndex();
    if (idx < 0) return {{"error", "Unknown pillar ID"}};

    const auto& amp = engine_.waveField().waveAmp(idx);
    const auto& env = engine_.waveField().waveEnvelope(idx);
    json tiers = json::array();
    float maxAbs = 0.0f;
    for (int y = 0; y < kVerticalTiers; ++y) {
        tiers.push_back(amp[y]);
        maxAbs = std::max(maxAbs, std::abs(amp[y]));
    }
    return {
        {"pillar_id", engine_.temple().pillars().at(idx).id},
        {"tiers", kVerticalTiers},
        {"max_abs_signal", maxAbs},
        {"wave_amplitude_by_height", tiers},
        {"envelope_peak", *std::max_element(env.begin(), env.end())}
    };
}

json McpServer::toolRenderAcousticMapPng(const json& args) {
    std::string outName = args.value("output_name", "acoustic_map.png");
    int selIdx = args.contains("pillar_id") ? engine_.temple().findPillarIndexById(args.at("pillar_id").get<int>())
                                            : engine_.selectedPillarIndex();
    if (selIdx < 0) return {{"error", "Unknown pillar ID"}};

    constexpr int W = 1024, H = 768;
    std::vector<unsigned char> img(static_cast<size_t>(W) * H * 4, 255);
    // Dark stone background
    for (int i = 0; i < W * H; ++i) {
        img[i * 4 + 0] = 15;
        img[i * 4 + 1] = 14;
        img[i * 4 + 2] = 20;
        img[i * 4 + 3] = 255;
    }

    auto setPx = [&](int x, int y, unsigned char r, unsigned char g, unsigned char b) {
        if (x < 0 || x >= W || y < 0 || y >= H) return;
        size_t idx = (static_cast<size_t>(y) * W + x) * 4;
        img[idx + 0] = r;
        img[idx + 1] = g;
        img[idx + 2] = b;
        img[idx + 3] = 255;
    };
    auto fillCircle = [&](int cx, int cy, int rad, unsigned char r, unsigned char g, unsigned char b) {
        for (int dy = -rad; dy <= rad; ++dy) {
            for (int dx = -rad; dx <= rad; ++dx) {
                if (dx * dx + dy * dy <= rad * rad) setPx(cx + dx, cy + dy, r, g, b);
            }
        }
    };

    // Left 680x768: Top-down 2D Temple Plan + Listener + Pillars
    const int mapCx = 340, mapCy = 384;
    const auto& room = engine_.temple().room();
    const float scale = std::min({24.f, 640.f/room.lengthM, 728.f/room.widthM});
    auto snap = engine_.snapshotTelemetry();
    const auto& pillars = engine_.temple().pillars();

    // These radii apply only to Belur.
    if (engine_.temple().presetId()==TemplePresetId::Belur42) {
        for (float ringR : {3.4f, 5.4f, 8.4f, 10.8f}) {
            int pr = static_cast<int>(ringR * scale);
            for (int a = 0; a < 720; ++a) {
                float rad = static_cast<float>(a) * 0.0087266f;
                setPx(mapCx + static_cast<int>(pr * std::cos(rad)),
                      mapCy + static_cast<int>(pr * std::sin(rad)), 45, 42, 52);
            }
        }
    }

    // Draw pillars
    for (size_t i = 0; i < pillars.size(); ++i) {
        int px = mapCx + static_cast<int>(pillars[i].position.x * scale);
        int py = mapCy + static_cast<int>(pillars[i].position.z * scale);
        float env = (i < snap.pillarEnvelopes.size()) ? std::clamp(snap.pillarEnvelopes[i] * 4.0f, 0.0f, 1.0f) : 0.0f;
        bool symp = std::find(snap.sympatheticallyExcitedPillars.begin(),
                              snap.sympatheticallyExcitedPillars.end(),
                              static_cast<int>(i)) != snap.sympatheticallyExcitedPillars.end();
        unsigned char r = static_cast<unsigned char>(std::min(255.0f, 120.0f + env * 135.0f));
        unsigned char g = static_cast<unsigned char>(std::min(255.0f, (symp ? 235.0f : 105.0f) + env * 110.0f));
        unsigned char b = static_cast<unsigned char>(std::min(255.0f, (symp ? 145.0f : 85.0f)));
        int rad = std::max(static_cast<int>(i) == selIdx ? 4 : 2, int(scale*((static_cast<int>(i) == selIdx) ? .55f : .39f)));
        fillCircle(px, py, rad, r, g, b);
    }

    // Draw listener at chosen 3D position (cyan-green marker)
    int lx = mapCx + static_cast<int>(snap.listener.pos.x * scale);
    int ly = mapCy + static_cast<int>(snap.listener.pos.z * scale);
    fillCircle(lx, ly, 10, 60, 245, 185);

    // Right panel (x = 700..1000, y = 80..688): Selected pillar's vertical sound wave (Time x Height)
    const int pX0 = 700, pY0 = 80, pW = 300, pH = 608;
    for (int y = 0; y < pH; ++y) {
        int tier = std::clamp(static_cast<int>((1.0f - static_cast<float>(y) / static_cast<float>(pH)) * kVerticalTiers),
                              0, kVerticalTiers - 1);
        for (int x = 0; x < pW; ++x) {
            int col = std::clamp(static_cast<int>(static_cast<float>(x) / static_cast<float>(pW) * kWaveHistoryFrames),
                                 0, kWaveHistoryFrames - 1);
            float v = engine_.waveField().historySample(tier, col, selIdx);
            float a = std::clamp(std::abs(v) * 2.2f, 0.0f, 1.0f);
            unsigned char r = (v >= 0.0f) ? static_cast<unsigned char>(25 + 230 * a) : static_cast<unsigned char>(20 + 35 * a);
            unsigned char g = (v >= 0.0f) ? static_cast<unsigned char>(22 + 175 * a) : static_cast<unsigned char>(25 + 175 * a);
            unsigned char b = (v >= 0.0f) ? static_cast<unsigned char>(30 + 40 * a)  : static_cast<unsigned char>(35 + 215 * a);
            setPx(pX0 + x, pY0 + y, r, g, b);
        }
    }

    auto pngPath = outputPath(outName, ".png");
    if (pngPath.has_parent_path()) std::filesystem::create_directories(pngPath.parent_path());
    int ok = stbi_write_png(pngPath.string().c_str(), W, H, 4, img.data(), W * 4);
    if (!ok) return {{"error","Could not write map"}};
    return {
        {"status", "ok"},
        {"png_path", pngPath.string()},
        {"width", W},
        {"height", H}
    };
}

json McpServer::dispatchToolCall(const std::string& name, const json& args) {
    if (!args.is_object()) return {{"error", "Tool arguments must be an object"}};
    for (const char* key : {"x","y","z","sx","sy","sz","yaw_deg"}) {
        if (args.contains(key) && (!args.at(key).is_number() || std::abs(args.at(key).get<double>()) > 10000))
            return {{"error", "Invalid listener or source coordinates"}};
    }
    if (args.contains("pillar_ids")) {
        const auto& ids = args.at("pillar_ids");
        if (!ids.is_array()) return {{"error", "Expected an array of pillar IDs"}};
        for (const auto& id : ids)
            if (!id.is_number_integer() || id < 1 || id > kMaxPillars ||
                !engine_.temple().findPillarById(id.get<int>()))
                return {{"error", "Invalid pillar ID for this hall"}};
    }
    if (name == "get_temple_state")             return toolGetTempleState(args);
    if (name == "describe_pillar")              return toolDescribePillar(args);
    if (name == "set_temple_preset")            return toolSetTemplePreset(args);
    if (name == "set_listener_position")        return toolSetListenerPosition(args);
    if (name == "set_room_acoustics") {
        auto p = engine_.acousticsParams();
        p.roomEnabled = args.value("enabled", p.roomEnabled);
        p.earlyGain = args.value("early_gain", p.earlyGain);
        p.reverbWet = args.value("reverb_wet", p.reverbWet);
        p.rt60Scale = args.value("rt60_scale", p.rt60Scale);
        p.soundSpeed = args.value("sound_speed", p.soundSpeed);
        p.sympathy = args.value("sympathy", p.sympathy);
        if (p.soundSpeed < 85 || p.soundSpeed > 1000 || p.sympathy < 0 || p.sympathy > 1 ||
            p.earlyGain < 0 || p.earlyGain > 1 || p.reverbWet < 0 || p.reverbWet > 1 ||
            p.rt60Scale < .3f || p.rt60Scale > 3.f) return {{"error","Invalid room settings"}};
        engine_.setAcousticsParams(p);
        return {{"enabled",p.roomEnabled},{"early_gain",p.earlyGain},
                {"reverb_wet",p.reverbWet},{"rt60_scale",p.rt60Scale},
                {"sound_speed",p.soundSpeed},{"sympathy",p.sympathy}};
    }
    if (name == "set_tuning")                   return toolSetTuning(args);
    if (name == "set_pillar_instrument")        return toolSetPillarInstrument(args);
    if (name == "render_score")                return toolRenderScore(args);
    if (name == "simulate_strike_experiment")   return toolSimulateStrikeExperiment(args);
    if (name == "simulate_vocal_resonance")     return toolSimulateVocalResonance(args);
    if (name == "compare_tuning_432_vs_440")    return toolCompareTuning432Vs440(args);
    if (name == "measure_room_impulse_response")return toolMeasureRoomImpulseResponse(args);
    if (name == "get_vertical_wave_snapshot")   return toolGetVerticalWaveSnapshot(args);
    if (name == "render_acoustic_map_png")      return toolRenderAcousticMapPng(args);
    if (name == "describe_music_lab")           return toolDescribeMusicLab();
    if (name == "surprise_patch") {
        const auto& seed = args.contains("seed") ? args.at("seed") : json(1);
        if (!seed.is_number_integer() || seed < 0 || seed > 0xFFFFFFFFll) return {{"error", "seed must be a whole number from 0"}};
        TempleModel hall = engine_.temple();
        if (args.contains("temple")) {
            TemplePresetId id;
            if (!parseTemplePreset(args.at("temple").get<std::string>(), id) || !hall.loadPreset(id, dataDir_))
                return {{"error", "Unknown temple"}};
        }
        return {{"patch", surprisePatch(hall, seed.get<uint32_t>())}};
    }
    if (name == "render_patch")                 return toolRenderPatch(args);
    if (name == "live_status")                  return live({{"cmd", "status"}});
    if (name == "live_stop")                    return live({{"cmd", "stop"}});
    if (name == "live_apply_patch")
        return live({{"cmd", args.value("fresh", args.contains("name")) ? "load" : "apply"}, {"patch", patchArgument(args)}});
    if (name == "live_play") {
        json request = {{"cmd", "play"}, {"events", args.at("events")}};
        if (args.contains("bpm")) request["bpm"] = args["bpm"];
        return live(request);
    }
    return {{"error", "Unknown tool: " + name}};
}

json McpServer::live(const json& request) {
    json reply = liveRequest(request);
    if (!reply.value("ok", false)) return {{"error", reply.value("error", "The app refused the request")}};
    reply.erase("ok");
    reply["status"] = "ok";
    return reply;
}

std::vector<std::filesystem::path> McpServer::patchFiles() const {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(dataDir_ / "patches", ec))
        if (f.path().extension() == ".json") files.push_back(f.path());
    std::sort(files.begin(), files.end());
    return files;
}

json McpServer::patchArgument(const json& args) const {
    if (args.contains("patch") == args.contains("name")) throw std::invalid_argument("Pass either patch or name");
    if (args.contains("patch")) return args.at("patch");
    const std::string name = args.at("name").get<std::string>();
    for (const auto& file : patchFiles()) {
        std::ifstream f(file);
        json patch = json::parse(f);
        if (file.stem().string() == name || patch.value("name", "") == name) return patch;
    }
    throw std::invalid_argument("No ready-made patch called " + name + ". describe_music_lab lists them");
}

json McpServer::toolDescribeMusicLab() {
    json scales = json::array();
    for (const auto& s : kScales) scales.push_back({{"key", s.key}, {"name", s.name}, {"mood", s.mood}});
    json patches = json::array();
    json example;
    for (const auto& file : patchFiles()) {
        std::ifstream f(file);
        const json patch = json::parse(f, nullptr, false);
        if (patch.is_discarded()) continue;
        patches.push_back({{"name", file.stem().string()}, {"title", patch.value("name", "")},
                           {"temple", patch.value("temple", "")}, {"note", patch.value("note", "")}});
        if (example.is_null()) example = patch;
    }
    json instruments = json::array();
    for (int i = 0; i < kInstrumentCount; ++i) instruments.push_back(instrumentTypeName(static_cast<InstrumentType>(i)));
    return {
        {"how_it_works", "The floor plan is a score. A playhead moves through the hall and strikes every pillar it touches, so "
                         "position becomes rhythm and pillar height, shape and place become pitch. "
                         "Each pillar is a stack of blocks (tiers) with tones of their own: a touch plays one of them, runs "
                         "through them or strikes them together. A step grid, a recorded "
                         "loop and a tanpura-like drone run on the same clock. A patch holds all of it. Every section and "
                         "field is optional: missing ones keep their current value, unknown ones are reported."},
        {"workflow", {"get_temple_state lists pillar IDs, rings and pitches of a hall. describe_pillar lists the tiers of one pillar.",
                      "surprise_patch gives a starting idea.",
                      "render_patch writes a WAV and returns loudness and spectrum, so you can check your work.",
                      "live_status shows what the user is hearing. live_apply_patch changes it. live_play adds single notes."}},
        {"fields", {
            {"temple", "belur, halebidu, el_castillo, stonehenge, suleymaniye or lepakshi (781 pillars, #34 hangs from the ceiling). Changing it clears lab, loop and instruments."},
            {"listener", "[x, z, yaw_degrees] in metres"},
            {"tuning", "a4 380-480, scale, root note name, just true for whole-number ratios"},
            {"room", "enabled, early_gain 0-1, reverb_wet 0-1, rt60_scale 0.3-3, dome_focus 0-1, sound_speed 85-1000 m/s, "
                     "sympathy 0-1, stair_chirp, clay_jars"},
            {"voice", "stone_morph 0-1 (bronze to soapstone), decay_scale 0.3-2.5, flute_octave_shift 0-3, hardness 0-1, shimmer 0-1, "
                      "feet as_built, stand or hang (a hanging pillar adds a hum 2.7 octaves below its tone)"},
            {"instruments", "{\"all\":name, name:[pillar IDs or \"ring 1\"..\"ring 4\"]}. Ring 1 is the outer edge, ring 4 the centre."},
            {"touch", "How a pillar is struck: whole, up, down, up_down, chord, or a tier number counted from the floor"},
            {"tempo", "bpm 20-300, swing 0-1, climb_beats 0.05-16 (time of a touch from floor to top)"},
            {"play", "true starts the readers, grid and loop"},
            {"seed", "whole number, repeats the same chances"},
            {"reader", {
                {"mode", "off; radar = a turning arm; ripple = a growing ring; sweep = a wall crossing the plan; "
                         "carving = the playhead climbs one pillar and each moulding plays the pillar tuned closest to its width; "
                         "rise = a level sheet of light climbs all pillars at once and plays every tier it passes"},
                {"touch", "how radar, ripple and sweep play each pillar"}, {"there_and_back", "true returns on the same way"},
                {"shape", "outline of the ripple: circle, square, triangle or star"},
                {"own_stone", "true lets the carved pillar sound its own tiers instead of other pillars"},
                {"beats", "length of one pass, 0.5-256"}, {"arms", "1-8"}, {"reverse", "true or false"},
                {"around_listener", "centre the playhead on the listener"}, {"angle_deg", "direction of sweep"},
                {"snap", "steps per beat, 0 = strike exactly on contact"}, {"density", "most strikes per step, 1-32"},
                {"chance", "0-1"}, {"level", "0-1"}, {"rings", "list of rings that may sound"}, {"pillar", "ID read by carving"}}},
            {"grid", "up to 8 rows {pillar, steps, chance, mute, touch}. steps is text, one character per sixteenth: X loud, x normal, "
                     "o soft, . rest, up to 32. Rows of different lengths drift against each other."},
            {"grid_on", "true or false, keeps the rows"},
            {"loop", "bars 1-16, snap, mute, notes [[beat, pillar_id, velocity, layer, touch]], the last two optional"},
            {"drone", "on, level 0-1. Tanpura strings on Sa and Pa."},
            {"click", "metronome"}}},
        {"instruments", instruments},
        {"scales", scales},
        {"ready_made_patches", patches},
        {"example", example}
    };
}

json McpServer::toolRenderPatch(const json& args) {
    const auto path = outputPath(args.value("output_name", "patch.wav"), ".wav");
    const float duration = args.value("duration_sec", 20.0f);
    if (!(duration >= 1 && duration <= 180)) return {{"error", "duration_sec must be between 1 and 180"}};
    json patch = patchArgument(args);
    const auto onHeap = std::make_unique<AudioEngine>(); // Too large for a small stack
    AudioEngine& take = *onHeap;
    if (!take.initialize(engine_.temple().presetId(), dataDir_)) return {{"error", "Could not load hall"}};
    if (patch.is_object() && !patch.contains("play")) patch["play"] = true;
    loadPatch(take, patch);
    std::vector<float> audio;
    take.renderOffline(duration, audio, false);
    constexpr size_t fade = AudioEngine::kDefaultSampleRate / 4;
    for (size_t i = 0; i < fade; ++i) {
        const float gain = static_cast<float>(i) / fade;
        audio[audio.size() - 2 * i - 1] *= gain;
        audio[audio.size() - 2 * i - 2] *= gain;
    }
    if (!writeStereoWav16(path, audio)) return {{"error", "Could not write WAV"}};
    const auto metrics = AudioEngine::analyzeAudioBuffer(audio, AudioEngine::kDefaultSampleRate);
    json result = {{"status", "ok"}, {"wav_path", path.string()}, {"duration_sec", duration},
                   {"temple", templePresetName(take.temple().presetId())}, {"metrics", metricsToJson(metrics)}};
    if (metrics.peakDbfs < -60)
        result["warning"] = "Almost silent. A patch needs a reader mode, grid rows, loop notes or the drone.";
    return result;
}

std::string McpServer::handleMessage(const std::string& jsonLine) {
    if (jsonLine.empty()) return "";
    json req;
    try {
        req = json::parse(jsonLine);
    } catch (const std::exception& e) {
        json err = {
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error", {{"code", -32700}, {"message", std::string("Parse error: ") + e.what()}}}
        };
        return err.dump();
    }

    if (!req.is_object() || !req.contains("method") || !req.at("method").is_string() ||
        !req.contains("jsonrpc") || req["jsonrpc"] != "2.0")
        return json{{"jsonrpc","2.0"},{"id",nullptr},{"error",{{"code",-32600},{"message","Invalid request"}}}}.dump();
    std::string method = req.at("method");
    bool hasId = req.contains("id") && !req["id"].is_null();
    json id = hasId ? req["id"] : json(nullptr);

    if (method == "notifications/initialized" || !hasId) {
        return ""; // JSON-RPC notifications receive no response
    }

    if (req.contains("params") && !req.at("params").is_object())
        return json{{"jsonrpc","2.0"},{"id",id},{"error",{{"code",-32602},{"message","Invalid params"}}}}.dump();
    json result;
    if (method == "initialize") {
        result = {
            {"protocolVersion", "2024-11-05"},
            {"capabilities", {
                {"tools", json::object()},
                {"resources", json::object()}
            }},
            {"serverInfo", {
                {"name", "ancient-temple-synth-mcp"},
                {"version", "0.5.0"}
            }}
        };
    } else if (method == "ping") {
        result = json::object();
    } else if (method == "tools/list") {
        result = {{"tools", buildToolsList()}};
    } else if (method == "tools/call") {
        const auto& params = req.value("params", json::object());
        json payload;
        try {
            payload = dispatchToolCall(params.at("name").get<std::string>(),
                                       params.value("arguments", json::object()));
        } catch (const std::exception& e) {
            payload = {{"error", e.what()}};
        }
        result = {
            {"content", json::array({
                {{"type", "text"}, {"text", payload.dump(2)}}
            })},
            {"isError", payload.contains("error")}
        };
    } else if (method == "resources/list") {
        result = {{"resources", buildResourcesList()}};
    } else if (method == "resources/read") {
        const auto& params = req.value("params", json::object());
        std::string uri = params.contains("uri") && params["uri"].is_string() ? params["uri"].get<std::string>() : "";
        std::filesystem::path filePath;
        if (uri == "temple://data/belur-42-pillars.json") filePath = dataDir_ / "belur-42-pillars.json";
        else if (uri == "temple://data/temples.json")     filePath = dataDir_ / "temples.json";
        else if (uri == "temple://data/river-of-steps.json") filePath = dataDir_ / "river-of-steps.json";
        std::ifstream f(filePath);
        std::stringstream ss;
        if (!f.is_open())
            return json{{"jsonrpc","2.0"},{"id",id},{"error",{{"code",-32002},{"message","Resource unavailable"}}}}.dump();
        ss << f.rdbuf();
        result = {
            {"contents", json::array({
                {{"uri", uri}, {"mimeType", "application/json"}, {"text", ss.str()}}
            })}
        };
    } else {
        json err = {
            {"jsonrpc", "2.0"},
            {"id", id},
            {"error", {{"code", -32601}, {"message", "Method not found: " + method}}}
        };
        return err.dump();
    }

    json resp = {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"result", result}
    };
    return resp.dump();
}

} // namespace temple
