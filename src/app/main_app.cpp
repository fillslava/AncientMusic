#include "app/UiPanels.h"
#include "dsp/AudioEngine.h"
#include "render/TempleRenderer.h"

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>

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
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Ancient Temple 3D Acoustic Synthesizer", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create OpenGL 3.3 window.\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Start at the chosen site with its own listener pose.
    AudioEngine engine;
    if (!engine.initialize(startPreset, dataDir)) {
        std::cerr << "Failed to load preset from " << dataDir << "\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    if (positionOverride) engine.setListenerPose(customPose);
    TempleRenderer renderer;
    if (!renderer.initialize()) {
        std::cerr << "Failed to initialize TempleRenderer.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    renderer.rebuildForTemple(engine.temple());

    UiState ui;
    ui.currentPresetIdx = static_cast<int>(startPreset);
    if ((demo || studio) && startPreset==TemplePresetId::Belur42) {
        loadExample(engine, ui, demo, playAlong);
        if (!ui.takeStatus.empty()) {
            std::cerr << ui.takeStatus << "\n";
            return 1;
        }
    }

    // Start real-time audio only when not in headless smoke-test mode
    if (smokeTestFrames == 0) {
        if (!engine.startRealtimeAudio(false)) ui.takeStatus = "Playback device unavailable.";
    } else {
        // Trigger central 4 pillars so the smoke-test screenshot shows active vertical waves & wavefronts
        if (!demo && startPreset==TemplePresetId::Belur42) {
            for (int id = 39; id <= 42; ++id) engine.strikePillarById(id, 0.95f);
        }
        std::vector<float> warmup;
        engine.renderOffline(playAlong ? 13.1f : (demo ? 2.0f : 0.35f), warmup, true);
    }

    // Dear ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    if (smokeTestFrames || studio || demo) ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(.045f,.074f,.082f,.97f);
    style.Colors[ImGuiCol_TitleBg] = style.Colors[ImGuiCol_TitleBgActive] = ImVec4(.08f,.18f,.19f,1);
    style.Colors[ImGuiCol_Header] = ImVec4(.14f,.28f,.29f,1);
    style.Colors[ImGuiCol_FrameBg] = ImVec4(.1f,.19f,.21f,1);
    style.Colors[ImGuiCol_Button] = ImVec4(.17f,.29f,.31f,1);
    style.Colors[ImGuiCol_CheckMark] = ImVec4(1,.74f,.39f,1);
#ifdef _WIN32
    if (std::filesystem::exists("C:/Windows/Fonts/consola.ttf"))
        ImGui::GetIO().Fonts->AddFontFromFileTTF("C:/Windows/Fonts/consola.ttf", 13.f);
#endif
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    CameraState camera;
    camera.walking = studio || demo || startPreset!=TemplePresetId::Belur42;
    camera.frame(startPreset,map);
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

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        ImGuiIO& io = ImGui::GetIO();
        int winW = 0, winH = 0, fbW = 0, fbH = 0;
        glfwGetWindowSize(window, &winW, &winH);
        glfwGetFramebufferSize(window, &fbW, &fbH);

        if (!io.WantTextInput) {
            if (ImGui::IsKeyPressed(ImGuiKey_F1,false)) ui.compact = !ui.compact;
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
                        ui.statusBanner = "Moved listener to (" + std::to_string(floorPt.x).substr(0, 5) +
                                          ", " + std::to_string(floorPt.z).substr(0, 5) + ")";
                    }
                } else {
                    int picked = renderer.pickPillar(mx, my, winW, winH, engine.temple(), camera);
                    if (picked >= 0) {
                        if (engine.temple().presetId()!=TemplePresetId::Belur42) ui.padBank=picked/16;
                        engine.setSelectedPillarIndex(picked);
                        engine.strikePillarByIndex(picked, 0.90f);
                    }
                }
            }
        }

        else draggingOrbit = false;
        if (move) engine.setListenerPose(pose);
        // Advance visual vertical wave field
        engine.updateVisualWaves(dt);
        TelemetrySnapshot telemetry = engine.snapshotTelemetry();

        camera.ears = telemetry.listener;
        // Render 3D Temple
        renderer.render(fbW, fbH, engine.temple(), telemetry, engine.waveField(),
                        engine.selectedPillarIndex(), camera);

        // Render Dear ImGui overlay
        if (!clean || !smokeTestFrames) drawTempleUiPanels(engine, renderer, camera, telemetry, ui);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        ++framesRendered;
        if (smokeTestFrames > 0 && framesRendered >= smokeTestFrames) {
            if (!TempleRenderer::saveFramebufferPng(smokePngPath, fbW, fbH)) return 1;
            glfwSwapBuffers(window);
            break;
        }

        glfwSwapBuffers(window);
    }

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
