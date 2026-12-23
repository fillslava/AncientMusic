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
    if (camera.plan) {
        const auto& hall=engine.temple();
        auto& io=ImGui::GetIO();
        ImGui::SetNextWindowPos({12,12});
        ImGui::Begin("Plan",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoDecoration);
        const bool back=ImGui::Button("M  Back to hall");
        ImGui::SameLine();
        ImGui::Text("%zu playable",hall.pillars().size());
        ImGui::Text("Click to strike   /   Scroll to zoom");
        ImGui::Text("Shift-click to move the listener");
        if(engine.isMicActive()) ImGui::TextColored({1,.58f,.33f,1},"LIVE MIC   Space to mute");
        ImGui::End();
        if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space,false)) {
            if (engine.isMicActive()) engine.setMicEnabled(false);
            engine.silenceAll();
            ui.synthVocalOn=false;
        }
        const auto vp=camera.projMatrix(io.DisplaySize.x/std::max(1.f,io.DisplaySize.y))*camera.viewMatrix();
        auto screen = [&](Vec3 p) {
            auto q=vp*glm::vec4(p.x,p.y,p.z,1);
            return ImVec2((1+q.x/q.w)*.5f*io.DisplaySize.x,(1-q.y/q.w)*.5f*io.DisplaySize.y);
        };
        auto* draw=ImGui::GetBackgroundDrawList();
        const int selected=engine.selectedPillarIndex();
        for (const auto& p : hall.pillars()) {
            ImVec2 center=screen({p.position.x,p.heightM,p.position.z});
            bool active=p.id==selected+1;
            float radius=active ? 6.f : 3.4f;
            draw->AddCircleFilled(center,radius+1.6f,IM_COL32(19,24,24,225));
            draw->AddCircleFilled(center,radius,active ? IM_COL32(255,176,58,255) : IM_COL32(250,229,182,239));
        }
        if (hall.presetId()==TemplePresetId::Halebidu125) {
            auto caption=[&](float x,float z,const char* title) {
                auto pos=screen({x,0,z});
                auto size=ImGui::CalcTextSize(title);
                pos.x-=size.x*.5f;
                pos.y-=size.y*.5f;
                draw->AddRectFilled({pos.x-6,pos.y-4},{pos.x+size.x+6,pos.y+size.y+4},IM_COL32(14,32,34,218),4);
                draw->AddText(pos,IM_COL32(250,240,217,255),title);
            };
            caption(-8,-20,"North hall");
            caption(-8,20,"South hall");
            caption(14,-17.5f,"North Nandi   19");
            caption(14,17.5f,"South Nandi   30");
        }
        auto marker=screen(telemetry.listener.pos);
        draw->AddCircleFilled(marker,6,IM_COL32(13,40,41,230));
        draw->AddCircleFilled(marker,4,IM_COL32(73,245,197,255));
        if (!io.WantCaptureMouse) {
            int idx=renderer.pickPillar(io.MousePos.x,io.MousePos.y,int(io.DisplaySize.x),int(io.DisplaySize.y),hall,camera);
            if (idx>=0) {
                const auto& p=hall.pillars()[idx];
                ImGui::SetTooltip("#%d  %s  /  %s  /  %.1f Hz",p.id,p.ringName.c_str(),p.shape.c_str(),
                                  engine.tuning().scaleFreq(p.baseHzAt440));
            }
        }
        if (engine.recorder().full()) saveTake(engine,ui);
        if (back) { camera.frame(hall.presetId()); camera.walking=true; }
        return;
    }
    if (ui.compact) {
        ImGui::SetNextWindowPos({12,12});
        ImGui::Begin("Listening",nullptr,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoDecoration);
        ImGui::Text("F1  Controls    F2  %s    Home  Center", camera.walking ? "Orbit" : "Walk");
        ImGui::Text("Arrows  Move    Right-drag  %s",camera.walking ? "Turn" : "Orbit");
        if(engine.isMicActive()) ImGui::TextColored({1,.58f,.33f,1},"LIVE MIC   Space to mute");
        ImGui::End();
        drawPerformance(engine,telemetry,ui);
        return;
    }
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
            "Halebidu Twin Hall (125 Pillars)",
            "El Castillo, Chichen Itza (Bragg Chirp)",
            "Stonehenge (30m Sarsen Ring)",
            "Suleymaniye Mosque (Helmholtz Dome)"
        };
        if (fittedCombo("Temple", &ui.currentPresetIdx, presets)) {
            auto pid = static_cast<TemplePresetId>(ui.currentPresetIdx);
            if (engine.loadTemplePreset(pid)) {
                ui.sequenceModeIdx = 0;
                ui.padBank = 0;
                ui.fluteCues.clear();
                ui.playAlong = ui.synthVocalOn = false;
                camera.walking = true;
                camera.frame(pid);
                renderer.rebuildForTemple(engine.temple());
                ui.statusBanner = std::string("Loaded ") + templeDisplayName(pid);
            } else {
                ui.currentPresetIdx = static_cast<int>(engine.temple().presetId());
                ui.statusBanner = "Could not load hall. Check the data folder.";
            }
        }

        if (ImGui::Button(camera.walking ? "F2  Orbit view" : "F2  Walk inside")) camera.walking = !camera.walking;
        ImGui::SameLine();
        if (ImGui::Button("F1  Hide panels")) ui.compact=true;
        ImGui::TextDisabled("Arrows move  /  Right-drag %s",camera.walking ? "turns" : "orbits");
        const auto& room=engine.temple().room();
        ListenerPose lp = telemetry.listener;
        bool moved = false;
        moved |= ImGui::SliderFloat("Listener X (m)", &lp.pos.x, -.5f*room.lengthM, .5f*room.lengthM, "%.2f");
        moved |= ImGui::SliderFloat("Listener Z (m)", &lp.pos.z, -.5f*room.widthM, .5f*room.widthM, "%.2f");
        moved |= ImGui::SliderFloat("Height Y (m)", &lp.pos.y, 0.5f, 4.2f, "%.2f");
        float yawDeg = lp.yawRad * 57.29578f;
        if (ImGui::SliderFloat("Facing Yaw (deg)", &yawDeg, -180.0f, 180.0f, "%.0f")) {
            lp.yawRad = yawDeg * 0.01745329f;
            moved = true;
        }
        if (moved) engine.setListenerPose(lp);

        const auto site=engine.temple().presetId();
        if (ImGui::Button(site==TemplePresetId::Belur42 ? "Center of 4 Pillars" : "Home")) {
            engine.resetListenerToCenter4Pillars();
            camera.frame(site);
            camera.walking=true;
        }
        ImGui::SameLine();
        if (ImGui::Button("M  Top Map")) camera.frame(site,true);
        ImGui::SameLine();
        if (ImGui::Button(site==TemplePresetId::Belur42 ? "East Door" : "Overview")) {
            camera.walking=false;
            camera.frame(site);
            if (site==TemplePresetId::Belur42) {
                camera.distance=17;
                camera.yaw=0;
                camera.pitch=.25f;
            }
        }
        auto visit = [&](const char* name, float x, float z, float yaw, float tilt) {
            if (!ImGui::Button(name)) return;
            engine.setListenerPose({{x,1.6f,z},yaw,0});
            camera.walking=true;
            camera.tilt=tilt;
        };
        if (site==TemplePresetId::Halebidu125) {
            visit("South hall",-8,9,0,.1f); ImGui::SameLine();
            visit("North hall",-8,-9,0,.1f); ImGui::SameLine();
            visit("S Nandi",9,9,0,.03f); ImGui::SameLine();
            visit("N Nandi",9,-9,0,.03f);
        } else if (site==TemplePresetId::Suleymaniye) {
            ImGui::SameLine(); visit("Dome",0,0,0,1.36f);
            ImGui::SameLine(); visit("Arcade",-20,22,0,.25f);
        } else if (site==TemplePresetId::Stonehenge) {
            ImGui::SameLine(); visit("Approach",21,0,3.14159f,.16f);
        } else if (site==TemplePresetId::ElCastillo) {
            ImGui::SameLine(); visit("Plaza",-9,21,-.37f,.23f);
        }
    }

    {
        const auto& room=engine.temple().room();
        AcousticsParams ap = engine.acousticsParams();
        bool apChanged = ImGui::Checkbox("Room reflections", &ap.roomEnabled);
        ImGui::SameLine();
        ImGui::TextDisabled("Target %.1f s",ap.rt60Scale * room.targetRT60);
        apChanged |= ImGui::SliderFloat("Early echoes", &ap.earlyGain, 0.f, 1.f, "%.2f");
        apChanged |= ImGui::SliderFloat("Temple Reverb Wet", &ap.reverbWet, 0.0f, 1.0f, "%.2f");
        apChanged |= ImGui::SliderFloat("Stone RT60 Scale", &ap.rt60Scale, 0.3f, 3.0f, "%.2fx");
        if (apChanged) engine.setAcousticsParams(ap);
    }

    // --- Live Microphone Singing & Sympathetic Resonance ---
    if (ImGui::CollapsingHeader("2. Sing in the hall", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextColored(ImVec4(1,.79f,.42f,1),"Headphones first. Start at low volume.");
        bool micOn = engine.isMicActive();
        if (ImGui::Checkbox("Live mic  /  Windows default input", &micOn)) {
            if (engine.isRealtimeRunning()) engine.setMicEnabled(micOn);
            else if (micOn) engine.startRealtimeAudio(true);
            ui.micFailed = micOn && !engine.isMicActive();
        }
        if (ui.micFailed) ImGui::TextWrapped("Mic unavailable. Check Windows input and microphone privacy settings.");
        if (engine.isMicActive()) {
            ImGui::ProgressBar(std::min(1.f, telemetry.micRms*5.f), ImVec2(-1,12), "Input");
        }
        if (ImGui::Checkbox("Let nearby pitches excite pillars", &ui.resonate))
            engine.setVoiceResonance(ui.resonate);
        if (ImGui::SliderFloat("Mic Gain", &ui.micGain, 0.1f, 5.0f, "%.2f")) {
            engine.setMicGain(ui.micGain);
        }
        if (ImGui::SliderFloat(toleranceLabel, &ui.micToleranceCents, 10.0f, 60.0f, "±%.0f c")) {
            engine.setMicToleranceCents(ui.micToleranceCents);
        }
        if (ImGui::SliderFloat("Voice Temple Reverb Mix", &ui.micVoiceWet, 0.0f, 1.0f, "%.2f")) {
            engine.setMicVoiceWetMix(ui.micVoiceWet);
        }

        ImGui::TextDisabled("0 = dry voice    1 = room return only");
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

    // --- 432 Hz vs 440 Hz Tuning Lab ---
    if (ImGui::CollapsingHeader("3. 432 Hz Tuning Lab & Swaras", ImGuiTreeNodeFlags_DefaultOpen)) {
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
    if (ImGui::CollapsingHeader("4. Pillar Instruments & Sequencer", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto& group = engine.temple().pillars();
        bool mixed = !group.empty() && std::any_of(group.begin(), group.end(),
            [&](const auto& p) { return p.instrument != group.front().instrument; });
        const char* all = "Instrument (all)";
        ImGui::SetNextItemWidth(-labelSpace(all));
        const char* preview = mixed || group.empty() ? "Mixed voices" : instrumentDisplayName(group.front().instrument);
        if (ImGui::BeginCombo(all, preview)) {
            for (int i = 0; i < 7; ++i) {
                auto inst = static_cast<InstrumentType>(i);
                if (ImGui::Selectable(instrumentDisplayName(inst))) engine.setGlobalInstrument(inst);
            }
            ImGui::EndCombo();
        }

        VoiceParams vp = engine.voiceParams();
        bool vpChanged = false;
        vpChanged |= ImGui::SliderFloat("Bronze <-> Soapstone", &vp.stoneMorph, 0.0f, 1.0f, "%.2f");
        vpChanged |= ImGui::SliderInt("Flute Octave Shift", &vp.fluteOctaveShift, 0, 3);
        vpChanged |= ImGui::SliderFloat("Decay Scale", &vp.decayScale, 0.3f, 2.5f, "%.2fx");
        if (vpChanged) engine.setVoiceParams(vp);

        AcousticsParams ap = engine.acousticsParams();
        bool apChanged = false;
        apChanged |= ImGui::Checkbox("El Castillo 91-Step Bragg Chirp", &ap.enableBraggChirp);
        apChanged |= ImGui::Checkbox("Suleymaniye Helmholtz Jars", &ap.enableHelmholtz);
        if (apChanged) engine.setAcousticsParams(ap);

        ImGui::Separator();
        const char* seqNames[6] = {
            "Manual (Click Pillars)",
            "Outward Stagger (Center -> Walls)",
            "4-Voice Round",
            "Pilgrim Walk (by pillar ID)",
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
        if (ImGui::Button("Silence")) {
            if (engine.isMicActive()) engine.setMicEnabled(false);
            engine.silenceAll();
            ui.synthVocalOn = false;
        }
    }



    ImGui::PopItemWidth();
    ImGui::Separator();
    ImGui::TextWrapped("%s", ui.statusBanner.c_str());
    ImGui::End();

    // 2. Right Panel: Vertical Sound-Wave Inspector (Signal Strength in Time Dimension)
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x-377, 12), ImGuiCond_FirstUseEver);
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
        const char* shortInst[7] = {"Bell", "Flute", "Organ", "Rubbed", "Wavetable", "Drone", "Mallet"};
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

        if (p.instrument == InstrumentType::GlassMallet || p.instrument == InstrumentType::BansuriFlute) {
            float hz = curHz * (p.instrument == InstrumentType::GlassMallet ? 4.0f :
                                  std::exp2(float(engine.voiceParams().fluteOctaveShift)));
            ImGui::TextColored(ImVec4(.47f,.88f,.89f,1), "Playing %s at %.2f Hz",
                               engine.tuning().analyzeFrequency(hz).noteName.c_str(), hz);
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
                float v = engine.waveField().historySample(y, t, sel);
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

    if (!pillars.empty() && ImGui::Button("Export 4s WAV (renders/export.wav)")) {
        // Offline bounce must never advance the live device or its sequencer.
        AudioEngine bounce;
        if (bounce.initialize(engine.temple().presetId(), engine.dataDir())) {
            bounce.setReferenceA4Hz(engine.referenceA4Hz());
            bounce.setListenerPose(engine.listenerPose());
            bounce.setAcousticsParams(engine.acousticsParams());
            bounce.setVoiceParams(engine.voiceParams());
            bounce.setPillarInstrument(pillars[sel].id, pillars[sel].instrument);
            bounce.strikePillarByIndex(sel, 0.9f);
            std::vector<float> wav;
            bounce.renderOffline(4.0f, wav, false);
            std::error_code ec;
            std::filesystem::create_directories("renders", ec);
            ui.statusBanner = !ec && writeStereoWav16("renders/export.wav", wav)
                ? "Exported renders/export.wav" : "Cannot write renders/export.wav";
        }
    }
    ImGui::End();
    drawPerformance(engine, telemetry, ui);
}

} // namespace temple
