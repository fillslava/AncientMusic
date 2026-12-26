#include "app/UiPanels.h"
#include "core/Patch.h"
#include "dsp/WavWriter.h"
#include "render/PitchColor.h"

#include <imgui.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>

namespace temple {

namespace {
// Belur pads in the order of the River of Steps lesson
constexpr int ids[] = {40, 11, 25, 9, 5, 17, 36, 7, 3, 42, 41, 39, 35, 15, 30, 32};
constexpr char letters[] = "QWERTYUIASDFGHJK";

struct Pad { int pillar = -1, touch = Touch::Whole; };

// What the sixteen pads play
std::array<Pad, 16> padStones(const AudioEngine& engine, UiState& ui, int& banks) {
    const auto& hall = engine.temple();
    const auto& pillars = hall.pillars();
    std::array<Pad, 16> pads;
    banks = 1;
    const int hand = kHands[ui.hand].touch;
    if (ui.padOrder == PadOrder::Blocks) {
        // The blocks of the selected pillar from the floor up, then ways to run through them
        const int pillar = std::clamp(engine.selectedPillarIndex(), 0, static_cast<int>(pillars.size()) - 1);
        const int blocks = pillars[pillar].tierCount;
        for (int i = 0; i < std::min(blocks, 16); ++i) pads[i] = {pillar, i + 1};
        int at = blocks <= 8 ? 8 : blocks;
        for (int touch : {Touch::Whole, Touch::Up, Touch::Down, Touch::Chord, Touch::UpDown})
            if (at < 16) pads[at++] = {pillar, touch};
        return pads;
    }
    if (ui.padOrder == PadOrder::Song && hall.presetId() == TemplePresetId::Belur42) {
        for (int i = 0; i < 16; ++i) pads[i] = {hall.findPillarIndexById(ids[i]), ui.hand ? hand : 0};
        return pads;
    }
    std::vector<int> order(pillars.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    if (ui.padOrder != PadOrder::Number) {
        // One pad per pitch, lowest first, so that any row of keys is a scale.
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return engine.pillarHz(pillars[a]) < engine.pillarHz(pillars[b]); });
        std::vector<int> unique;
        for (int i : order)
            if (unique.empty() || engine.pillarHz(pillars[i]) > 1.01f * engine.pillarHz(pillars[unique.back()])) unique.push_back(i);
        order = std::move(unique);
    }
    banks = (static_cast<int>(order.size()) + 15) / 16;
    ui.padBank = std::clamp(ui.padBank, 0, banks - 1);
    for (int i = 0; i < 16; ++i) {
        const size_t k = ui.padBank * 16 + i;
        if (k < order.size()) pads[i] = {order[k], ui.hand ? hand : 0};
    }
    return pads;
}

ImU32 tint(const glm::vec3& c, float light, float alpha = 1) {
    return ImGui::ColorConvertFloat4ToU32({c.r * light, c.g * light, c.b * light, alpha});
}

// Eight rows of steps. Drag to paint, right-click for a loud step.
void drawGrid(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    LabSettings lab = engine.lab();
    bool changed = false;
    const float s = ui.scale;
    const auto& pillars = engine.temple().pillars();
    changed |= ImGui::Checkbox("Steps on", &lab.grid);
    ImGui::SameLine();
    int used = 0;
    for (const auto& r : lab.rows) used += r.pillar >= 0;
    ImGui::BeginDisabled(used == kGridRows);
    if (ImGui::Button("Add selected pillar")) {
        for (auto& r : lab.rows)
            if (r.pillar < 0) { r = {}; r.pillar = engine.selectedPillarIndex(); break; }
        lab.grid = changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Stack its blocks")) {
        // One row per block, struck one after the other from the floor up
        rememberSetup(engine, ui);
        const int pillar = engine.selectedPillarIndex();
        const int blocks = std::min(kGridRows, pillars[pillar].tierCount);
        lab.rows = {};
        for (int i = 0; i < blocks; ++i) {
            auto& r = lab.rows[blocks - 1 - i];
            r.pillar = pillar;
            r.touch = i + 1;
            for (int step = i; step < r.length; step += 8) r.level[step] = i % 2 ? .6f : .85f;
        }
        lab.grid = lab.playing = changed = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Fills the rows with the blocks of the selected pillar, floor at the bottom");
    ImGui::SameLine();
    if (ImGui::Button("New rhythm")) {
        rememberSetup(engine, ui);
        for (uint32_t seed = ImGui::GetFrameCount(), tries = 0; tries < 20; ++seed, ++tries) {
            const auto idea = surprisePatch(engine.temple(), seed);
            if (!idea.contains("grid")) continue;
            applyPatch(engine, {{"grid", idea["grid"]}, {"play", true}});
            return;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear steps") && used) { rememberSetup(engine, ui); lab.rows = {}; changed = true; }
    if (!used) {
        ImGui::TextDisabled("Click a pillar in the hall, then Add selected pillar. Or press New rhythm.");
        if (changed) engine.setLab(lab);
        return;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) ui.paintRow = -1;
    // Rows shrink a little so that all eight fit.
    const float label = 118 * s;
    const float cell = std::clamp(ImGui::GetContentRegionAvail().y / used - 3 * s, 15 * s, 23 * s);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * s, 3 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6 * s, 0));
    ImGui::BeginChild("rows", {0, 0}, 0, ImGuiWindowFlags_HorizontalScrollbar);
    for (int r = 0; r < kGridRows; ++r) {
        auto& row = lab.rows[r];
        if (row.pillar < 0 || row.pillar >= static_cast<int>(pillars.size())) continue;
        const auto& p = pillars[row.pillar];
        const int tier = row.touch > 0 && row.touch <= p.tierCount ? row.touch - 1 : -1;
        const auto color = pitchColor(engine.tierHz(p, tier), engine.tuning().saHz());
        const auto text = pitchTextColor(engine.tierHz(p, tier), engine.tuning().saHz());
        ImGui::PushID(r);
        char name[48];
        std::snprintf(name, sizeof(name), "%s  %s", pillarNote(engine, p, tier).c_str(), shortInstrument(p.instrument));
        ImGui::PushStyleColor(ImGuiCol_Text, row.mute ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled) : ImVec4(text.r, text.g, text.b, 1));
        if (ImGui::Button(name, {label, cell})) {
            engine.setSelectedPillarIndex(row.pillar);
            engine.strikePillarByIndex(row.pillar, .75f, 0, row.touch);
        }
        ImGui::PopStyleColor();
        if (ImGui::BeginPopupContextItem("row")) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * s, 7 * s));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9 * s, 5 * s));
            ImGui::Text("Pillar #%d", p.id);
            changed |= ImGui::Checkbox("Mute", &row.mute);
            ImGui::SetNextItemWidth(150 * s);
            changed |= ImGui::SliderInt("Steps", &row.length, 1, kMaxGridSteps);
            ImGui::SetNextItemWidth(150 * s);
            changed |= ImGui::SliderFloat("Luck", &row.chance, 0, 1, "%.2f");
            ImGui::SetNextItemWidth(150 * s);
            if (ImGui::BeginCombo("Strike", touchName(row.touch).c_str())) {
                for (size_t k = 1; k < kHands.size(); ++k)
                    if (ImGui::Selectable(kHands[k].name, row.touch == kHands[k].touch)) { row.touch = kHands[k].touch; changed = true; }
                for (int k = 1; k <= p.tierCount; ++k)
                    if (ImGui::Selectable((touchName(k) + "   " + pillarNote(engine, p, k - 1)).c_str(), row.touch == k)) { row.touch = k; changed = true; }
                ImGui::EndCombo();
            }
            if (ImGui::Selectable("Use the selected pillar")) {
                row.pillar = engine.selectedPillarIndex();
                row.touch = std::min(row.touch, pillars[row.pillar].tierCount);
                changed = true;
            }
            if (ImGui::Selectable("Remove row")) { row = {}; changed = true; }
            ImGui::PopStyleVar(2);
            ImGui::EndPopup();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Right-click for mute, length, luck and the block it strikes");
        const int playing = telemetry.lab.gridStep >= 0 && lab.grid && row.length > 0
            ? static_cast<int>(telemetry.lab.gridStep % row.length) : -1;
        for (int i = 0; i < std::max(1, row.length) && row.pillar >= 0; ++i) {
            ImGui::SameLine(0, i == 0 ? 8 * s : i % 4 ? 2 * s : 6 * s);
            ImGui::PushID(i);
            ImGui::InvisibleButton("step", {cell, cell}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
            const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
            float& level = row.level[i];
            if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ui.paintRow = r;
                ui.paintLevel = level > 0 ? 0.f : .68f;
            }
            if (over && ui.paintRow == r && level != ui.paintLevel) { level = ui.paintLevel; lab.grid = changed = true; }
            if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                level = level > .8f ? .36f : .95f; // Loud, then soft
                lab.grid = changed = true;
            }
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            auto* draw = ImGui::GetWindowDrawList();
            const bool now = i == playing;
            draw->AddRectFilled(a, b, over ? IM_COL32(84, 66, 52, 255) : i % 4 ? IM_COL32(42, 35, 31, 255) : IM_COL32(56, 46, 39, 255), 4 * s);
            if (level > 0) {
                const float inset = cell * (.30f - .24f * level);
                draw->AddRectFilled({a.x + inset, a.y + inset}, {b.x - inset, b.y - inset},
                                    tint(color, now ? 1.f : .52f + .36f * level, row.mute ? .3f : 1.f), 3 * s);
            }
            if (now) draw->AddRect(a, b, IM_COL32(255, 232, 186, 235), 4 * s, 0, 1.6f * s);
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    if (changed) engine.setLab(lab);
}

void drawLoop(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    const float s = ui.scale;
    LabSettings lab = engine.lab();
    const auto& view = telemetry.lab;
    const bool recording = view.loop == LoopState::Recording, waiting = view.loop == LoopState::Waiting;
    ImGui::PushStyleColor(ImGuiCol_Button, recording ? ImVec4(.72f, .16f, .12f, 1) : waiting ? ImVec4(.55f, .30f, .12f, 1)
                                                                                    : ImGui::GetStyleColorVec4(ImGuiCol_Button));
    if (ImGui::Button(recording || waiting ? "Finish layer   (L)" : view.loopNotes ? "Add a layer   (L)" : "Record a loop   (L)"))
        engine.toggleLoopRecord();
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::BeginDisabled(!view.loopNotes);
    if (ImGui::Button("Undo layer   (Backspace)")) engine.undoLoopLayer();
    ImGui::SameLine();
    if (ImGui::Button("Clear loop")) { rememberSetup(engine, ui); engine.clearLoop(); }
    ImGui::EndDisabled();
    ImGui::SameLine();
    bool changed = ImGui::Checkbox("Mute", &lab.loopMute);
    ImGui::SetNextItemWidth(110 * s);
    if (ImGui::BeginCombo("Length", lab.loopBars == 1 ? "1 bar" : (std::to_string(lab.loopBars) + " bars").c_str())) {
        for (int bars : {1, 2, 4, 8, 16})
            if (ImGui::Selectable(bars == 1 ? "1 bar" : (std::to_string(bars) + " bars").c_str(), bars == lab.loopBars)) {
                lab.loopBars = bars;
                changed = true;
            }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    static constexpr const char* kSnaps[] = {"As played", "1 per beat", "2 per beat", "3 per beat", "4 per beat"};
    ImGui::SetNextItemWidth(130 * s);
    if (ImGui::BeginCombo("Tidy up", kSnaps[std::clamp(lab.loopSnap, 0, 4)])) {
        for (int i = 0; i < 5; ++i)
            if (ImGui::Selectable(kSnaps[i], i == lab.loopSnap)) { lab.loopSnap = i; changed = true; }
        ImGui::EndCombo();
    }
    if (changed) engine.setLab(lab);

    // The loop as a strip: time to the right, pitch upward
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size{ImGui::GetContentRegionAvail().x, std::max(40 * s, ImGui::GetContentRegionAvail().y - 26 * s)};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + size.x, at.y + size.y}, IM_COL32(24, 19, 17, 255), 6 * s);
    const float beats = lab.loopBars * 4.f;
    for (int b = 1; b < static_cast<int>(beats); ++b) {
        const float x = at.x + size.x * b / beats;
        draw->AddLine({x, at.y}, {x, at.y + size.y}, IM_COL32(120, 92, 62, b % 4 ? 60 : 150));
    }
    const auto& pillars = engine.temple().pillars();
    float low = 1e9f, high = 0;
    for (const auto& p : pillars) { low = std::min(low, engine.pillarHz(p)); high = std::max(high, engine.pillarHz(p)); }
    const float span = std::max(.01f, std::log2(high / low));
    for (const auto& n : engine.loop()) {
        if (n.beat >= beats || n.pillar < 0 || n.pillar >= static_cast<int>(pillars.size())) continue;
        const auto& p = pillars[n.pillar];
        const float hz = engine.tierHz(p, n.touch > 0 && n.touch <= p.tierCount ? n.touch - 1 : -1);
        const float x = at.x + size.x * n.beat / beats;
        const float y = at.y + 7 * s + (size.y - 14 * s) * std::clamp(1 - std::log2(hz / low) / span, 0.f, 1.f);
        draw->AddCircleFilled({x + 4 * s, y}, (2.f + 3.6f * n.velocity) * s, tint(pitchColor(hz, engine.tuning().saHz()), lab.loopMute ? .4f : 1.f));
    }
    if (view.running) {
        const float x = at.x + size.x * std::fmod(view.loopBeat, beats) / beats;
        draw->AddLine({x, at.y}, {x, at.y + size.y}, recording ? IM_COL32(255, 96, 72, 255) : IM_COL32(255, 226, 170, 255), 2 * s);
    }
    ImGui::Dummy(size);
    if (waiting) ImGui::TextColored({1, .78f, .45f, 1}, "Ready. The loop starts with your first note.");
    else if (recording) ImGui::TextColored({1, .5f, .4f, 1}, "Recording. Play the pads or click pillars.");
    else if (view.loopNotes) ImGui::TextDisabled("%d notes in %d layers", view.loopNotes, std::max(1, view.loopLayers));
    else ImGui::TextDisabled("Press L, then play. What you play comes around again.");
}
}

void loadExample(AudioEngine& engine, UiState& ui, bool play, bool playAlong) {
    try {
        std::ifstream input(engine.dataDir() / "river-of-steps.json");
        if (!input) throw std::runtime_error("Missing data/river-of-steps.json");
        auto score = Score::parse(nlohmann::json::parse(input), engine.temple(), AudioEngine::kDefaultSampleRate);
        ui.scoreDuration = score.durationSec;
        ui.playAlong = playAlong;
        ui.fluteCues.clear();
        // Omit only playable flute notes. Keep the assigned instruments on
        // their keys, including when the user edits the example's voicing.
        auto isFlute = [&](const Score::Hit& hit) {
            int id = engine.temple().pillars().at(hit.index).id;
            return std::find(std::begin(ids), std::end(ids), id) != std::end(ids) &&
                   std::find(score.instruments.begin(), score.instruments.end(),
                             std::pair{id, InstrumentType::BansuriFlute}) != score.instruments.end();
        };
        for (const auto& hit : score.hits) {
            if (isFlute(hit)) {
                int id = engine.temple().pillars().at(hit.index).id;
                ui.fluteCues.push_back({float(hit.frame) / AudioEngine::kDefaultSampleRate, id});
            }
        }
        if (playAlong) std::erase_if(score.hits, isFlute);
        engine.loadScore(std::move(score), play);
        ui.synthVocalOn = false;
        ui.patchName = "River of Steps";
        ui.statusBanner = "River of Steps is loaded. Try D, F, G, H, then answer with W, E, R.";
    } catch (const std::exception& e) {
        ui.takeStatus = e.what();
    }
}

void saveTake(AudioEngine& engine, UiState& ui) {
    auto audio = engine.recorder().finish();
    if (audio.empty()) {
        ui.takeStatus = "Empty take. Check playback device.";
        return;
    }
    try {
        using namespace std::chrono;
        auto timestamp = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
        auto path = std::filesystem::path("renders") / ("take-" + std::to_string(timestamp) + ".wav");
        if (!writeStereoWav16(path, audio)) throw std::runtime_error("Check renders folder permissions");
        ui.takeStatus = "Saved " + path.generic_string();
        std::cout << ui.takeStatus << "\n";
    } catch (const std::exception& e) {
        ui.takeStatus = std::string("Save failed. ") + e.what();
        std::cerr << ui.takeStatus << "\n";
    }
}

void drawStage(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui, bool visible) {
    const auto& io = ImGui::GetIO();
    const float s = ui.scale;
    const bool belur = engine.temple().presetId() == TemplePresetId::Belur42;
    if (!belur && ui.padOrder == PadOrder::Song) ui.padOrder = PadOrder::Pitch;
    auto& recorder = engine.recorder();
    const bool keys = !io.WantTextInput && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper;
    auto pressed = [&](ImGuiKey key) { return keys && ImGui::IsKeyPressed(key, false); };

    if (pressed(ImGuiKey_Space)) stopEverything(engine, ui);
    if (pressed(ImGuiKey_Enter) || pressed(ImGuiKey_KeypadEnter)) {
        LabSettings lab = engine.lab();
        lab.playing = !lab.playing;
        engine.setLab(lab);
    }
    if (pressed(ImGuiKey_L)) { engine.toggleLoopRecord(); ui.stageTab = 2; }
    if (pressed(ImGuiKey_Backspace) && telemetry.lab.loopNotes) engine.undoLoopLayer();

    int banks = 1;
    const auto pads = padStones(engine, ui, banks);
    auto play = [&](int pad, float velocity) {
        if (pads[pad].pillar < 0) return;
        engine.setSelectedPillarIndex(pads[pad].pillar);
        engine.playPillar(pads[pad].pillar, velocity, pads[pad].touch);
        ui.padFlash[pad] = 1;
    };
    for (int i = 0; i < 16; ++i) {
        ui.padFlash[i] = std::max(0.f, ui.padFlash[i] - io.DeltaTime * 4);
        if (pressed(static_cast<ImGuiKey>(ImGuiKey_A + letters[i] - 'A'))) play(i, io.KeyShift ? .31f : .76f);
    }
    if (!visible) return;

    // Between the side panels when both fit, otherwise across the bottom
    const auto when = ui.relayout ? ImGuiCond_Always : ImGuiCond_Appearing;
    const float left = ui.compact ? 0 : 376 * s, right = ui.compact || !ui.showInspector ? 0 : 310 * s;
    const float room = io.DisplaySize.x - left - right;
    const float width = std::clamp(room - 24 * s, std::min(430 * s, io.DisplaySize.x - 24 * s), 700 * s);
    const float height = 272 * s;
    ImGui::SetNextWindowPos({std::max(12 * s, left + (room - width) / 2), io.DisplaySize.y - height - 12 * s}, when);
    ImGui::SetNextWindowSize({width, height}, when);
    if (!ImGui::Begin("Play the hall")) {
        ImGui::End();
        return;
    }
    if (!ImGui::BeginTabBar("stage")) {
        ImGui::End();
        return;
    }
    auto open = [&](const char* name, int index) {
        return ImGui::BeginTabItem(name, nullptr, ui.stageTab == index ? ImGuiTabItemFlags_SetSelected : 0);
    };
    if (open("Pads", 0)) {
        if (belur) {
            if (ImGui::Button("River of Steps")) { rememberSetup(engine, ui); loadExample(engine, ui, true); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("A finished piece for this hall");
            ImGui::SameLine();
            if (ImGui::Button("Play along")) { rememberSetup(engine, ui); ui.padOrder = PadOrder::Song; loadExample(engine, ui, true, true); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("You play the flute. Press W E R T as the marks reach the bottom.");
            ImGui::SameLine();
            if (ImGui::Button("Its sounds")) { rememberSetup(engine, ui); loadExample(engine, ui, false); }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Loads the instruments of River of Steps without playing it");
            ImGui::SameLine();
        }
        static constexpr const char* kOrders[] = {"Song pads", "Low to high", "By number", "One pillar"};
        ImGui::SetNextItemWidth(118 * s);
        if (ImGui::BeginCombo("##order", kOrders[static_cast<int>(ui.padOrder)])) {
            for (int i = belur ? 0 : 1; i < 4; ++i)
                if (ImGui::Selectable(kOrders[i], static_cast<int>(ui.padOrder) == i)) { ui.padOrder = static_cast<PadOrder>(i); ui.padBank = 0; }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("What the pads play. One pillar puts the blocks of the selected pillar on them, floor first.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(118 * s);
        if (ImGui::BeginCombo("##hand", kHands[ui.hand].name)) {
            for (size_t i = 0; i < kHands.size(); ++i)
                if (ImGui::Selectable(kHands[i].name, ui.hand == static_cast<int>(i))) ui.hand = static_cast<int>(i);
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("How you strike. Where I point: click low or high on a pillar, or hold and slide along it.");
        if (banks > 1) {
            ImGui::SameLine();
            if (ImGui::ArrowButton("back", ImGuiDir_Left)) ui.padBank = (ui.padBank + banks - 1) % banks;
            ImGui::SameLine();
            ImGui::Text("%d / %d", ui.padBank + 1, banks);
            ImGui::SameLine();
            if (ImGui::ArrowButton("next", ImGuiDir_Right)) ui.padBank = (ui.padBank + 1) % banks;
        }
        ImGui::SameLine();
        if (recorder.recording()) {
            ImGui::PushStyleColor(ImGuiCol_Button, {.72f, .16f, .12f, 1});
            if (ImGui::Button("Save take")) saveTake(engine, ui);
            ImGui::PopStyleColor();
        } else if (ImGui::Button("Record take")) {
            if (engine.isRealtimeRunning()) {
                ui.takeStatus.clear();
                recorder.start(AudioEngine::kDefaultSampleRate);
            } else ui.takeStatus = "Recording needs a playback device.";
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Records what you hear to a WAV file, up to 3 minutes.");

        auto cue = std::lower_bound(ui.fluteCues.begin(), ui.fluteCues.end(), telemetry.scoreSeconds - .1f,
                                    [](const UiState::Cue& hit, float time) { return hit.seconds < time; });
        const bool guide = belur && ui.padOrder == PadOrder::Song && telemetry.scorePlaying && cue != ui.fluteCues.end();
        const float gap = 5 * s;
        const float padWidth = std::max(32.f, (ImGui::GetContentRegionAvail().x - 7 * gap) / 8);
        const float padHeight = std::max(40 * s, (ImGui::GetContentRegionAvail().y - gap - 2.2f * ImGui::GetTextLineHeightWithSpacing()) / 2);
        const float sa = engine.tuning().saHz();
        for (int i = 0; i < 16; ++i) {
            if (i % 8) ImGui::SameLine(0, gap);
            const int idx = pads[i].pillar, touch = pads[i].touch;
            if (idx < 0) {
                ImGui::Dummy({padWidth, padHeight});
                continue;
            }
            const auto& p = engine.temple().pillars()[idx];
            const int tier = touch > 0 ? touch - 1 : -1;
            float ring = idx < static_cast<int>(telemetry.pillarEnvelopes.size())
                ? std::min(1.f, telemetry.pillarEnvelopes[idx] * 5) : 0;
            if (ui.padOrder == PadOrder::Blocks) {
                ring = 0;
                for (const auto& t : telemetry.ringingTiers)
                    if (t.pillar == idx && t.tier == tier) ring = std::min(1.f, t.level * 5);
            }
            const auto color = pitchColor(engine.tierHz(p, tier), sa);
            ImGui::PushID(i);
            ImGui::InvisibleButton("pad", {padWidth, padHeight});
            if (ImGui::IsItemActivated()) {
                // Lower on the pad is louder, as on a real drum pad.
                const float y = (io.MousePos.y - ImGui::GetItemRectMin().y) / padHeight;
                play(i, io.KeyShift ? .31f : std::clamp(.40f + .55f * y, .4f, .95f));
            }
            const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            auto* draw = ImGui::GetWindowDrawList();
            const float light = .20f + .10f * ImGui::IsItemHovered() + .34f * ring + .30f * ui.padFlash[i];
            draw->AddRectFilled(a, b, tint(color, light), 6 * s);
            draw->AddRect(a, b, tint(color, .5f + .5f * ring), 6 * s, 0, 1.2f * s);
            const char letter[] = {letters[i], 0};
            draw->AddText({a.x + 7 * s, a.y + 4 * s}, IM_COL32(255, 250, 240, 255), letter);
            const std::string note = pillarNote(engine, p, tier);
            const auto size = ImGui::CalcTextSize(note.c_str());
            draw->AddText({b.x - size.x - 7 * s, a.y + 4 * s}, IM_COL32(255, 240, 214, 235), note.c_str());
            static constexpr const char* kRuns[] = {"Whole", "Up", "Down", "Up, down", "All"};
            const std::string voice = ui.padOrder != PadOrder::Blocks ? shortInstrument(p.instrument)
                                    : touch > 0 ? "Block " + std::to_string(touch) : kRuns[-touch];
            if (ImGui::CalcTextSize(voice.c_str()).x < padWidth - 10 * s)
                draw->AddText({a.x + 7 * s, b.y - size.y - 4 * s}, IM_COL32(236, 218, 190, 170), voice.c_str());
            // The line reaches the bottom on the written onset. The frame stays lit for
            // 100 ms so the beat shows even at low frame rates.
            if (guide && p.instrument == InstrumentType::BansuriFlute) {
                for (auto it = cue; it != ui.fluteCues.end() && it->seconds < telemetry.scoreSeconds + .8f; ++it) {
                    if (it->id != p.id) continue;
                    const float ahead = std::max(0.0f, it->seconds - telemetry.scoreSeconds);
                    const float y = b.y - 2 - (b.y - a.y - 4) * ahead / .8f;
                    draw->AddLine({a.x + 3, y}, {b.x - 3, y}, IM_COL32(220, 255, 255, 235), 3 * s);
                    if (ahead < .07f) draw->AddRect(a, b, IM_COL32(255, 226, 150, 255), 6 * s, 0, 3 * s);
                }
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("Pillar #%d, %s, %.1f Hz", p.id, instrumentDisplayName(p.instrument), engine.tierHz(p, tier));
            ImGui::PopID();
        }
        if (recorder.recording()) {
            ImGui::TextColored({1, .5f, .35f, 1}, "Recording  %u of 180 s%s", unsigned(recorder.frames() / AudioEngine::kDefaultSampleRate),
                               engine.isMicActive() ? ", with your microphone" : "");
        } else if (guide) {
            std::string upcoming;
            for (auto it = cue; it != ui.fluteCues.end() && upcoming.size() < 12; ++it) {
                upcoming += letters[std::find(ids, ids + 16, it->id) - ids];
                upcoming += ' ';
            }
            ImGui::Text("%d of %d s    %s %s   next in %.1f s", int(telemetry.scoreSeconds), int(ui.scoreDuration),
                        ui.playAlong ? "Your turn:" : "Flute:", upcoming.c_str(), std::max(0.f, cue->seconds - telemetry.scoreSeconds));
        } else if (!ui.takeStatus.empty()) {
            ImGui::TextWrapped("%s", ui.takeStatus.c_str());
        } else {
            ImGui::TextDisabled("Keys play the pads. Shift is soft. L records a loop, Space stops all.");
        }
        ImGui::EndTabItem();
    }
    if (open("Steps", 1)) {
        drawGrid(engine, telemetry, ui);
        ImGui::EndTabItem();
    }
    if (open("Loop", 2)) {
        drawLoop(engine, telemetry, ui);
        ImGui::EndTabItem();
    }
    ui.stageTab = -1;
    ImGui::EndTabBar();
    ImGui::End();
}

} // namespace temple
