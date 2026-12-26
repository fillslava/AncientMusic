#include "app/UiPanels.h"
#include "core/Patch.h"
#include "dsp/WavWriter.h"
#include "render/PitchColor.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>

namespace temple {

namespace {
const ImVec4 kGold(1.0f, .80f, .45f, 1.0f);
const ImVec4 kAccent(.80f, .48f, .16f, 1.0f), kAccentHot(.93f, .58f, .22f, 1.0f);
const std::filesystem::path kMyPatches = "my-patches";

void tooltip(const char* text) {
    if (text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 19);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

bool bigButton(const char* label, ImVec2 size, bool lit) {
    ImGui::PushStyleColor(ImGuiCol_Button, lit ? kAccent : ImGui::GetStyleColorVec4(ImGuiCol_Button));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lit ? kAccentHot : ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    const bool hit = ImGui::Button(label, size);
    ImGui::PopStyleColor(2);
    return hit;
}

// Buttons that share one row or more, the chosen one lit
template <size_t N>
bool segmented(const char* id, int& chosen, const std::array<const char*, N>& names, size_t columns = N) {
    ImGui::PushID(id);
    const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
    const float width = (ImGui::GetContentRegionAvail().x - gap * (columns - 1)) / columns;
    bool changed = false;
    for (size_t i = 0; i < N; ++i) {
        if (i % columns) ImGui::SameLine(0, gap);
        if (bigButton(names[i], {width, 0}, chosen == static_cast<int>(i))) {
            chosen = static_cast<int>(i);
            changed = true;
        }
    }
    ImGui::PopID();
    return changed;
}

void heading(const char* text) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, kGold);
    ImGui::SeparatorText(text);
    ImGui::PopStyleColor();
}

bool comboRow(const char* label, const char* preview) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .58f);
    return ImGui::BeginCombo(label, preview);
}

void listPatches(AudioEngine& engine, UiState& ui) {
    ui.patches.clear();
    for (const auto& folder : {engine.dataDir() / "patches", kMyPatches}) {
        std::error_code ec;
        std::vector<std::filesystem::path> found;
        for (const auto& f : std::filesystem::directory_iterator(folder, ec))
            if (f.path().extension() == ".json") found.push_back(f.path());
        std::sort(found.begin(), found.end());
        ui.patches.insert(ui.patches.end(), found.begin(), found.end());
    }
    ui.patchesListed = true;
}

// "03-lotus-ripple" reads as "Lotus ripple"
std::string patchTitle(const std::filesystem::path& path) {
    std::string s = path.stem().string();
    if (s.size() > 3 && std::isdigit(static_cast<unsigned char>(s[0])) && s[2] == '-') s.erase(0, 3);
    std::replace(s.begin(), s.end(), '-', ' ');
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

void openPatch(AudioEngine& engine, UiState& ui, const std::filesystem::path& path) {
    try {
        rememberSetup(engine, ui);
        loadPatchFile(engine, path);
        ui.patchName = patchTitle(path);
        std::ifstream f(path);
        ui.statusBanner = nlohmann::json::parse(f).value("note", "Loaded " + ui.patchName + ".");
    } catch (const std::exception& e) {
        ui.history.pop_back();
        ui.statusBanner = e.what();
    }
}

void savePatch(AudioEngine& engine, UiState& ui) {
    std::string name = ui.saveName.data();
    std::erase_if(name, [](unsigned char c) { return c < 32 || std::string_view("<>:\"/\\|?*.").find(c) != std::string_view::npos; });
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty()) {
        ui.statusBanner = "Type a name first.";
        return;
    }
    auto patch = patchToJson(engine);
    patch["name"] = name;
    std::error_code ec;
    std::filesystem::create_directories(kMyPatches, ec);
    const auto path = kMyPatches / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".json");
    if (std::filesystem::exists(path, ec)) {
        ui.statusBanner = "\"" + name + "\" exists already. Pick another name.";
        return;
    }
    std::ofstream f(path);
    f << patch.dump(2) << "\n";
    f.close();
    ui.statusBanner = f ? "Saved as my-patches/" + name + ".json" : "Could not write to my-patches.";
    ui.saveName[0] = 0;
    ui.patchName = name;
    ui.patchesListed = false;
}

void startBounce(AudioEngine& engine, UiState& ui) {
    // A private engine renders in the background. The one you hear plays on.
    auto patch = patchToJson(engine);
    patch["play"] = true;
    const auto data = engine.dataDir();
    const auto hall = engine.temple().presetId();
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const std::string path = "renders/idea-" + std::to_string(stamp) + ".wav";
    ui.bounce = std::async(std::launch::async, [patch, data, hall, path]() -> std::string {
        try {
            AudioEngine quiet;
            if (!quiet.initialize(hall, data)) return "Could not load the hall.";
            loadPatch(quiet, patch);
            std::vector<float> audio;
            quiet.renderOffline(45.0f, audio, false);
            const size_t fade = 2 * AudioEngine::kDefaultSampleRate;
            for (size_t i = 0; i < fade; ++i) {
                const float gain = static_cast<float>(i) / fade;
                audio[audio.size() - 1 - 2 * i] *= gain;
                audio[audio.size() - 2 - 2 * i] *= gain;
            }
            std::filesystem::create_directories("renders");
            return writeStereoWav16(path, audio) ? "Saved 45 seconds as " + path : "Could not write " + path;
        } catch (const std::exception& e) {
            return e.what();
        }
    });
    ui.statusBanner = "Rendering 45 seconds in the background.";
}

void makeTab(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    const float full = ImGui::GetContentRegionAvail().x;
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    if (bigButton("Surprise me", {full, 46 * ui.scale}, true)) {
        rememberSetup(engine, ui);
        ui.seed = std::random_device{}();
        const auto idea = surprisePatch(engine.temple(), ui.seed);
        loadPatch(engine, idea);
        ui.patchName = idea.value("name", "New idea");
        ui.statusBanner = "New idea. Press again for another, or change parts of it below.";
    }
    tooltip("Invents a scale, instruments, a rhythm and a way to read the building.");
    if (ImGui::Button("Change a bit", {(full - gap) / 2, 0})) {
        rememberSetup(engine, ui);
        applyPatch(engine, variationPatch(engine, std::random_device{}()));
        ui.statusBanner = "Changed two or three things. Go back brings the old version.";
    }
    tooltip("Keeps the idea and moves two or three details.");
    ImGui::SameLine();
    ImGui::BeginDisabled(ui.history.empty());
    if (ImGui::Button("Go back", {(full - gap) / 2, 0})) undoSetup(engine, ui);
    ImGui::EndDisabled();

    if (!ui.patchesListed) listPatches(engine, ui);
    ImGui::SetNextItemWidth(full);
    if (ImGui::BeginCombo("##ideas", ui.patchName.empty() ? "Ready-made ideas" : ui.patchName.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (const auto& path : ui.patches) {
            const bool mine = path.parent_path() == kMyPatches;
            const std::string label = patchTitle(path) + (mine ? "   (mine)##" : "##") + path.string();
            if (ImGui::Selectable(label.c_str())) openPatch(engine, ui, path);
        }
        ImGui::EndCombo();
    }

    LabSettings lab = engine.lab();
    bool changed = false;
    ImGui::Spacing();
    if (bigButton(lab.playing ? "Pause   (Enter)" : "Play   (Enter)", {(full - gap) / 2, 34 * ui.scale}, lab.playing)) {
        lab.playing = !lab.playing;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop all   (Space)", {(full - gap) / 2, 34 * ui.scale})) {
        stopEverything(engine, ui);
        return;
    }
    changed |= sliderRow("Tempo", &lab.bpm, 30, 200, "%.0f bpm");
    changed |= sliderRow("Swing", &lab.swing, 0, 1, "%.2f", "Holds back every second step, up to a triplet feel.");
    changed |= ImGui::Checkbox("Metronome", &lab.click);

    heading("Read the building");
    static constexpr int kOrder[] = {0, 1, 2, 3, 5, 4}; // Rise sits beside the other hall readers.
    int mode = kOrder[static_cast<int>(lab.reader)];
    if (segmented("reader", mode, std::array<const char*, 6>{"Off", "Radar", "Ripple", "Sweep", "Rise", "Carving"}, 3)) {
        mode = kOrder[mode];
        lab.reader = static_cast<ReaderMode>(mode);
        if (lab.reader == ReaderMode::Carving) lab.carvedPillar = engine.selectedPillarIndex();
        if (mode) lab.playing = true;
        changed = true;
    } else mode = static_cast<int>(lab.reader);
    static constexpr const char* kExplain[] = {
        "The pillars wait for you.",
        "An arm turns like a clock hand and rings each pillar it touches.",
        "A ring opens from the middle, like a drop in water.",
        "A wall of light walks through the hall.",
        "Light climbs one pillar. Thin parts of the carving play high notes, wide parts low ones.",
        "A sheet of light rises from the floor. Each pillar plays its blocks from bottom to top."};
    ImGui::PushTextWrapPos();
    ImGui::TextDisabled("%s", kExplain[mode]);
    ImGui::PopTextWrapPos();
    if (mode) {
        static constexpr float kTurns[] = {2, 4, 8, 12, 16, 24, 32, 64};
        char turn[24];
        std::snprintf(turn, sizeof(turn), "%g beats", lab.turnBeats);
        if (comboRow("One pass", turn)) {
            for (float beats : kTurns) {
                std::snprintf(turn, sizeof(turn), "%g beats", beats);
                if (ImGui::Selectable(turn, lab.turnBeats == beats)) { lab.turnBeats = beats; changed = true; }
            }
            ImGui::EndCombo();
        }
        if (lab.reader == ReaderMode::Radar) {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .58f);
            changed |= ImGui::SliderInt("Arms", &lab.arms, 1, 8);
        }
        if (lab.reader == ReaderMode::Ripple) {
            int shape = static_cast<int>(lab.rippleShape);
            if (segmented("shape", shape, std::array<const char*, 4>{"Circle", "Square", "Triangle", "Star"})) {
                lab.rippleShape = static_cast<RippleShape>(shape);
                changed = true;
            }
        }
        if (lab.reader == ReaderMode::Radar || lab.reader == ReaderMode::Ripple || lab.reader == ReaderMode::Sweep) {
            if (comboRow("Each pillar", touchName(lab.touch).c_str())) {
                for (int touch : {Touch::Whole, Touch::Up, Touch::Down, Touch::UpDown, Touch::Chord})
                    if (ImGui::Selectable(touchName(touch).c_str(), touch == lab.touch)) { lab.touch = touch; changed = true; }
                ImGui::EndCombo();
            }
            tooltip("Wide blocks of a pillar ring lower than narrow ones. Let the light run through them.");
            if (lab.touch == Touch::Up || lab.touch == Touch::Down || lab.touch == Touch::UpDown)
                changed |= sliderRow("Climb", &lab.climbBeats, .1f, 8, "%.2f beats", "Time from the floor to the top of a pillar.");
        }
        if (lab.reader == ReaderMode::Sweep) changed |= sliderRow("Direction", &lab.sweepAngle, 0, 360, "%.0f deg");
        if (lab.reader == ReaderMode::Carving) {
            const auto& pillars = engine.temple().pillars();
            const int now = std::clamp(lab.carvedPillar, 0, static_cast<int>(pillars.size()) - 1);
            ImGui::Text("Reading pillar #%d", pillars[now].id);
            ImGui::SameLine();
            ImGui::BeginDisabled(now == engine.selectedPillarIndex());
            if (ImGui::SmallButton("Read the selected one")) {
                lab.carvedPillar = engine.selectedPillarIndex();
                changed = true;
            }
            ImGui::EndDisabled();
            int own = lab.ownStone;
            if (segmented("own", own, std::array<const char*, 2>{"The hall answers", "Its own blocks"})) {
                lab.ownStone = own;
                changed = true;
            }
            tooltip("Either pillars with the right pitch play the shape, or the pillar itself does, block by block.");
        }
        changed |= ImGui::Checkbox("Backwards", &lab.reverse);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("There and back", &lab.thereAndBack);
        if (lab.reader == ReaderMode::Radar || lab.reader == ReaderMode::Ripple || lab.reader == ReaderMode::Sweep) {
            changed |= ImGui::Checkbox("Around me", &lab.aroundListener);
            tooltip("Centres the pattern on you. Walk, and the music changes.");
        }
        static constexpr const char* kSnaps[] = {"Off, exactly on touch", "1 per beat", "2 per beat", "3 per beat", "4 per beat",
                                                 "5 per beat", "6 per beat", "7 per beat", "8 per beat"};
        if (comboRow("Rhythm", kSnaps[std::clamp(lab.snap, 0, 8)])) {
            for (int i : {0, 1, 2, 3, 4, 6, 8})
                if (ImGui::Selectable(kSnaps[i], lab.snap == i)) { lab.snap = i; changed = true; }
            ImGui::EndCombo();
        }
        tooltip("Pulls the hits onto an even grid.");
        if (lab.snap > 0) {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .58f);
            changed |= ImGui::SliderInt("At once", &lab.density, 1, 8);
            tooltip("Most pillars that may ring together on one step.");
        }
        changed |= sliderRow("Luck", &lab.chance, 0.05f, 1, "%.2f", "1 plays every pillar. Lower leaves some out, by chance.");
        changed |= sliderRow("Loudness", &lab.level, 0.05f, 1);
        if (lab.reader != ReaderMode::Carving) {
            const bool wide = engine.temple().presetId() == TemplePresetId::Lepakshi;
            for (int r = 0; r < 4; ++r) {
                if (wide ? r % 2 : r) ImGui::SameLine(wide ? ImGui::GetContentRegionAvail().x * .5f : 0);
                bool on = lab.rings >> r & 1;
                if (ImGui::Checkbox(ringTitle(engine.temple().presetId(), r + 1), &on)) { lab.rings ^= 1 << r; changed = true; }
            }
        }
    }

    heading("Notes");
    TuningChoice tuning = engine.tuningChoice();
    bool retune = false;
    if (comboRow("Scale", kScales[tuning.scale].name)) {
        for (int i = 0; i < static_cast<int>(kScales.size()); ++i) {
            if (ImGui::Selectable(kScales[i].name, tuning.scale == i)) { tuning.scale = i; retune = true; }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kScales[i].mood);
        }
        ImGui::EndCombo();
    }
    if (tuning.scale) {
        ImGui::TextDisabled("%s", kScales[tuning.scale].mood);
        if (comboRow("Home note", kPitchNames[tuning.rootPc])) {
            for (int i = 0; i < 12; ++i)
                if (ImGui::Selectable(kPitchNames[i], tuning.rootPc == i)) { tuning.rootPc = i; retune = true; }
            ImGui::EndCombo();
        }
        retune |= ImGui::Checkbox("Pure ratios", &tuning.just);
        tooltip("Whole-number tuning as in Indian music. Off uses piano steps.");
    } else {
        ImGui::TextDisabled("The pitches measured from the stones");
    }
    if (retune) engine.setTuning(tuning);
    changed |= ImGui::Checkbox("Drone strings", &lab.drone);
    tooltip("Four quiet strings on the home note, like a tanpura.");
    if (lab.drone) changed |= sliderRow("Drone level", &lab.droneLevel, 0, 1);
    if (changed) engine.setLab(lab);

    heading("Keep it");
    ImGui::SetNextItemWidth(full * .58f);
    const bool enter = ImGui::InputTextWithHint("##save", "Name", ui.saveName.data(), ui.saveName.size(), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ImGui::Button("Save idea") || enter) savePatch(engine, ui);
    if (ui.bounce.valid() && ui.bounce.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        ui.statusBanner = ui.bounce.get();
    ImGui::BeginDisabled(ui.bounce.valid());
    if (ImGui::Button(ui.bounce.valid() ? "Rendering..." : "Make a 45 s sound file")) startBounce(engine, ui);
    ImGui::EndDisabled();
    (void)telemetry;
}

void hallTab(AudioEngine& engine, CameraState& camera, const TelemetrySnapshot& telemetry, UiState& ui) {
    static constexpr const char* kHalls[] = {"Belur, 42 pillars", "Halebidu, 125 pillars", "El Castillo, Chichen Itza",
                                             "Stonehenge", "S\xC3\xBCleymaniye, Istanbul", "Lepakshi, 781 pillars"};
    static_assert(std::size(kHalls) == kTemplePresetCount);
    const int now = static_cast<int>(engine.temple().presetId());
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##hall", kHalls[now])) {
        for (int i = 0; i < kTemplePresetCount; ++i)
            if (ImGui::Selectable(kHalls[i], i == now) && i != now) {
                rememberSetup(engine, ui);
                ui.patchName.clear();
                if (engine.loadTemplePreset(static_cast<TemplePresetId>(i)))
                    ui.statusBanner = std::string("Welcome to ") + kHalls[i] + ".";
                else ui.statusBanner = "Could not load this hall. Check the data folder.";
            }
        ImGui::EndCombo();
    }
    const auto site = engine.temple().presetId();
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
    if (ImGui::Button(camera.walking ? "Look from outside (F2)" : "Step inside (F2)", {half, 0})) camera.walking = !camera.walking;
    ImGui::SameLine();
    if (ImGui::Button("Map (M)", {half, 0})) camera.frame(site, true);

    heading("Go to");
    if (ImGui::Button(site == TemplePresetId::Belur42 ? "Under the dome" : "Start")) {
        engine.resetListenerToCenter4Pillars();
        camera.frame(site);
        camera.walking = true;
    }
    auto visit = [&](const char* name, float x, float z, float yaw, float tilt) {
        ImGui::SameLine();
        if (ImGui::GetCursorPosX() + ImGui::CalcTextSize(name).x > ImGui::GetWindowContentRegionMax().x) ImGui::NewLine();
        if (!ImGui::Button(name)) return;
        engine.setListenerPose({{x, 1.6f, z}, yaw, 0});
        camera.walking = true;
        camera.tilt = tilt;
    };
    switch (site) {
        case TemplePresetId::Belur42:
            visit("Lotus", .3f, .2f, .8f, 1.30f);
            visit("Shrine", -8.f, 0, 3.14159f, .05f);
            visit("East door", 6.6f, 1.2f, -.15f, .05f);
            break;
        case TemplePresetId::Halebidu125:
            visit("South hall", -8, 9, 0, .1f);
            visit("North hall", -8, -9, 0, .1f);
            visit("South Nandi", 9, 9, 0, .03f);
            visit("North Nandi", 9, -9, 0, .03f);
            break;
        case TemplePresetId::Suleymaniye:
            visit("Dome", 0, 0, 0, 1.36f);
            visit("Arcade", -20, 22, 0, .25f);
            break;
        case TemplePresetId::Stonehenge: visit("Approach", 21, 0, 3.14159f, .16f); break;
        case TemplePresetId::ElCastillo: visit("Plaza", -9, 21, -.37f, .23f); break;
        case TemplePresetId::Lepakshi:
            visit("Hanging pillar", 9.2f, -9.3f, 2.17f, -.38f);
            visit("Shrine", 0, 14, 1.5708f, .03f);
            visit("Serpent", -18.6f, -11.5f, 3.55f, .10f);
            visit("Swing", -26, -4.5f, 3.71f, .05f);
            visit("Creepers", -17.9f, 5, 2.4f, .05f);
            visit("Marriage hall", -28, 34.5f, -1.5708f, .10f);
            visit("Cloister", 40.2f, 46.4f, 3.1416f, .02f);
            visit("North gate", 9, -37.5f, 2.1f, .2f);
            break;
    }
    if (site == TemplePresetId::Lepakshi) {
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("Pillar counts and tones follow the Unfrozen Music film. The distances between the halls are an estimate.");
        ImGui::PopTextWrapPos();
    }

    heading("Air and stone");
    AcousticsParams ap = engine.acousticsParams();
    const auto& room = engine.temple().room();
    bool changed = ImGui::Checkbox("Echoes on", &ap.roomEnabled);
    ImGui::SameLine();
    ImGui::TextDisabled("ring for %.1f s", ap.rt60Scale * room.targetRT60);
    changed |= sliderRow("First echoes", &ap.earlyGain, 0, 1);
    changed |= sliderRow("Hall sound", &ap.reverbWet, 0, 1);
    changed |= sliderRow("Echo length", &ap.rt60Scale, .3f, 3, "%.2fx");
    changed |= sliderRow("Speed of sound", &ap.soundSpeed, 85, 1000, "%.0f m/s",
                         "343 in real air. Slow it down and distance turns into rhythm.");
    changed |= sliderRow("Neighbours answer", &ap.sympathy, 0, 1, "%.2f",
                         "Pillars tuned alike start to ring when one of them is struck.");
    if (room.hasDome) changed |= sliderRow("Dome focus", &ap.domeFocusGain, 0, 1);
    changed |= ImGui::Checkbox("91-step chirp", &ap.enableBraggChirp);
    tooltip("The stairs of El Castillo turn a clap into a bird-like chirp. Try it in any hall.");
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Clay jars", &ap.enableHelmholtz);
    tooltip("Sinan built jars into the S\xC3\xBCleymaniye to soak up low booming.");
    if (changed) engine.setAcousticsParams(ap);

    if (ImGui::CollapsingHeader("Exact position")) {
        ListenerPose lp = telemetry.listener;
        bool moved = sliderRow("X", &lp.pos.x, -.5f * room.lengthM, .5f * room.lengthM, "%.2f m");
        moved |= sliderRow("Z", &lp.pos.z, -.5f * room.widthM, .5f * room.widthM, "%.2f m");
        moved |= sliderRow("Ear height", &lp.pos.y, .5f, 4.2f, "%.2f m");
        float yaw = lp.yawRad * 57.29578f;
        if (sliderRow("Facing", &yaw, -180, 180, "%.0f deg")) {
            lp.yawRad = yaw * .01745329f;
            moved = true;
        }
        if (moved) engine.setListenerPose(lp);
    }
}

void soundTab(AudioEngine& engine, UiState& ui) {
    const auto& pillars = engine.temple().pillars();
    auto voiceCombo = [&](const char* label, auto&& included, auto&& assign) {
        int common = -1;
        bool any = false;
        for (const auto& p : pillars) {
            if (!included(p)) continue;
            const int t = static_cast<int>(p.instrument);
            common = !any ? t : common == t ? t : -1;
            any = true;
        }
        if (!any) return;
        if (comboRow(label, common < 0 ? "Mixed" : instrumentDisplayName(static_cast<InstrumentType>(common)))) {
            for (int i = 0; i < kInstrumentCount; ++i)
                if (ImGui::Selectable(instrumentDisplayName(static_cast<InstrumentType>(i)), common == i))
                    assign(static_cast<InstrumentType>(i));
            ImGui::EndCombo();
        }
    };
    heading("Instruments");
    voiceCombo("All pillars", [](const auto&) { return true; }, [&](InstrumentType t) { engine.setGlobalInstrument(t); });
    for (int r = 1; r <= 4; ++r)
        voiceCombo(ringTitle(engine.temple().presetId(), r), [r](const auto& p) { return p.ring == r; }, [&](InstrumentType t) {
            std::vector<int> ids;
            for (const auto& p : pillars) if (p.ring == r) ids.push_back(p.id);
            for (int id : ids) engine.setPillarInstrument(id, t);
        });
    ImGui::TextDisabled("Pick one pillar on the right to change just that one.");

    heading("Touch");
    VoiceParams vp = engine.voiceParams();
    int feet = static_cast<int>(vp.feet);
    bool changed = segmented("feet", feet, std::array<const char*, 3>{"As built", "All stand", "All hang"});
    vp.feet = static_cast<Feet>(feet);
    tooltip("A pillar that hangs from the ceiling can swing at its foot. That adds a deep hum far below its own tone. "
            "Lepakshi has one such pillar, #34.");
    LabSettings lab = engine.lab();
    if (sliderRow("Climb", &lab.climbBeats, .1f, 8, "%.2f beats", "Time from floor to top when you play a pillar block by block."))
        engine.setLab(lab);
    changed |= sliderRow("Mallet", &vp.hardness, 0, 1, "%.2f", "0 is soft felt, 1 is bare wood.");
    changed |= sliderRow("Shimmer", &vp.shimmer, 0, 1, "%.2f", "A slow wave inside each note, from stone that is not quite even.");
    changed |= sliderRow("Bronze to stone", &vp.stoneMorph, 0, 1);
    changed |= sliderRow("Ring time", &vp.decayScale, .3f, 2.5f, "%.2fx");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .58f);
    changed |= ImGui::SliderInt("Flute octave", &vp.fluteOctaveShift, 0, 3, "+%d");
    if (changed) engine.setVoiceParams(vp);

    heading("Concert pitch");
    float a4 = engine.referenceA4Hz();
    if (sliderRow("A4", &a4, 392, 466, "%.1f Hz")) engine.setReferenceA4Hz(a4);
    if (ImGui::Button("440 standard")) engine.setReferenceA4Hz(440);
    ImGui::SameLine();
    if (ImGui::Button("432 Verdi")) engine.setReferenceA4Hz(432);
    ImGui::SameLine();
    ImGui::TextDisabled("%+.1f cents", engine.tuning().referenceShiftCents());

    heading("Fixed patterns");
    static constexpr const char* kPatterns[] = {"None", "Centre to walls", "Four-voice round", "Pilgrim walk", "Gamelan layers", "All together"};
    if (comboRow("Pattern", kPatterns[ui.sequenceModeIdx])) {
        for (int i = 0; i < 6; ++i)
            if (ImGui::Selectable(kPatterns[i], ui.sequenceModeIdx == i)) {
                ui.sequenceModeIdx = i;
                engine.setSequenceMode(static_cast<SequenceMode>(i), ui.staggerSec);
                if (i) engine.startSequencer();
                else engine.stopSequencer();
            }
        ImGui::EndCombo();
    }
    if (sliderRow("Spacing", &ui.staggerSec, 0, .5f, "%.2f s"))
        engine.setSequenceMode(static_cast<SequenceMode>(ui.sequenceModeIdx), ui.staggerSec);
    if (ImGui::Button("Strike every pillar")) engine.strikeAllPillars(.7f);
}

void singTab(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    ImGui::PushTextWrapPos();
    ImGui::TextColored(kGold, "Wear headphones and start quietly. Speakers would howl.");
    bool mic = engine.isMicActive();
    if (ImGui::Checkbox("Microphone", &mic)) {
        if (engine.isRealtimeRunning()) engine.setMicEnabled(mic);
        else if (mic) engine.startRealtimeAudio(true);
        ui.micFailed = mic && !engine.isMicActive();
    }
    if (ui.micFailed) ImGui::TextWrapped("No microphone. Check the Windows input and microphone privacy settings.");
    if (engine.isMicActive()) ImGui::ProgressBar(std::min(1.f, telemetry.micRms * 5.f), ImVec2(-1, 0), "");

    const auto note = engine.tuning().analyzeFrequency(telemetry.detectedMicHz);
    if (telemetry.micVoiced) {
        ImGui::TextColored({.45f, 1, .75f, 1}, "%s   %+.0f cents   %.1f Hz   %s", note.noteName.c_str(), note.centsOffset,
                           telemetry.detectedMicHz, note.swaraName.c_str());
        ImGui::Text("%zu pillars hum along", telemetry.sympatheticallyExcitedPillars.size());
    } else {
        ImGui::TextDisabled("Hold a note. Pillars with the same pitch will hum along.");
    }
    if (ImGui::Checkbox("Pillars answer my voice", &ui.resonate)) engine.setVoiceResonance(ui.resonate);
    if (sliderRow("Mic level", &ui.micGain, .1f, 5)) engine.setMicGain(ui.micGain);
    if (sliderRow("How close", &ui.micToleranceCents, 10, 60, "%.0f cents", "How near your pitch must be to wake a pillar."))
        engine.setMicToleranceCents(ui.micToleranceCents);
    if (sliderRow("Voice in the hall", &ui.micVoiceWet, 0, 1, "%.2f", "0 is your dry voice, 1 only what the hall gives back."))
        engine.setMicVoiceWetMix(ui.micVoiceWet);

    heading("No microphone?");
    bool chant = ImGui::Checkbox("Test chant", &ui.synthVocalOn);
    ImGui::SameLine();
    chant |= ImGui::Checkbox("Slide up slowly", &ui.synthVocalSweep);
    chant |= sliderRow("Chant pitch", &ui.synthVocalHz, 65, 350, "%.1f Hz");
    if (chant) engine.setSyntheticVocal(ui.synthVocalOn, ui.synthVocalHz, ui.synthVocalSweep);
    ImGui::PopTextWrapPos();
}

void drawMap(AudioEngine& engine, TempleRenderer& renderer, CameraState& camera, const TelemetrySnapshot& telemetry, UiState& ui) {
    const auto& hall = engine.temple();
    const auto& io = ImGui::GetIO();
    const float s = ui.scale;
    ImGui::SetNextWindowPos({12 * s, 12 * s});
    ImGui::Begin("Plan", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration);
    const bool back = ImGui::Button("Back to the hall (M)");
    ImGui::Text("Click a pillar to ring it.");
    ImGui::Text("Shift-click the floor to move there.");
    ImGui::Text("Scroll to zoom. The pad keys work here too.");
    if (engine.isMicActive()) ImGui::TextColored({1, .58f, .33f, 1}, "MIC ON   Space turns it off");
    ImGui::End();

    const auto vp = camera.projMatrix(io.DisplaySize.x / std::max(1.f, io.DisplaySize.y)) * camera.viewMatrix();
    auto screen = [&](Vec3 p) {
        const auto q = vp * glm::vec4(p.x, p.y, p.z, 1);
        return ImVec2((1 + q.x / q.w) * .5f * io.DisplaySize.x, (1 - q.y / q.w) * .5f * io.DisplaySize.y);
    };
    auto* draw = ImGui::GetBackgroundDrawList();
    const int selected = engine.selectedPillarIndex();
    const float sa = engine.tuning().saHz();
    for (size_t i = 0; i < hall.pillars().size(); ++i) {
        const auto& p = hall.pillars()[i];
        const ImVec2 center = screen({p.position.x, p.heightM, p.position.z});
        const bool active = static_cast<int>(i) == selected;
        const float ring = i < telemetry.pillarEnvelopes.size() ? std::min(1.f, telemetry.pillarEnvelopes[i] * 4) : 0;
        const auto c = pitchColor(engine.pillarHz(p), sa);
        const float radius = ((active ? 6.f : 4.2f) + 7.f * ring) * s * (hall.pillars().size() > 200 ? .62f : 1.f);
        const ImU32 color = ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, .72f + .28f * ring});
        draw->AddCircleFilled(center, radius + 1.8f * s, IM_COL32(14, 18, 20, 225));
        draw->AddCircleFilled(center, radius, color);
        if (active) draw->AddCircle(center, radius + 4 * s, IM_COL32(255, 236, 190, 255), 0, 1.6f * s);
    }
    auto caption = [&](float x, float z, const char* title) {
        auto pos = screen({x, 0, z});
        const auto size = ImGui::CalcTextSize(title);
        pos.x -= size.x * .5f;
        pos.y -= size.y * .5f;
        draw->AddRectFilled({pos.x - 6, pos.y - 4}, {pos.x + size.x + 6, pos.y + size.y + 4}, IM_COL32(14, 32, 34, 218), 4);
        draw->AddText(pos, IM_COL32(250, 240, 217, 255), title);
    };
    if (hall.presetId() == TemplePresetId::Lepakshi) {
        caption(0, -55.5f, "North gate");
        caption(-60, 0, "West gate");
        caption(60, 0, "East gate");
        caption(0, 55.5f, "Cloister   363");
        caption(0, -24.4f, "Dance hall   70");
        caption(0, 42.8f, "Inner halls   97");
        caption(-28, 4.2f, "Hall of creepers   42");
        caption(-28, 44.6f, "Marriage hall   38");
        caption(-33, -3.9f, "Swing   4");
        caption(-19.8f, -18.4f, "Serpent");
        caption(28, 0, "Small halls   130");
        for (const auto& p : hall.pillars()) {
            if (!p.hanging) continue;
            const auto at = screen(p.position);
            draw->AddCircle(at, 9 * s, IM_COL32(255, 120, 90, 255), 0, 1.8f * s);
            draw->AddLine({at.x + 9 * s, at.y}, screen({22, 0, p.position.z}), IM_COL32(255, 120, 90, 255), 1.4f * s);
            caption(28, p.position.z, "Hanging pillar #34");
        }
    }
    if (hall.presetId() == TemplePresetId::Halebidu125) {
        caption(-8, -20, "North hall");
        caption(-8, 20, "South hall");
        caption(14, -17.5f, "North Nandi   19");
        caption(14, 17.5f, "South Nandi   30");
    }
    const auto marker = screen(telemetry.listener.pos);
    draw->AddCircleFilled(marker, 6 * s, IM_COL32(13, 40, 41, 230));
    draw->AddCircleFilled(marker, 4 * s, IM_COL32(73, 245, 197, 255));
    if (!io.WantCaptureMouse) {
        const int idx = renderer.pickPillar(io.MousePos.x, io.MousePos.y, int(io.DisplaySize.x), int(io.DisplaySize.y), hall, camera);
        if (idx >= 0) {
            const auto& p = hall.pillars()[idx];
            ImGui::SetTooltip("#%d   %s   %.1f Hz\n%s, %s", p.id, pillarNote(engine, p).c_str(), engine.pillarHz(p),
                              p.ringName.c_str(), instrumentDisplayName(p.instrument));
        }
    }
    drawStage(engine, telemetry, ui, false);
    if (back) {
        camera.frame(hall.presetId());
        camera.walking = true;
    }
}
} // namespace

const char* shortInstrument(InstrumentType type) {
    static constexpr const char* kNames[kInstrumentCount] = {"Bell", "Flute", "Organ", "Rubbed", "Carved wave", "Breath", "Glass", "String", "Drum"};
    return kNames[static_cast<int>(type)];
}

const char* ringTitle(TemplePresetId site, int ring) {
    static constexpr const char* kUsual[] = {"Edge", "Aisle", "Inner", "Centre"};
    static constexpr const char* kLepakshi[] = {"Cloister", "Courtyard", "Inner halls", "Dance hall"};
    return (site == TemplePresetId::Lepakshi ? kLepakshi : kUsual)[std::clamp(ring, 1, 4) - 1];
}

std::string touchName(int touch) {
    if (touch > 0) return "Block " + std::to_string(touch) + (touch == 1 ? ", at the floor" : "");
    for (size_t i = 1; i < kHands.size(); ++i)
        if (kHands[i].touch == touch) return kHands[i].name;
    return "";
}

std::string pillarNote(const AudioEngine& engine, const PillarSpec& p, int tier) {
    float hz = engine.tierHz(p, tier);
    if (p.instrument == InstrumentType::BansuriFlute) hz *= std::exp2(float(engine.voiceParams().fluteOctaveShift));
    if (p.instrument == InstrumentType::GlassMallet) hz *= 4;
    return engine.tuning().analyzeFrequency(hz).noteName;
}

bool sliderRow(const char* label, float* value, float low, float high, const char* format, const char* tip) {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * .58f);
    const bool changed = ImGui::SliderFloat(label, value, low, high, format, ImGuiSliderFlags_AlwaysClamp);
    tooltip(tip);
    return changed;
}

void stopEverything(AudioEngine& engine, UiState& ui) {
    if (engine.isMicActive()) engine.setMicEnabled(false);
    engine.silenceAll();
    ui.synthVocalOn = false;
    ui.sequenceModeIdx = 0;
}

void rememberSetup(const AudioEngine& engine, UiState& ui) {
    ui.history.push_back(patchToJson(engine));
    ui.history.back()["name"] = ui.patchName;
    if (ui.history.size() > 40) ui.history.erase(ui.history.begin());
}

void undoSetup(AudioEngine& engine, UiState& ui) {
    if (ui.history.empty()) return;
    const auto patch = ui.history.back();
    ui.history.pop_back();
    try {
        loadPatch(engine, patch);
        ui.patchName = patch.value("name", "");
        ui.statusBanner = "Back to the version before.";
    } catch (const std::exception& e) {
        ui.statusBanner = e.what();
    }
}

void loadPatchByName(AudioEngine& engine, UiState& ui, const std::string& name) {
    listPatches(engine, ui);
    for (const auto& path : ui.patches)
        if (path.stem().string() == name || patchTitle(path) == name) return openPatch(engine, ui, path);
    openPatch(engine, ui, name);
}

void setUpStyle(float scale) {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 9;
    style.ChildRounding = style.PopupRounding = 7;
    style.FrameRounding = style.GrabRounding = 5;
    style.TabRounding = 6;
    style.WindowBorderSize = 1;
    style.WindowPadding = {14, 12};
    style.FramePadding = {9, 5};
    style.ItemSpacing = {8, 7};
    style.ItemInnerSpacing = {6, 5};
    style.ScrollbarSize = 11;
    style.SeparatorTextBorderSize = 1;
    style.SeparatorTextPadding = {0, 4};
    auto* c = style.Colors;
    c[ImGuiCol_Text] = {.95f, .92f, .86f, 1};
    c[ImGuiCol_TextDisabled] = {.66f, .62f, .56f, 1};
    c[ImGuiCol_WindowBg] = {.070f, .062f, .060f, .93f};
    c[ImGuiCol_PopupBg] = {.095f, .083f, .078f, .98f};
    c[ImGuiCol_Border] = {.42f, .32f, .20f, .42f};
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgCollapsed] = {.095f, .080f, .072f, .96f};
    c[ImGuiCol_TitleBgActive] = {.150f, .115f, .085f, 1};
    c[ImGuiCol_FrameBg] = {.160f, .137f, .122f, 1};
    c[ImGuiCol_FrameBgHovered] = {.225f, .185f, .155f, 1};
    c[ImGuiCol_FrameBgActive] = {.28f, .22f, .17f, 1};
    c[ImGuiCol_Button] = {.220f, .180f, .150f, 1};
    c[ImGuiCol_ButtonHovered] = {.33f, .255f, .19f, 1};
    c[ImGuiCol_ButtonActive] = {.47f, .33f, .19f, 1};
    c[ImGuiCol_Header] = {.215f, .172f, .138f, 1};
    c[ImGuiCol_HeaderHovered] = {.33f, .25f, .18f, 1};
    c[ImGuiCol_HeaderActive] = {.42f, .30f, .19f, 1};
    c[ImGuiCol_Tab] = {.150f, .125f, .108f, 1};
    c[ImGuiCol_TabHovered] = {.45f, .31f, .17f, 1};
    c[ImGuiCol_TabSelected] = {.37f, .26f, .15f, 1};
    c[ImGuiCol_TabSelectedOverline] = kGold;
    c[ImGuiCol_SliderGrab] = {.83f, .56f, .26f, 1};
    c[ImGuiCol_SliderGrabActive] = {1, .72f, .37f, 1};
    c[ImGuiCol_CheckMark] = kGold;
    c[ImGuiCol_Separator] = {.42f, .32f, .20f, .55f};
    c[ImGuiCol_PlotHistogram] = {.90f, .62f, .28f, 1};
    c[ImGuiCol_PlotLines] = {.98f, .80f, .48f, 1};
    c[ImGuiCol_ScrollbarBg] = {0, 0, 0, .12f};
    c[ImGuiCol_ScrollbarGrab] = {.33f, .26f, .20f, 1};
    c[ImGuiCol_ResizeGrip] = {.42f, .32f, .20f, .35f};
    c[ImGuiCol_TextSelectedBg] = {.60f, .40f, .18f, .6f};
    c[ImGuiCol_NavHighlight] = kGold;
    style.ScaleAllSizes(scale);
}

void drawTempleUiPanels(AudioEngine& engine, TempleRenderer& renderer, CameraState& camera,
                        const TelemetrySnapshot& telemetry, UiState& ui) {
    const auto& io = ImGui::GetIO();
    const float s = ui.scale;
    ui.relayout = ui.laidOut.x != io.DisplaySize.x || ui.laidOut.y != io.DisplaySize.y;
    if (ui.relayout) {
        // Room for three columns needs about 1180 units of width.
        if (ui.laidOut.x > 0 || io.DisplaySize.x < 1180 * s) ui.showInspector = io.DisplaySize.x >= 1180 * s;
        ui.laidOut = io.DisplaySize;
    }
    if (engine.recorder().full()) saveTake(engine, ui);
    if (camera.plan) return drawMap(engine, renderer, camera, telemetry, ui);
    if (ui.compact) {
        ImGui::SetNextWindowPos({12 * s, 12 * s});
        ImGui::Begin("Listening", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration);
        ImGui::Text("F1  Show controls     F2  %s     M  Map", camera.walking ? "Look from outside" : "Step inside");
        ImGui::TextDisabled("Arrow keys walk. Drag with the right mouse button to look around.");
        if (engine.isMicActive()) ImGui::TextColored({1, .58f, .33f, 1}, "MIC ON   Space turns it off");
        ImGui::End();
        drawStage(engine, telemetry, ui, true);
        return;
    }

    const auto when = ui.relayout ? ImGuiCond_Always : ImGuiCond_Appearing;
    ImGui::SetNextWindowPos({12 * s, 12 * s}, when);
    ImGui::SetNextWindowSize({std::min(352 * s, io.DisplaySize.x - 24 * s), io.DisplaySize.y - 24 * s}, when);
    ImGui::Begin("Temple Lab", nullptr, ImGuiWindowFlags_NoCollapse);
    const float footer = ImGui::GetTextLineHeightWithSpacing() * 4.4f;
    if (ImGui::BeginTabBar("main")) {
        int index = 0;
        auto tab = [&](const char* name, auto&& body) {
            if (!ImGui::BeginTabItem(name, nullptr, ui.mainTab == index++ ? ImGuiTabItemFlags_SetSelected : 0)) return;
            ImGui::BeginChild(name, {0, -footer});
            body();
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        tab("Make", [&] { makeTab(engine, telemetry, ui); });
        tab("Hall", [&] { hallTab(engine, camera, telemetry, ui); });
        tab("Sound", [&] { soundTab(engine, ui); });
        tab("Sing", [&] { singTab(engine, telemetry, ui); });
        ui.mainTab = -1;
        ImGui::EndTabBar();
    }
    ImGui::Separator();
    ImGui::Checkbox("Let an AI join", &ui.liveWanted);
    tooltip("An AI assistant connected through temple_mcp can hear what is set up here, change it and play along. "
            "Only programs on this computer, under your account, can connect.");
    ImGui::SameLine();
    const double ago = ImGui::GetTime() - ui.liveSeen;
    if (ui.liveWanted && ui.liveSeen >= 0 && ago < 90)
        ImGui::TextColored({.45f, 1, .75f, 1}, ago < 4 ? "%s now" : "%s %.0f s ago", ui.liveAction.c_str(), ago);
    else ImGui::TextDisabled(ui.liveWanted ? "waiting" : "off");
    if (!ui.showInspector) {
        if (ImGui::SmallButton("Listen panel (F3)")) ui.showInspector = true;
    }
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(ui.statusBanner.c_str());
    ImGui::PopTextWrapPos();
    ImGui::End();

    drawStage(engine, telemetry, ui, true);
    if (ui.showInspector) drawInspector(engine, telemetry, ui);
}

} // namespace temple
