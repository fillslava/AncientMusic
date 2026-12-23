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
    std::filesystem::path dataDir = "data";
    std::filesystem::path smokePngPath = "renders/app_preview.png";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--smoke-test-frames" && i + 1 < argc) {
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

    GLFWwindow* window = glfwCreateWindow(1280, 800, "Ancient Temple 3D Acoustic Synthesizer", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create OpenGL 3.3 window.\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    // Initialize AudioEngine (default Belur 42 pillars, listener at center of 4 central pillars)
    AudioEngine engine;
    if (!engine.initialize(TemplePresetId::Belur42, dataDir)) {
        std::cerr << "Warning: failed to load Belur JSON from " << dataDir << "\n";
    }

    TempleRenderer renderer;
    if (!renderer.initialize()) {
        std::cerr << "Failed to initialize TempleRenderer.\n";
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }
    renderer.rebuildForTemple(engine.temple());

    // Start real-time audio only when not in headless smoke-test mode
    if (smokeTestFrames == 0) {
        engine.startRealtimeAudio(false);
    } else {
        // Trigger central 4 pillars so the smoke-test screenshot shows active vertical waves & wavefronts
        for (int id = 39; id <= 42; ++id) engine.strikePillarById(id, 0.95f);
        std::vector<float> warmup;
        engine.renderOffline(0.35f, warmup, true);
    }

    // Dear ImGui setup
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.08f, 0.08f, 0.10f, 0.88f);
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    CameraState camera;
    UiState ui;
    bool draggingOrbit = false;
    double lastMouseX = 0.0, lastMouseY = 0.0;
    double lastFrameTime = glfwGetTime();
    int framesRendered = 0;

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        double now = glfwGetTime();
        float dt = static_cast<float>(std::clamp(now - lastFrameTime, 0.001, 0.05));
        lastFrameTime = now;

        ImGuiIO& io = ImGui::GetIO();
        int winW = 0, winH = 0, fbW = 0, fbH = 0;
        glfwGetWindowSize(window, &winW, &winH);
        glfwGetFramebufferSize(window, &fbW, &fbH);

        // Mouse camera orbit, zoom, and 3D pillar/floor picking when ImGui doesn't want mouse
        if (!io.WantCaptureMouse) {
            double mx = 0.0, my = 0.0;
            glfwGetCursorPos(window, &mx, &my);

            if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
                if (!draggingOrbit) {
                    draggingOrbit = true;
                    lastMouseX = mx;
                    lastMouseY = my;
                } else {
                    camera.yaw += static_cast<float>(mx - lastMouseX) * 0.006f;
                    camera.pitch = std::clamp(camera.pitch + static_cast<float>(my - lastMouseY) * 0.006f,
                                              0.05f, 1.50f);
                    lastMouseX = mx;
                    lastMouseY = my;
                }
            } else {
                draggingOrbit = false;
            }

            if (io.MouseWheel != 0.0f) {
                camera.distance = std::clamp(camera.distance - io.MouseWheel * 1.2f, 3.0f, 45.0f);
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                bool shiftDown = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                                  glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
                if (shiftDown) {
                    Vec3 floorPt{};
                    if (renderer.pickFloorPoint(mx, my, winW, winH, camera, floorPt)) {
                        ListenerPose lp = engine.listenerPose();
                        lp.pos = floorPt;
                        engine.setListenerPose(lp);
                        ui.statusBanner = "Moved listener to (" + std::to_string(floorPt.x).substr(0, 5) +
                                          ", " + std::to_string(floorPt.z).substr(0, 5) + ")";
                    }
                } else {
                    int picked = renderer.pickPillar(mx, my, winW, winH, engine.temple(), camera);
                    if (picked >= 0) {
                        engine.setSelectedPillarIndex(picked);
                        engine.strikePillarByIndex(picked, 0.90f);
                    }
                }
            }
        }

        // Advance visual vertical wave field
        engine.updateVisualWaves(dt);
        TelemetrySnapshot telemetry = engine.snapshotTelemetry();

        // Render 3D Temple
        renderer.render(fbW, fbH, engine.temple(), telemetry, engine.waveField(),
                        engine.selectedPillarIndex(), camera);

        // Render Dear ImGui overlay
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        drawTempleUiPanels(engine, renderer, camera, telemetry, ui);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        ++framesRendered;
        if (smokeTestFrames > 0 && framesRendered >= smokeTestFrames) {
            TempleRenderer::saveFramebufferPng(smokePngPath, fbW, fbH);
            glfwSwapBuffers(window);
            break;
        }

        glfwSwapBuffers(window);
    }

    engine.stopRealtimeAudio();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    renderer.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
