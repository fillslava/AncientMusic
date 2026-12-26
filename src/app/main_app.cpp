#include "app/UiPanels.h"
#include "dsp/AudioEngine.h"
#include "live/LiveLink.h"
#include "render/TempleRenderer.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {
// Style and font for one monitor scaling. Call between frames.
void applyScale(temple::UiState& ui, float scale, bool rebuildTexture) {
    ui.scale = scale;
    ui.laidOut = {0, 0};
    ImGui::GetStyle() = ImGuiStyle();
    temple::setUpStyle(scale);
    auto* fonts = ImGui::GetIO().Fonts;
    fonts->Clear();
    const char* segoe = "C:/Windows/Fonts/segoeui.ttf";
    std::error_code ec;
    if (std::filesystem::exists(segoe, ec)) fonts->AddFontFromFileTTF(segoe, std::round(17.f * scale));
    else {
        ImFontConfig config;
        config.SizePixels = std::round(13.f * scale);
        fonts->AddFontDefault(&config);
    }
    if (rebuildTexture) {
        ImGui_ImplOpenGL3_DestroyFontsTexture();
        ImGui_ImplOpenGL3_CreateFontsTexture();
    }
}

// One request from an AI. Each change can be taken back with Go back.
nlohmann::json answerLive(temple::AudioEngine& engine, temple::UiState& ui, const nlohmann::json& request) {
    const std::string command = request.is_object() && request.contains("cmd") && request["cmd"].is_string()
        ? request["cmd"].get<std::string>() : "";
    const bool changes = command == "apply" || command == "load" || command == "surprise";
    if (changes) temple::rememberSetup(engine, ui);
    auto reply = temple::handleLiveRequest(engine, request);
    if (!reply.value("ok", false)) {
        if (changes) ui.history.pop_back();
        return reply;
    }
    ui.liveSeen = ImGui::GetTime();
    ui.liveAction = changes ? "AI changed the music" : command == "play" ? "AI plays" : command == "stop" ? "AI pressed stop" : "AI listened";
    if (changes) {
        const auto& patch = reply["patch"];
        if (command != "apply" || patch.contains("temple")) ui.patchName = "From the AI";
        if (patch.contains("name") && patch["name"].is_string()) ui.patchName = patch["name"].get<std::string>();
        ui.statusBanner = patch.contains("note") && patch["note"].is_string() ? patch["note"].get<std::string>()
                                                                              : "The AI changed something. Go back brings the old version.";
    }
    return reply;
}
} // namespace

int main(int argc, char** argv) {
    using namespace temple;

    int smokeTestFrames = 0;
    bool demo = false;
    bool playAlong = false;
    bool studio = false, map = false, clean = false;
    bool positionOverride=false;
    float angle=0;
    ListenerPose customPose;
    TemplePresetId startPreset = TemplePresetId::Belur42;
    std::filesystem::path dataDir = "data";
    std::filesystem::path smokePngPath = "renders/app_preview.png";
    std::string startPatch;
    float smokeSeconds = 0.35f;
    int startWidth = 1360, startHeight = 860;
    float fixedScale = 0.0f;
    bool live = false;
    int openStage = -1, openTab = -1;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg=="--preset" && i+1<argc) {
            if (!parseTemplePreset(argv[++i],startPreset)) {
                std::cerr << "Unknown temple preset.\n";
                return 1;
            }
        } else if (arg=="--listener" && i+4<argc) {
            positionOverride=true;
            try {
                auto number = [&]() {
                    float value=std::stof(argv[++i]);
                    if (!std::isfinite(value)) throw std::invalid_argument("Non-finite pose");
                    return value;
                };
                customPose.pos.x=number();
                customPose.pos.z=number();
                customPose.yawRad=std::remainder(number(),360.f)*.01745329f;
                angle=std::clamp(number()*.01745329f,-1.47f,1.47f);
            } catch (const std::exception&) {
                std::cerr << "Use --listener X Z yaw_degrees tilt_degrees\n";
                return 1;
            }
        } else if (arg=="--map") {
            map = true;
        } else if (arg=="--no-ui") {
            clean = true;
        } else if (arg == "--play-along") {
            demo = playAlong = true;
        } else if (arg == "--demo") {
            demo = true;
        } else if (arg == "--studio") {
            studio = true;
        } else if (arg == "--smoke-test-frames" && i + 1 < argc) {
            smokeTestFrames = std::stoi(argv[++i]);
        } else if (arg == "--patch" && i + 1 < argc) {
            startPatch = argv[++i];
        } else if (arg == "--size" && i + 2 < argc) {
            startWidth = std::clamp(std::atoi(argv[++i]), 640, 7680);
            startHeight = std::clamp(std::atoi(argv[++i]), 480, 4320);
        } else if (arg == "--ui-scale" && i + 1 < argc) {
            fixedScale = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.75f, 4.0f);
        } else if (arg == "--live") {
            live = true;
        } else if (arg == "--stage" && i + 1 < argc) {
            openStage = std::clamp(std::atoi(argv[++i]), 0, 2);
        } else if (arg == "--tab" && i + 1 < argc) {
            openTab = std::clamp(std::atoi(argv[++i]), 0, 3);
        } else if (arg == "--smoke-seconds" && i + 1 < argc) {
            smokeSeconds = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.1f, 60.0f);
        } else if (arg == "--data-dir" && i + 1 < argc) {
            dataDir = argv[++i];
        } else if (arg == "--smoke-png" && i + 1 < argc) {
            smokePngPath = argv[++i];
        }
    }

    if (!glfwInit()) {
        std::cerr << "GLFW initialization failed.\n";
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);

    if (smokeTestFrames) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    else glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    GLFWwindow* window = glfwCreateWindow(startWidth, startHeight, "Ancient Music", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create OpenGL 3.3 window.\n";
        glfwTerminate();
        return 1;
    }
    if (!smokeTestFrames) {
        // On a small or strongly scaled screen the window would hang over the edges.
        int x, y, w = 0, h = 0, winW, winH;
        glfwGetMonitorWorkarea(glfwGetPrimaryMonitor(), &x, &y, &w, &h);
        glfwGetWindowSize(window, &winW, &winH);
        if (w > 0 && (winW > w || winH > h - 32)) glfwMaximizeWindow(window);
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(smokeTestFrames ? 0 : 1);

    // Start at the chosen site with its own listener pose.
    AudioEngine engine;
    if (!engine.initialize(startPreset, dataDir)) {
        std::cerr << "Failed to load preset from " << dataDir << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    TempleRenderer renderer;
    if (!renderer.initialize()) {
        std::cerr << "Failed to initialize TempleRenderer.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    UiState ui;
    ui.stageTab = openStage;
    ui.mainTab = openTab;
    if (!startPatch.empty()) {
        loadPatchByName(engine, ui, startPatch);
        ui.history.clear();
        if (ui.patchName.empty()) {
            std::cerr << ui.statusBanner << "\n";
            return 1;
        }
    } else if ((demo || studio) && startPreset==TemplePresetId::Belur42) {
        loadExample(engine, ui, demo, playAlong);
        if (!ui.takeStatus.empty()) {
            std::cerr << ui.takeStatus << "\n";
            return 1;
        }
    }

    if (positionOverride) engine.setListenerPose(customPose); // Wins over the patch

    // Start real-time audio only when not in headless smoke-test mode
    if (smokeTestFrames == 0) {
        if (!engine.startRealtimeAudio(false)) ui.takeStatus = "Playback device unavailable.";
    } else {
        // Trigger central 4 pillars so the smoke-test screenshot shows active vertical waves & wavefronts
        if (!demo && startPatch.empty() && startPreset==TemplePresetId::Belur42) {
            for (int id = 39; id <= 42; ++id) engine.strikePillarById(id, 0.95f);
        }
        std::vector<float> warmup;
        engine.renderOffline(playAlong ? 13.1f : (demo ? 2.0f : smokeSeconds), warmup, true);
    }

    // Dear ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    // Windows are placed to fit at every start, so nothing gets lost off-screen.
    ImGui::GetIO().IniFilename = nullptr;
    auto monitorScale = [&] {
        if (fixedScale > 0) return fixedScale;
        float x = 1, y = 1;
        if (!smokeTestFrames) glfwGetWindowContentScale(window, &x, &y);
        return std::clamp(x, 1.0f, 4.0f);
    };
    applyScale(ui, monitorScale(), false);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    CameraState camera;
    TemplePresetId shownHall = engine.temple().presetId();
    renderer.rebuildForTemple(engine.temple());
    camera.walking = studio || demo || shownHall!=TemplePresetId::Belur42;
    camera.frame(shownHall,map);
    LiveServer liveServer;
    if (positionOverride) { camera.tilt=angle; camera.walking=!map; }
    bool draggingOrbit = false;
    double lastMouseX = 0.0, lastMouseY = 0.0;
    double lastFrameTime = glfwGetTime();
    int framesRendered = 0;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        double now = glfwGetTime();
        float dt = static_cast<float>(std::clamp(now - lastFrameTime, 0.001, 0.05));
        lastFrameTime = now;

        // An AI connected through temple_mcp can look, change and play.
        const bool wantLive = ui.liveWanted && (live || !smokeTestFrames);
        if (wantLive != liveServer.running()) {
            if (wantLive) ui.liveWanted = liveServer.start();
            else liveServer.stop();
        }
        liveServer.poll([&](const nlohmann::json& request) { return answerLive(engine, ui, request); });
        if (engine.temple().presetId() != shownHall) {
            // A menu, an idea or the AI moved us to another hall.
            shownHall = engine.temple().presetId();
            renderer.rebuildForTemple(engine.temple());
            camera.frame(shownHall, camera.plan);
        }
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED)) {
            // Minimized: the music plays on, nothing to draw.
            glfwWaitEventsTimeout(0.03);
            if (engine.recorder().full()) saveTake(engine, ui);
            continue;
        }
        if (monitorScale() != ui.scale) applyScale(ui, monitorScale(), true);

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuiIO& io = ImGui::GetIO();
        int winW = 0, winH = 0, fbW = 0, fbH = 0;
        glfwGetWindowSize(window, &winW, &winH);
        glfwGetFramebufferSize(window, &fbW, &fbH);

        if (!io.WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_F1,false)) ui.compact = !ui.compact;
            if (ImGui::IsKeyPressed(ImGuiKey_F3,false)) ui.showInspector = !ui.showInspector;
            if (ImGui::IsKeyPressed(ImGuiKey_F2,false)) {
                if (camera.plan) camera.frame(engine.temple().presetId());
                camera.walking = !camera.walking;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_M,false)) {
                camera.frame(engine.temple().presetId(),!camera.plan);
                if (!camera.plan) camera.walking=true;
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Home,false)) {
                engine.resetListenerToCenter4Pillars();
                if (camera.plan) camera.walking=true;
                camera.frame(engine.temple().presetId());
            }
        }
        auto pose = engine.listenerPose();
        bool move = false;
        if (!io.WantTextInput && !ImGui::IsAnyItemActive()) {
            float f = float(ImGui::IsKeyDown(ImGuiKey_UpArrow)) - ImGui::IsKeyDown(ImGuiKey_DownArrow);
            float r = float(ImGui::IsKeyDown(ImGuiKey_RightArrow)) - ImGui::IsKeyDown(ImGuiKey_LeftArrow);
            float step = 2.4f * dt / std::max(1.f,std::hypot(f,r));
            pose.pos.x += (f*std::cos(pose.yawRad) - r*std::sin(pose.yawRad))*step;
            pose.pos.z += (f*std::sin(pose.yawRad) + r*std::cos(pose.yawRad))*step;
            move = f || r;
        }

        TelemetrySnapshot::TierLevel pointed{-1, -1, 0}; // The block under the mouse glows a little
        // Mouse camera orbit, zoom, and 3D pillar/floor picking when ImGui doesn't want mouse
        if (!io.WantCaptureMouse) {
            double mx = 0.0, my = 0.0;
            glfwGetCursorPos(window, &mx, &my);

            if (!camera.plan && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
                if (!draggingOrbit) {
                    draggingOrbit = true;
                    lastMouseX = mx;
                    lastMouseY = my;
                } else {
                    if (camera.walking) {
                        pose.yawRad += float(mx-lastMouseX)*.006f;
                        camera.tilt = std::clamp(camera.tilt-float(my-lastMouseY)*.006f,-1.47f,1.47f);
                        move = true;
                    } else {
                    camera.yaw += static_cast<float>(mx - lastMouseX) * 0.006f;
                    camera.pitch = std::clamp(camera.pitch + static_cast<float>(my - lastMouseY) * 0.006f,
                                              0.05f, 1.569f);
                    }
                    lastMouseX = mx;
                    lastMouseY = my;
                }
            } else {
                draggingOrbit = false;
            }

            if (!camera.walking && io.MouseWheel != 0.0f) {
                camera.distance = std::clamp(camera.distance - io.MouseWheel * 1.2f, 3.0f, 150.0f);
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                bool shiftDown = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                                  glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
                if (shiftDown) {
                    Vec3 floorPt{};
                    if (renderer.pickFloorPoint(mx, my, winW, winH, camera, floorPt)) {
                        pose.pos.x = floorPt.x;
                        pose.pos.z = floorPt.z;
                        move = true;
                        ui.statusBanner = "You stand somewhere new. Listen how the hall changes.";
                    }
                } else {
                    float height = 0;
                    const int picked = renderer.pickPillar(mx, my, winW, winH, engine.temple(), camera, &height);
                    ui.strumPillar = picked;
                    if (picked >= 0) {
                        const auto& p = engine.temple().pillars()[picked];
                        engine.setSelectedPillarIndex(picked);
                        // Seen from above there is no height to point at.
                        ui.strumTier = ui.hand || camera.plan ? -1 : tierAt(p, height);
                        engine.playPillar(picked, 0.90f, ui.strumTier >= 0 ? ui.strumTier + 1 : ui.hand ? kHands[ui.hand].touch : 0);
                    }
                }
            } else if (!ui.hand && !camera.plan) {
                float height = 0;
                const int over = renderer.pickPillar(mx, my, winW, winH, engine.temple(), camera, &height);
                const int tier = over >= 0 ? tierAt(engine.temple().pillars()[over], height) : -1;
                if (tier >= 0) pointed = {over, tier, .035f};
                // Slide along a pillar with the button held to run through its blocks.
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) ui.strumPillar = -1;
                else if (ui.strumPillar >= 0 && tier >= 0 && (over != ui.strumPillar || tier != ui.strumTier)) {
                    engine.setSelectedPillarIndex(over);
                    engine.playPillar(over, .78f, tier + 1);
                    ui.strumPillar = over;
                    ui.strumTier = tier;
                }
            }
        }

        else draggingOrbit = false;
        if (move) engine.setListenerPose(pose);
        // Advance visual vertical wave field
        engine.updateVisualWaves(dt);
        TelemetrySnapshot telemetry = engine.snapshotTelemetry();
        if (pointed.pillar >= 0) telemetry.ringingTiers.push_back(pointed);

        camera.ears = telemetry.listener;
        // Render 3D Temple
        renderer.render(fbW, fbH, engine.temple(), telemetry, engine.waveField(),
                        engine.selectedPillarIndex(), camera, engine.lab(),
                        engine.tuning().saHz(), static_cast<float>(now));

        // Render Dear ImGui overlay
        if (!clean || !smokeTestFrames) drawTempleUiPanels(engine, renderer, camera, telemetry, ui);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        ++framesRendered;
        if (smokeTestFrames > 0 && live) {
            // No sound card in a smoke test. Move the music on by hand.
            std::vector<float> step;
            engine.renderOffline(1.f / 60, step, true);
        }
        if (smokeTestFrames > 0 && framesRendered >= smokeTestFrames) {
            if (!TempleRenderer::saveFramebufferPng(smokePngPath, fbW, fbH)) return 1;
            glfwSwapBuffers(window);
            break;
        }

        glfwSwapBuffers(window);
    }

    liveServer.stop();
    engine.stopRealtimeAudio();
    if (engine.recorder().recording()) saveTake(engine, ui);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    renderer.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
