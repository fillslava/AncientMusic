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

struct Architecture;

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
                const CameraState& camera,
                const LabSettings& lab,
                float saHz,
                float timeSec);

    // Ray-pick a pillar index (-1 if none) from screen coordinates. `height` receives the
    // place that was hit, from 0 at the floor to 1 at the top.
    int pickPillar(double mouseX, double mouseY, int winW, int winH,
                   const TempleModel& temple, const CameraState& camera, float* height = nullptr) const;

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

    // Off-screen image with headroom above white, resolved from 4x multisampling
    struct Target { unsigned int fbo = 0, tex = 0; int w = 0, h = 0; };
    bool resizeTargets(int width, int height);
    void freeTargets();
    void finish(int width, int height, const CameraState& camera);

    // Colored triangles made of light, rebuilt every frame
    struct LightVertex { glm::vec3 position; glm::vec4 color; };
    void lightQuad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec4 ab, glm::vec4 cd);
    void lightQuad(const LightVertex (&corner)[4]);
    void lightRing(glm::vec3 center, float radius, float width, glm::vec4 color);
    void addPlayheads(const TempleModel& temple, const TelemetrySnapshot& telemetry,
                      const LabSettings& lab, float saHz);
    void addSunShafts();
    void drawLight(const glm::mat4& vp);
    void setLamps(unsigned int program) const;

    void destroyMeshes();
    MeshGpu buildPillarMesh(const PillarSpec& spec, TemplePresetId site, int steps);
    void bakeDaylight(const TempleModel& temple, const Architecture& site);
    void setDaylight(unsigned int program, const char* image, const char* map, const char* roofed, bool roof) const;
    MeshGpu buildUnitRingLine(int segments);
    MeshGpu buildVerticalRibbonMesh();

    unsigned int compileProgram(const char* vsSrc, const char* fsSrc);

    unsigned int siteProg_ = 0;
    unsigned int hallProg_ = 0;
    unsigned int pillarProg_ = 0;
    unsigned int basicProg_ = 0;
    unsigned int lightProg_ = 0;
    unsigned int dustProg_ = 0;
    unsigned int blurProg_ = 0;
    unsigned int finishProg_ = 0;
    unsigned int waveTex_ = 0;

    unsigned int sceneFbo_ = 0, sceneColor_ = 0, sceneDepth_ = 0;
    Target flat_{}, glow_[4]{};
    int targetW_ = 0, targetH_ = 0;
    bool targetsFailed_ = false;
    MeshGpu lightMesh_{};
    std::vector<LightVertex> light_;
    float exposure_ = 1.0f;
    glm::vec4 lamps_[16]{};
    glm::vec3 lampColors_[16]{};

    // Pillars of the same shape and size share one mesh. Large halls draw distant
    // pillars from a second one with fewer faces.
    struct PillarLook { MeshGpu fine, coarse; };
    std::vector<PillarLook> looks_;
    std::vector<int> lookOf_;
    unsigned int groundTex_ = 0;
    glm::vec4 groundMap_{};
    std::vector<float> skylight_; // Coarse copy of the daylight for the eye to adapt to
    MeshGpu ringLineMesh_{};
    MeshGpu siteMesh_{};
    int cutawayCount_ = 0;
    MeshGpu ribbonMesh_{};
    std::vector<float> waveTexBuffer_;
};

} // namespace temple
