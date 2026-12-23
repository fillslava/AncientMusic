#include "mcp/McpServer.h"
#include "dsp/WavWriter.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <fstream>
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
            {"description", "Return current temple preset, 3D listener pose, reference A4 tuning (440/432 Hz), pillar instruments, and acoustic parameters."},
            {"inputSchema", {{"type", "object"}, {"properties", json::object()}}}
        },
        {
            {"name", "set_temple_preset"},
            {"description", "Switch active 3D temple preset (belur-chennakeshava, halebidu-hoysaleswara, chichen-itza-el-castillo, stonehenge, istanbul-suleymaniye)."},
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
            {"name", "set_tuning"},
            {"description", "Set global reference pitch A4 in Hz (e.g. 432.0 or 440.0) and return shifted pillar frequencies & Indian swaras."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {{"reference_a4_hz", {{"type", "number"}}}}},
                {"required", json::array({"reference_a4_hz"})}
            }}
        },
        {
            {"name", "set_pillar_instrument"},
            {"description", "Swap pillar synthesis instrument (modal_bell, bansuri_flute, pipe_organ, rubbed_stone, profile_wavetable, breath_drone) globally or for specific pillar IDs."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"instrument", {{"type", "string"}}},
                    {"pillar_ids", {{"type", "array"}, {"items", {{"type", "integer"}}}}},
                    {"flute_octave_shift", {{"type", "integer"}}},
                    {"stone_morph", {{"type", "number"}}}
                }},
                {"required", json::array({"instrument"})}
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
            {"description", "Render a 1024x1024 PNG showing the 2D temple pillar layout, listener at center of 4 pillars, sympathetically glowing pillars, and the selected pillar's vertical sound wave signal-strength heatmap."},
            {"inputSchema", {
                {"type", "object"},
                {"properties", {
                    {"pillar_id", {{"type", "integer"}}},
                    {"output_name", {{"type", "string"}}}
                }}
            }}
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
        }
    });
}

json McpServer::toolGetTempleState() {
    auto snap = engine_.snapshotTelemetry();
    const auto& t = engine_.temple();
    json pillarsJson = json::array();
    for (size_t i = 0; i < t.pillars().size(); ++i) {
        const auto& p = t.pillars()[i];
        float hz = engine_.tuning().scaleFreq(p.baseHzAt440);
        auto nInfo = engine_.tuning().analyzeFrequency(hz);
        pillarsJson.push_back({
            {"id", p.id},
            {"ring", p.ring},
            {"shape", p.shape},
            {"instrument", instrumentTypeName(p.instrument)},
            {"freq_hz", hz},
            {"note", nInfo.noteName},
            {"swara", nInfo.swaraName},
            {"pos", {p.position.x, p.position.y, p.position.z}}
        });
    }
    return {
        {"temple", t.name()},
        {"preset", templePresetName(t.presetId())},
        {"location", t.location()},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"reference_shift_cents", engine_.tuning().referenceShiftCents()},
        {"central_dome_sa_hz", engine_.tuning().saHz()},
        {"listener", {
            {"x", snap.listener.pos.x},
            {"y", snap.listener.pos.y},
            {"z", snap.listener.pos.z},
            {"yaw_deg", snap.listener.yawRad * 57.29578f}
        }},
        {"pillar_count", t.pillars().size()},
        {"pillars", pillarsJson}
    };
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
    if (args.contains("preset") && args["preset"].get<std::string>() == "center_4_pillars") {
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
    return {{"status", "ok"}, {"listener", {{"x", lp.pos.x}, {"y", lp.pos.y}, {"z", lp.pos.z}}}};
}

json McpServer::toolSetTuning(const json& args) {
    float a4 = args.value("reference_a4_hz", 440.0f);
    engine_.setReferenceA4Hz(a4);
    return {
        {"status", "ok"},
        {"reference_a4_hz", engine_.referenceA4Hz()},
        {"shift_cents_vs_440", engine_.tuning().referenceShiftCents()},
        {"central_sa_hz", engine_.tuning().saHz()},
        {"belur_mean_hz", engine_.tuning().scaleFreq(123.3f)}
    };
}

json McpServer::toolSetPillarInstrument(const json& args) {
    std::string instStr = args.value("instrument", "modal_bell");
    InstrumentType inst;
    if (!parseInstrumentType(instStr, inst)) {
        return {{"error", "Unknown instrument: " + instStr}};
    }
    VoiceParams vp = engine_.voiceParams();
    if (args.contains("flute_octave_shift")) vp.fluteOctaveShift = args["flute_octave_shift"].get<int>();
    if (args.contains("stone_morph")) vp.stoneMorph = args["stone_morph"].get<float>();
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

json McpServer::toolSimulateStrikeExperiment(const json& args) {
    std::string outName = args.value("output_name", "strike_experiment.wav");
    std::string pattern = args.value("pattern", "");
    float stagger = args.value("stagger_sec", 0.10f);
    float duration = std::clamp(args.value("duration_sec", 4.0f), 0.5f, 20.0f);

    engine_.silenceAll();
    engine_.stopSequencer();
    engine_.setSyntheticVocal(false);

    if (!pattern.empty()) {
        SequenceMode mode;
        if (parseSequenceMode(pattern, mode)) {
            engine_.setSequenceMode(mode, stagger);
            engine_.startSequencer();
        }
    } else if (args.contains("pillar_ids") && args["pillar_ids"].is_array() && !args["pillar_ids"].empty()) {
        int firstIdx = -1;
        for (const auto& id : args["pillar_ids"]) {
            int pid = id.get<int>();
            engine_.strikePillarById(pid, 0.90f);
            if (firstIdx < 0) firstIdx = engine_.temple().findPillarIndexById(pid);
        }
        if (firstIdx >= 0) engine_.setSelectedPillarIndex(firstIdx);
    } else {
        // Default: strike the 4 central pillars surrounding the listener
        for (int id = 39; id <= 42; ++id) engine_.strikePillarById(id, 0.85f);
    }

    std::vector<float> audio;
    engine_.renderOffline(duration, audio, true);
    engine_.stopSequencer();

    auto wavPath = rendersDir_ / outName;
    writeStereoWav16(wavPath, audio, AudioEngine::kDefaultSampleRate);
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
    std::string outName = args.value("output_name", "vocal_resonance.wav");

    engine_.silenceAll();
    engine_.stopSequencer();
    engine_.setMicToleranceCents(tolCents);
    engine_.setSyntheticVocal(true, freqHz, sweep);

    std::vector<float> audio;
    engine_.renderOffline(duration, audio, true);
    auto snap = engine_.snapshotTelemetry();
    engine_.setSyntheticVocal(false);

    auto wavPath = rendersDir_ / outName;
    writeStereoWav16(wavPath, audio, AudioEngine::kDefaultSampleRate);
    auto metrics = AudioEngine::analyzeAudioBuffer(audio, AudioEngine::kDefaultSampleRate);

    json excited = json::array();
    const auto& pillars = engine_.temple().pillars();
    for (int idx : snap.sympatheticallyExcitedPillars) {
        if (idx >= 0 && idx < static_cast<int>(pillars.size())) {
            float pHz = engine_.tuning().scaleFreq(pillars[idx].baseHzAt440);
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
            {"pillar_ids", args.value("pillar_ids", json::array({39, 40, 41, 42}))},
            {"duration_sec", duration},
            {"output_name", prefix + "_" + tag + ".wav"}
        });
    };

    json res440 = runForA4(440.0f, "440hz");
    json res432 = runForA4(432.0f, "432hz");
    engine_.setReferenceA4Hz(origA4);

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
    std::string outName = args.value("output_name", "temple_ir.wav");

    std::vector<float> ir;
    AcousticMetrics m;
    engine_.renderImpulseResponse(src, duration, ir, m);

    auto wavPath = rendersDir_ / outName;
    writeStereoWav16(wavPath, ir, AudioEngine::kDefaultSampleRate);

    return {
        {"status", "ok"},
        {"wav_path", wavPath.string()},
        {"source_pos", {src.x, src.y, src.z}},
        {"listener_pos", {engine_.listenerPose().pos.x, engine_.listenerPose().pos.y, engine_.listenerPose().pos.z}},
        {"metrics", metricsToJson(m)}
    };
}

json McpServer::toolGetVerticalWaveSnapshot(const json& args) {
    int pillarId = args.value("pillar_id", 39);
    int idx = engine_.temple().findPillarIndexById(pillarId);
    if (idx < 0) idx = engine_.selectedPillarIndex();

    const auto& amp = engine_.waveField().waveAmp(idx);
    const auto& env = engine_.waveField().waveEnvelope(idx);
    json tiers = json::array();
    float maxAbs = 0.0f;
    for (int y = 0; y < kVerticalTiers; ++y) {
        tiers.push_back(amp[y]);
        maxAbs = std::max(maxAbs, std::abs(amp[y]));
    }
    return {
        {"pillar_id", (idx >= 0 && idx < static_cast<int>(engine_.temple().pillars().size())) ? engine_.temple().pillars()[idx].id : pillarId},
        {"tiers", kVerticalTiers},
        {"max_abs_signal", maxAbs},
        {"wave_amplitude_by_height", tiers},
        {"envelope_peak", *std::max_element(env.begin(), env.end())}
    };
}

json McpServer::toolRenderAcousticMapPng(const json& args) {
    std::string outName = args.value("output_name", "acoustic_map.png");
    int pillarId = args.value("pillar_id", 39);
    int selIdx = engine_.temple().findPillarIndexById(pillarId);
    if (selIdx < 0) selIdx = engine_.selectedPillarIndex();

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
    const float scale = 24.0f; // pixels per meter
    auto snap = engine_.snapshotTelemetry();
    const auto& pillars = engine_.temple().pillars();

    // Draw concentric rings
    for (float ringR : {3.4f, 5.4f, 8.4f, 10.8f}) {
        int pr = static_cast<int>(ringR * scale);
        for (int a = 0; a < 720; ++a) {
            float rad = static_cast<float>(a) * 0.0087266f;
            setPx(mapCx + static_cast<int>(pr * std::cos(rad)),
                  mapCy + static_cast<int>(pr * std::sin(rad)), 45, 42, 52);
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
        int rad = (static_cast<int>(i) == selIdx) ? 13 : 9;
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
            float v = engine_.waveField().historySample(tier, col);
            float a = std::clamp(std::abs(v) * 2.2f, 0.0f, 1.0f);
            unsigned char r = (v >= 0.0f) ? static_cast<unsigned char>(25 + 230 * a) : static_cast<unsigned char>(20 + 35 * a);
            unsigned char g = (v >= 0.0f) ? static_cast<unsigned char>(22 + 175 * a) : static_cast<unsigned char>(25 + 175 * a);
            unsigned char b = (v >= 0.0f) ? static_cast<unsigned char>(30 + 40 * a)  : static_cast<unsigned char>(35 + 215 * a);
            setPx(pX0 + x, pY0 + y, r, g, b);
        }
    }

    auto pngPath = rendersDir_ / outName;
    if (pngPath.has_parent_path()) std::filesystem::create_directories(pngPath.parent_path());
    int ok = stbi_write_png(pngPath.string().c_str(), W, H, 4, img.data(), W * 4);
    return {
        {"status", ok ? "ok" : "error"},
        {"png_path", pngPath.string()},
        {"width", W},
        {"height", H}
    };
}

json McpServer::dispatchToolCall(const std::string& name, const json& args) {
    if (name == "get_temple_state")             return toolGetTempleState();
    if (name == "set_temple_preset")            return toolSetTemplePreset(args);
    if (name == "set_listener_position")        return toolSetListenerPosition(args);
    if (name == "set_tuning")                   return toolSetTuning(args);
    if (name == "set_pillar_instrument")        return toolSetPillarInstrument(args);
    if (name == "simulate_strike_experiment")   return toolSimulateStrikeExperiment(args);
    if (name == "simulate_vocal_resonance")     return toolSimulateVocalResonance(args);
    if (name == "compare_tuning_432_vs_440")    return toolCompareTuning432Vs440(args);
    if (name == "measure_room_impulse_response")return toolMeasureRoomImpulseResponse(args);
    if (name == "get_vertical_wave_snapshot")   return toolGetVerticalWaveSnapshot(args);
    if (name == "render_acoustic_map_png")      return toolRenderAcousticMapPng(args);
    return {{"error", "Unknown tool: " + name}};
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

    std::string method = req.value("method", "");
    bool hasId = req.contains("id") && !req["id"].is_null();
    json id = hasId ? req["id"] : json(nullptr);

    if (method == "notifications/initialized" || !hasId) {
        return ""; // JSON-RPC notifications receive no response
    }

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
                {"version", "0.1.0"}
            }}
        };
    } else if (method == "ping") {
        result = json::object();
    } else if (method == "tools/list") {
        result = {{"tools", buildToolsList()}};
    } else if (method == "tools/call") {
        const auto& params = req.value("params", json::object());
        std::string toolName = params.value("name", "");
        json args = params.value("arguments", json::object());
        json payload = dispatchToolCall(toolName, args);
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
        std::string uri = params.value("uri", "");
        std::filesystem::path filePath;
        if (uri == "temple://data/belur-42-pillars.json") filePath = dataDir_ / "belur-42-pillars.json";
        else if (uri == "temple://data/temples.json")     filePath = dataDir_ / "temples.json";
        std::ifstream f(filePath);
        std::stringstream ss;
        if (f.is_open()) ss << f.rdbuf();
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
