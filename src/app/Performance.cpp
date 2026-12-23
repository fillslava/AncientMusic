#include "app/UiPanels.h"
#include "dsp/WavWriter.h"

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
constexpr int ids[] = {40, 11, 25, 9, 5, 17, 36, 7, 3, 42, 41, 39, 35, 15, 30, 32};
constexpr char letters[] = "QWERTYUIASDFGHJK";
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
        ui.statusBanner = "River of Steps loaded. Try D, F, G, H, then answer with W, E, R.";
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

void drawPerformance(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    const auto& io = ImGui::GetIO();
    bool belur = engine.temple().presetId() == TemplePresetId::Belur42;
    auto& recorder = engine.recorder();
    if (recorder.full()) saveTake(engine, ui);
    constexpr float width = 490;
    ImGui::SetNextWindowPos(ImVec2(std::max(0.f, (io.DisplaySize.x - width) / 2 + 5),
                                   std::max(0.f, io.DisplaySize.y - 218)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(width, 206), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(0.96f);
    bool open = ImGui::Begin("Play the hall");
    const bool keys = !io.WantTextInput && !io.KeyCtrl && !io.KeyAlt && !io.KeySuper;
    if ((open && ImGui::Button("Stop")) || (keys && ImGui::IsKeyPressed(ImGuiKey_Space, false))) {
        if (engine.isMicActive()) engine.setMicEnabled(false);
        engine.silenceAll();
        ui.synthVocalOn = false;
    }
    if (open) {
        ImGui::SameLine();
        if (belur) {
            if (ImGui::Button("Play River of Steps")) loadExample(engine, ui, true);
            ImGui::SameLine();
            if (ImGui::Button("Play along")) loadExample(engine, ui, true, true);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("You play the flute. Tap W E R T as the marks reach the bottom.");
            ImGui::SameLine();
            if (ImGui::Button("Load sounds")) loadExample(engine, ui, false);
        } else {
            const int count = static_cast<int>(engine.temple().pillars().size());
            const int banks = (count+15)/16;
            ImGui::BeginDisabled(banks==1);
            if (ImGui::Button("< Prev")) ui.padBank=(ui.padBank+banks-1)%banks;
            ImGui::SameLine();
            if (ImGui::Button("Next >")) ui.padBank=(ui.padBank+1)%banks;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Text("Pads %d-%d of %d",ui.padBank*16+1,std::min(count,(ui.padBank+1)*16),count);
        }
        ImGui::SameLine();
        if (recorder.recording()) {
            if (ImGui::Button("Save take")) saveTake(engine, ui);
        } else if (ImGui::Button("Record take")) {
            if (engine.isRealtimeRunning()) {
                ui.takeStatus.clear();
                recorder.start(AudioEngine::kDefaultSampleRate);
            } else ui.takeStatus = "Recording needs a playback device.";
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Records stereo output for up to 3 minutes, including the mic if enabled.");

    }

    auto cue = std::lower_bound(ui.fluteCues.begin(), ui.fluteCues.end(), telemetry.scoreSeconds - .1f,
                                [](const UiState::Cue& hit, float time) { return hit.seconds < time; });
    const bool guide = belur && telemetry.scorePlaying && cue != ui.fluteCues.end();
    const float gap = 4;
    float padWidth = std::max(32.f, (ImGui::GetContentRegionAvail().x - 7 * gap) / 8);
    for (int i = 0; i < 16; ++i) {
        int id = belur ? ids[i] : ui.padBank*16 + i + 1;
        int idx = engine.temple().findPillarIndexById(id);
        auto key = static_cast<ImGuiKey>(ImGuiKey_A + letters[i] - 'A');
        bool play = keys && ImGui::IsKeyPressed(key, false);
        if (open) {
            if (i % 8) ImGui::SameLine(0, gap);
            if (idx < 0) {
                ImGui::Dummy(ImVec2(padWidth, 51));
                continue;
            }
            const auto& p = engine.temple().pillars()[idx];
            const bool flute = p.instrument == InstrumentType::BansuriFlute;
            const bool glass = p.instrument == InstrumentType::GlassMallet;
            float hz = engine.tuning().scaleFreq(p.baseHzAt440);
            if (flute) hz *= std::exp2(float(engine.voiceParams().fluteOctaveShift));
            if (glass) hz *= 4;
            auto note = engine.tuning().analyzeFrequency(hz);
            char text[32];
            if (belur) std::snprintf(text, sizeof(text), "%c\n%s", letters[i], note.noteName.c_str());
            else std::snprintf(text, sizeof(text), "%c  %s\n#%d", letters[i], note.noteName.c_str(),id);
            float glow = idx < static_cast<int>(telemetry.pillarEnvelopes.size())
                ? std::min(1.0f, telemetry.pillarEnvelopes[idx] * 5) : 0;
            ImVec4 color = glass ? ImVec4(.34f,.23f,.13f,1) : flute ? ImVec4(.08f,.27f,.30f,1)
                                                                 : ImVec4(.19f,.20f,.30f,1);
            color.x += glow * .33f;
            color.y += glow * .23f;
            color.z += glow * .11f;
            ImGui::PushStyleColor(ImGuiCol_Button, color);
            ImGui::PushID(i);
            ImGui::Button(text, ImVec2(padWidth, 51));
            play |= ImGui::IsItemActivated();
            // The line reaches the bottom on the written onset. Leave the key
            // highlighted for 100 ms so the beat is visible even at lower FPS.
            if (guide && flute) {
                auto p0 = ImGui::GetItemRectMin();
                auto p1 = ImGui::GetItemRectMax();
                auto* draw = ImGui::GetWindowDrawList();
                for (auto it = cue; it != ui.fluteCues.end() && it->seconds < telemetry.scoreSeconds + .8f; ++it) {
                    if (it->id != id) continue;
                    float left = std::max(0.0f, it->seconds - telemetry.scoreSeconds);
                    float y = p1.y - 2 - (p1.y - p0.y - 4) * left / .8f;
                    draw->AddLine({p0.x + 3, y}, {p0.x + 16, y}, IM_COL32(220,255,255,255), 3);
                    draw->AddLine({p1.x - 16, y}, {p1.x - 3, y}, IM_COL32(220,255,255,255), 3);
                    if (left < .07f) draw->AddRect(p0, p1, IM_COL32(250,203,100,255), 4, 0, 3);
                }
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("#%d   %s   %.2f Hz", id, instrumentTypeName(p.instrument), hz);
            ImGui::PopID();
            ImGui::PopStyleColor();
        }
        if (play && idx >= 0) {
            engine.setSelectedPillarIndex(idx);
            engine.strikePillarByIndex(idx, io.KeyShift ? 0.31f : 0.76f);
        }
    }
    if (open) {
        if (guide) {
            std::string upcoming;
            for (auto it = cue; it != ui.fluteCues.end() && upcoming.size() < 12; ++it) {
                upcoming += letters[std::find(ids, ids+16, it->id) - ids];
                upcoming += ' ';
            }
            ImGui::Text("%ds / %ds    %s    %s   next in %.1fs", int(telemetry.scoreSeconds), int(ui.scoreDuration),
                        ui.playAlong ? "Your flute" : "Flute", upcoming.c_str(),
                        std::max(0.f, cue->seconds - telemetry.scoreSeconds));
        } else if (belur) ImGui::Text("D F . G H . . .    |    W . . E R . . .     Shift soft   Space stop");
        else {
            const int selected=engine.selectedPillarIndex();
            if (selected>=0 && selected<static_cast<int>(engine.temple().pillars().size())) {
                const auto& p=engine.temple().pillars()[selected];
                ImGui::TextColored({.95f,.78f,.48f,1},"#%d   %s   /   %s",p.id,p.ringName.c_str(),p.shape.c_str());
            }
        }
        if (recorder.recording()) {
            ImGui::TextColored(ImVec4(1,.5f,.35f,1), "REC  %us / 180s    %s",
                unsigned(recorder.frames() / AudioEngine::kDefaultSampleRate),
                engine.isMicActive() ? "Includes live microphone" : "Stereo output");
        } else if (!ui.takeStatus.empty()) {
            ImGui::TextWrapped("%s", ui.takeStatus.c_str());
        } else if (guide) {
            ImGui::TextColored(ImVec4(.58f,.92f,.90f,1), "%s", ui.playAlong
                ? "Tap as the marks reach the bottom of the key."
                : "Play along leaves the flute part for you. Space stops playback.");
        } else if (belur) {
            const auto* mallet = engine.temple().findPillarById(41);
            bool loaded = mallet && mallet->instrument == InstrumentType::GlassMallet;
            ImGui::TextColored(ImVec4(.97f,.78f,.48f,1), "%s", loaded
                ? "Try D on the left, F on the right. Each dot is a rest."
                : "Load sounds for mallets, flute and drones. Each dot is a rest.");
        }
    }
    ImGui::End();
}

} // namespace temple
