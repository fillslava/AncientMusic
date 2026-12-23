#include "app/UiPanels.h"
#include "dsp/WavWriter.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace temple {

namespace {
float labelSpace(const char* label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().ItemInnerSpacing.x;
}

template<int N>
bool fittedCombo(const char* label, int* selected, const char* const (&items)[N]) {
    ImGui::SetNextItemWidth(-labelSpace(label));
    return ImGui::Combo(label, selected, items, N);
}
}

void drawTempleUiPanels(AudioEngine& engine,
                        TempleRenderer& renderer,
                        CameraState& camera,
                        const TelemetrySnapshot& telemetry,
                        UiState& ui) {
    // 1. Left Control Dock: Temple, 432 Hz Tuning, Instruments, Live Mic Singing
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(375, 760), ImGuiCond_FirstUseEver);
    ImGui::Begin("Ancient Temple 3D Synth");
    // Negative widths reserve space on the right, accounting for the scrollbar.
    constexpr const char* toleranceLabel = "Resonance Window (cents)";
    ImGui::PushItemWidth(-labelSpace(toleranceLabel));

    // --- Temple Preset & Listener Position ---
    if (ImGui::CollapsingHeader("1. Temple & 3D Listener", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* presets[5] = {
            "Belur Chennakeshava (42 Pillars)",
            "Halebidu Hoysaleswara (Twin Hall)",
            "El Castillo, Chichen Itza (Bragg Chirp)",
            "Stonehenge (30m Sarsen Ring)",
            "Suleymaniye Mosque (Helmholtz Dome)"
        };
        if (fittedCombo("Temple", &ui.currentPresetIdx, presets)) {
            auto pid = static_cast<TemplePresetId>(ui.currentPresetIdx);
            if (engine.loadTemplePreset(pid)) {
                renderer.rebuildForTemple(engine.temple());
                ui.statusBanner = std::string("Loaded ") + templeDisplayName(pid);
            }
        }

        ListenerPose lp = telemetry.listener;
        bool moved = false;
        moved |= ImGui::SliderFloat("Listener X (m)", &lp.pos.x, -15.0f, 15.0f, "%.2f");
        moved |= ImGui::SliderFloat("Listener Z (m)", &lp.pos.z, -15.0f, 15.0f, "%.2f");
        moved |= ImGui::SliderFloat("Height Y (m)", &lp.pos.y, 0.5f, 4.2f, "%.2f");
        float yawDeg = lp.yawRad * 57.29578f;
        if (ImGui::SliderFloat("Facing Yaw (deg)", &yawDeg, -180.0f, 180.0f, "%.0f")) {
            lp.yawRad = yawDeg * 0.01745329f;
            moved = true;
        }
        if (moved) engine.setListenerPose(lp);

        if (ImGui::Button("Center of 4 Pillars")) {
            engine.resetListenerToCenter4Pillars();
            camera.target = glm::vec3(0.0f, 1.8f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Top Map")) {
            camera.target = glm::vec3(0.0f, 0.0f, 0.0f);
            camera.distance = 24.0f;
            camera.pitch = 1.48f;
        }
        ImGui::SameLine();
        if (ImGui::Button("East Door")) {
            camera.target = glm::vec3(0.0f, 2.0f, 0.0f);
            camera.distance = 17.0f;
            camera.yaw = 0.0f;
            camera.pitch = 0.25f;
        }
    }

    // --- 432 Hz vs 440 Hz Tuning Lab ---
    if (ImGui::CollapsingHeader("2. 432 Hz Tuning Lab & Swaras", ImGuiTreeNodeFlags_DefaultOpen)) {
        float refA4 = engine.referenceA4Hz();
        if (ImGui::Button("A4 = 440 Hz (Standard)")) {
            engine.setReferenceA4Hz(440.0f);
            refA4 = 440.0f;
        }
        ImGui::SameLine();
        if (ImGui::Button("A4 = 432 Hz (Verdi)")) {
            engine.setReferenceA4Hz(432.0f);
            refA4 = 432.0f;
        }
        if (ImGui::SliderFloat("Reference A4 (Hz)", &refA4, 392.0f, 466.0f, "%.2f Hz")) {
            engine.setReferenceA4Hz(refA4);
        }
        float shiftCents = engine.tuning().referenceShiftCents();
        float saHz = engine.tuning().saHz();
        ImGui::PushTextWrapPos();
        ImGui::Text("Sa (A2) %.2f Hz | %+.2f cents vs 440 Hz", saHz, shiftCents);
        if (engine.temple().presetId() == TemplePresetId::Belur42) {
            float meanHz = engine.tuning().scaleFreq(123.3f);
            ImGui::TextDisabled("Mean %.2f Hz | No Pa (E) or komal dha (F)", meanHz);
        }
        ImGui::PopTextWrapPos();
    }

    // --- Swappable Pillar Instruments & Sequencer ---
    if (ImGui::CollapsingHeader("3. Pillar Instruments & Sequencer", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* instNames[6] = {
            "Modal Bell / Soapstone",
            "Bansuri Flute (+2 Oct)",
            "42-Pipe Temple Organ",
            "Rubbed 64-Groove Stone",
            "Profile Wavetable",
            "Breath Drone (10.5s LFO)"
        };
        if (fittedCombo("Instrument (all)", &ui.globalInstrumentIdx, instNames)) {
            engine.setGlobalInstrument(static_cast<InstrumentType>(ui.globalInstrumentIdx));
        }

        VoiceParams vp = engine.voiceParams();
        bool vpChanged = false;
        vpChanged |= ImGui::SliderFloat("Bronze <-> Soapstone", &vp.stoneMorph, 0.0f, 1.0f, "%.2f");
        vpChanged |= ImGui::SliderInt("Flute Octave Shift", &vp.fluteOctaveShift, 0, 3);
        vpChanged |= ImGui::SliderFloat("Decay Scale", &vp.decayScale, 0.3f, 2.5f, "%.2fx");
        if (vpChanged) engine.setVoiceParams(vp);

        AcousticsParams ap = engine.acousticsParams();
        bool apChanged = false;
        apChanged |= ImGui::SliderFloat("Temple Reverb Wet", &ap.reverbWet, 0.0f, 1.0f, "%.2f");
        apChanged |= ImGui::SliderFloat("Stone RT60 Scale", &ap.rt60Scale, 0.3f, 3.0f, "%.2fx");
        apChanged |= ImGui::Checkbox("El Castillo 91-Step Bragg Chirp", &ap.enableBraggChirp);
        apChanged |= ImGui::Checkbox("Suleymaniye Helmholtz Jars", &ap.enableHelmholtz);
        if (apChanged) engine.setAcousticsParams(ap);

        ImGui::Separator();
        const char* seqNames[6] = {
            "Manual (Click Pillars)",
            "Outward Stagger (Center -> Walls)",
            "4-Voice Round",
            "Pilgrim Walk (Clockwise)",
            "Gamelan Layers",
            "All Pillars Together"
        };
        if (fittedCombo("Pattern", &ui.sequenceModeIdx, seqNames)) {
            engine.setSequenceMode(static_cast<SequenceMode>(ui.sequenceModeIdx), ui.staggerSec);
        }
        if (ImGui::SliderFloat("Stagger Interval (s)", &ui.staggerSec, 0.0f, 0.5f, "%.2f s")) {
            engine.setSequenceMode(static_cast<SequenceMode>(ui.sequenceModeIdx), ui.staggerSec);
        }

        if (ImGui::Button(engine.sequencerRunning() ? "Stop Pattern" : "Play Pattern")) {
            if (engine.sequencerRunning()) engine.stopSequencer();
            else {
                if (ui.sequenceModeIdx == 0) {
                    ui.sequenceModeIdx = 1;
                    engine.setSequenceMode(SequenceMode::OutwardStagger, ui.staggerSec);
                }
                engine.startSequencer();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Strike All")) engine.strikeAllPillars(0.70f);
        ImGui::SameLine();
        if (ImGui::Button("Silence")) engine.silenceAll();
    }

    // --- Live Microphone Singing & Sympathetic Resonance ---
    if (ImGui::CollapsingHeader("4. Live Mic & Sympathetic Resonance", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool micOn = engine.isMicActive();
        if (ImGui::Checkbox("Enable Live Microphone Input (WASAPI)", &micOn)) {
            engine.setMicEnabled(micOn);
        }
        if (ImGui::SliderFloat("Mic Gain", &ui.micGain, 0.1f, 5.0f, "%.2f")) {
            engine.setMicGain(ui.micGain);
        }
        if (ImGui::SliderFloat(toleranceLabel, &ui.micToleranceCents, 10.0f, 60.0f, "±%.0f c")) {
            engine.setMicToleranceCents(ui.micToleranceCents);
        }
        if (ImGui::SliderFloat("Voice Temple Reverb Mix", &ui.micVoiceWet, 0.0f, 1.0f, "%.2f")) {
            engine.setMicVoiceWetMix(ui.micVoiceWet);
        }

        bool synthChanged = false;
        synthChanged |= ImGui::Checkbox("Synthetic AUM Chant", &ui.synthVocalOn);
        ImGui::SameLine();
        synthChanged |= ImGui::Checkbox("Sweep 70-230 Hz", &ui.synthVocalSweep);
        synthChanged |= ImGui::SliderFloat("AUM Chant Hz", &ui.synthVocalHz, 65.0f, 350.0f, "%.2f Hz");
        if (synthChanged) {
            engine.setSyntheticVocal(ui.synthVocalOn, ui.synthVocalHz, ui.synthVocalSweep);
        }

        auto noteInfo = engine.tuning().analyzeFrequency(telemetry.detectedMicHz);
        ImGui::PushTextWrapPos();
        if (telemetry.micVoiced) {
            ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.68f, 1.0f),
                               "Voice: %.1f Hz (%s %+.0fc | Swara: %s)",
                               telemetry.detectedMicHz, noteInfo.noteName.c_str(),
                               noteInfo.centsOffset, noteInfo.swaraName.c_str());
        } else {
            ImGui::TextDisabled("Voice: silent (sing or enable AUM test chant)");
        }
        ImGui::Text("Sympathetically Excited Pillars: %zu", telemetry.sympatheticallyExcitedPillars.size());
        ImGui::PopTextWrapPos();
    }

    ImGui::PopItemWidth();
    ImGui::Separator();
    ImGui::TextWrapped("%s", ui.statusBanner.c_str());
    ImGui::End();

    // 2. Right Panel: Vertical Sound-Wave Inspector (Signal Strength in Time Dimension)
    ImGui::SetNextWindowPos(ImVec2(900, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(365, 580), ImGuiCond_FirstUseEver);
    ImGui::Begin("Vertical Sound Wave & Telemetry");

    const auto& pillars = engine.temple().pillars();
    int sel = std::clamp(engine.selectedPillarIndex(), 0, std::max(0, static_cast<int>(pillars.size()) - 1));
    if (!pillars.empty()) {
        const auto& p = pillars[sel];
        float curHz = (sel < static_cast<int>(telemetry.pillarFreqsHz.size()))
                          ? telemetry.pillarFreqsHz[sel]
                          : engine.tuning().scaleFreq(p.baseHzAt440);
        auto nInfo = engine.tuning().analyzeFrequency(curHz);

        ImGui::PushTextWrapPos();
        ImGui::Text("Selected Pillar #%d (%s)", p.id, p.shape.c_str());
        ImGui::Text("Ring %d (%s) | Fold: %d", p.ring, p.ringName.c_str(), p.symmetryFold);
        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.42f, 1.0f),
                           "%.2f Hz | %s (%+.0fc) | Swara: %s",
                           curHz, nInfo.noteName.c_str(), nInfo.centsOffset, nInfo.swaraName.c_str());
        ImGui::PopTextWrapPos();

        if (ImGui::Button("Strike Selected Pillar")) {
            engine.strikePillarByIndex(sel, 0.90f);
        }
        int pInst = static_cast<int>(p.instrument);
        const char* shortInst[6] = {"Bell", "Flute", "Organ", "Rubbed", "Wavetable", "Drone"};
        constexpr const char* voiceLabel = "Voice##one";
        const float minCombo = ImGui::CalcTextSize("Wavetable").x + ImGui::GetFrameHeight()
                             + 2.0f * ImGui::GetStyle().FramePadding.x;
        const float afterButton = ImGui::GetContentRegionAvail().x - ImGui::GetItemRectSize().x
                                - ImGui::GetStyle().ItemSpacing.x;
        if (afterButton >= minCombo + labelSpace(voiceLabel)) {
            ImGui::SameLine();
        }
        if (fittedCombo(voiceLabel, &pInst, shortInst)) {
            engine.setPillarInstrument(p.id, static_cast<InstrumentType>(pInst));
        }

        // Live 1D Vertical Signal Strength Plot along Pillar Height (Floor -> Ceiling)
        const auto& waveAmp = engine.waveField().waveAmp(sel);
        ImGui::Text("Vertical Sound Wave (Floor -> Ceiling):");
        ImGui::PlotLines("##vWave", waveAmp.data(), kVerticalTiers, 0, nullptr, -1.2f, 1.2f, ImVec2(-1, 95));

        // 2D Time x Height Vertical Sound-Wave Heatmap (Time Dimension!)
        ImGui::TextWrapped("Wave History (Time -> | Height ^)");
        ImVec2 canvasPos = ImGui::GetCursorScreenPos();
        ImVec2 canvasSize(ImGui::GetContentRegionAvail().x, 150.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                          IM_COL32(14, 14, 20, 255));

        const int stepX = 2;
        const int stepY = 2;
        const float cellW = canvasSize.x / static_cast<float>(kWaveHistoryFrames / stepX);
        const float cellH = canvasSize.y / static_cast<float>(kVerticalTiers / stepY);
        for (int t = 0; t < kWaveHistoryFrames; t += stepX) {
            for (int y = 0; y < kVerticalTiers; y += stepY) {
                float v = engine.waveField().historySample(y, t);
                float a = std::clamp(std::abs(v) * 1.8f, 0.0f, 1.0f);
                if (a < 0.03f) continue;
                ImU32 col = (v >= 0.0f)
                    ? IM_COL32(static_cast<int>(255 * a), static_cast<int>(195 * a), static_cast<int>(65 * a), 255)
                    : IM_COL32(static_cast<int>(45 * a),  static_cast<int>(190 * a), static_cast<int>(245 * a), 255);
                float x0 = canvasPos.x + static_cast<float>(t / stepX) * cellW;
                float y0 = canvasPos.y + canvasSize.y - static_cast<float>(y / stepY + 1) * cellH;
                dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + cellW + 0.5f, y0 + cellH + 0.5f), col);
            }
        }
        dl->AddRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
                    IM_COL32(95, 88, 76, 200));
        ImGui::Dummy(canvasSize);
    }

    ImGui::Separator();
    ImGui::Text("Output Spectrum (FFT):");
    ImGui::PlotHistogram("##spec", telemetry.spectrumBins.data(), 96, 0, nullptr, 0.0f, 0.25f, ImVec2(-1, 70));
    ImGui::TextWrapped("Master Peak L: %.2f | R: %.2f | Wavefronts: %zu",
                telemetry.masterPeakL, telemetry.masterPeakR, telemetry.activeWavefronts.size());

    if (ImGui::Button("Export 4s WAV (renders/export.wav)")) {
        std::vector<float> wav;
        engine.strikePillarByIndex(sel, 0.9f);
        engine.renderOffline(4.0f, wav, false);
        if (writeStereoWav16("renders/export.wav", wav, AudioEngine::kDefaultSampleRate)) {
            ui.statusBanner = "Exported renders/export.wav";
        }
    }
    ImGui::End();
}

} // namespace temple
