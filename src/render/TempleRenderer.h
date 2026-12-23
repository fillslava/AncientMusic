#pragma once

#include "core/TempleModel.h"
#include "core/Types.h"
#include "dsp/AudioEngine.h"

#include <glm/glm.hpp>
#include <filesystem>
#include <vector>

namespace temple {

struct CameraState {
    glm::vec3 target{0.0f, 1.8f, 0.0f};
    float distance = 15.5f;
    float yaw = 0.65f;
    float pitch = 0.48f;
    float fovDeg = 48.0f;
    bool walking = false;
    bool plan = false;
    float tilt = .10f;
    ListenerPose ears{};

    void frame(TemplePresetId site, bool map = false);
    glm::vec3 position() const;
    glm::mat4 viewMatrix() const;
    glm::mat4 projMatrix(float aspect) const;
};

class TempleRenderer {
public:
    TempleRenderer() = default;
    ~TempleRenderer();

    bool initialize();
    void shutdown();
    void rebuildForTemple(const TempleModel& temple);

    void render(int fbWidth,
                int fbHeight,
                const TempleModel& temple,
                const TelemetrySnapshot& telemetry,
                const VerticalWaveField& waveField,
                int selectedPillarIdx,
                const CameraState& camera);

    // Ray-pick a pillar index (-1 if none) from screen coordinates
    int pickPillar(double mouseX, double mouseY, int winW, int winH,
                   const TempleModel& temple, const CameraState& camera) const;

    // Intersect mouse ray with temple floor (y = 0) to reposition listener
    bool pickFloorPoint(double mouseX, double mouseY, int winW, int winH,
                        const CameraState& camera, Vec3& outPoint) const;

    // Capture current OpenGL backbuffer to PNG
    static bool saveFramebufferPng(const std::filesystem::path& path, int width, int height);

private:
    struct MeshGpu {
        unsigned int vao = 0;
        unsigned int vbo = 0;
        unsigned int ebo = 0;
        int indexCount = 0;
        int vertexCount = 0;
    };

    void destroyMeshes();
    MeshGpu buildPillarMesh(const PillarSpec& spec, TemplePresetId site);
    MeshGpu buildUnitRingLine(int segments);
    MeshGpu buildVerticalRibbonMesh();

    unsigned int compileProgram(const char* vsSrc, const char* fsSrc);

    unsigned int siteProg_ = 0;
    unsigned int hallProg_ = 0;
    unsigned int pillarProg_ = 0;
    unsigned int basicProg_ = 0;
    unsigned int waveTex_ = 0;

    std::vector<MeshGpu> pillarMeshes_;
    MeshGpu ringLineMesh_{};
    MeshGpu siteMesh_{};
    int cutawayCount_ = 0;
    MeshGpu ribbonMesh_{};
    std::vector<float> waveTexBuffer_;
};

} // namespace temple
