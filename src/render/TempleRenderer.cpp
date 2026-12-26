#include "render/TempleRenderer.h"
#include "render/Shaders.h"
#include "render/Architecture.h"
#include "core/PillarShape.h"
#include "render/PitchColor.h"
#include "render/SiteShaders.h"
#include "render/gl_loader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <iostream>

namespace temple {

namespace {
constexpr float kPi = 3.14159265358979323846f;
}

void CameraState::frame(TemplePresetId site, bool map) {
    plan = map;
    yaw = 1.5708f;
    target = {0,1.8f,0};
    tilt = .10f;
    pitch = .78f;
    switch (site) {
        case TemplePresetId::Halebidu125:
            distance = 62; yaw = .95f; pitch = 1.02f; break;
        case TemplePresetId::ElCastillo:
            target = {32,7,0}; distance = 98; yaw = 2.53f; pitch = .45f; tilt = .24f; break;
        case TemplePresetId::Stonehenge:
            distance = 45; yaw = .29f; pitch = .52f; tilt = .16f; break;
        case TemplePresetId::Suleymaniye:
            distance = 89; target.y=7; pitch = .83f; tilt = .52f; break;
        case TemplePresetId::Lepakshi:
            distance = 104; yaw = 2.55f; pitch = .66f; tilt = .02f; break;
        default:
            distance=32; yaw=.65f; pitch=.48f; break;
    }
    if (map) {
        walking = false;
        pitch = 1.569f;
        yaw = 1.5708f;
        target = {0,0,0};
        switch (site) {
            case TemplePresetId::Belur42: distance=36; break;
            case TemplePresetId::Halebidu125: distance=60; break;
            case TemplePresetId::Stonehenge: distance=47; break;
            case TemplePresetId::ElCastillo: distance=94; target.x=29; break;
            case TemplePresetId::Suleymaniye: distance=91; break;
            case TemplePresetId::Lepakshi: distance=134; break;
        }
    }
}

glm::vec3 CameraState::position() const {
    if (walking) return {ears.pos.x, ears.pos.y, ears.pos.z};
    float cp = std::cos(pitch);
    return target + glm::vec3(distance * cp * std::cos(yaw),
                              distance * std::sin(pitch),
                              distance * cp * std::sin(yaw));
}

glm::mat4 CameraState::viewMatrix() const {
    if (walking) {
        glm::vec3 forward(std::cos(ears.yawRad)*std::cos(tilt), std::sin(tilt),
                          std::sin(ears.yawRad)*std::cos(tilt));
        return glm::lookAt(position(), position() + forward, glm::vec3(0,1,0));
    }
    return glm::lookAt(position(), target, glm::vec3(0.0f, 1.0f, 0.0f));
}

glm::mat4 CameraState::projMatrix(float aspect) const {
    if (plan && !walking) {
        float h=distance*.43f*std::max(1.f,1.25f/std::max(.1f,aspect));
        float w=h*aspect;
        return glm::ortho(-w,w,-h,h,.06f,490.f);
    }
    return glm::perspective(glm::radians(walking ? 74.f : fovDeg), std::max(0.1f, aspect), 0.06f, 490.0f);
}

TempleRenderer::~TempleRenderer() {
    shutdown();
}

unsigned int TempleRenderer::compileProgram(const char* vsSrc, const char* fsSrc) {
    auto compile = [](GLenum type, const char* src) -> unsigned int {
        GLuint s = glx::glCreateShader(type);
        glx::glShaderSource(s, 1, &src, nullptr);
        glx::glCompileShader(s);
        GLint ok = 0;
        glx::glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glx::glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "[Shader compile error] " << log << "\n";
        }
        return s;
    };

    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    GLuint prog = glx::glCreateProgram();
    glx::glAttachShader(prog, vs);
    glx::glAttachShader(prog, fs);
    glx::glLinkProgram(prog);

    GLint ok = 0;
    glx::glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glx::glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "[Program link error] " << log << "\n";
        glx::glDeleteProgram(prog);
        prog = 0;
    }
    glx::glDeleteShader(vs);
    glx::glDeleteShader(fs);
    return prog;
}

bool TempleRenderer::initialize() {
    if (!glx::loadGL33()) {
        std::cerr << "Failed to load OpenGL 3.3 Core functions.\n";
        return false;
    }

    siteProg_ = compileProgram(shaders::kSiteVert, shaders::kSiteFrag);
    hallProg_ = compileProgram(shaders::kHallVert, shaders::kHallFrag);
    pillarProg_ = compileProgram(shaders::kPillarVert, shaders::kPillarFrag);
    basicProg_ = compileProgram(shaders::kBasicVert, shaders::kBasicFrag);
    lightProg_ = compileProgram(shaders::kLightVert, shaders::kLightFrag);
    dustProg_ = compileProgram(shaders::kDustVert, shaders::kDustFrag);
    blurProg_ = compileProgram(shaders::kScreenVert, shaders::kBlurFrag);
    finishProg_ = compileProgram(shaders::kScreenVert, shaders::kFinishFrag);

    // Dynamic 2D R32F wave texture: width = 64 vertical tiers, height = kMaxPillars
    waveTexBuffer_.assign(static_cast<size_t>(kVerticalTiers) * kMaxPillars, 0.0f);
    glGenTextures(1, &waveTex_);
    glBindTexture(GL_TEXTURE_2D, waveTex_);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, kVerticalTiers, kMaxPillars, 0,
                 GL_RED, GL_FLOAT, waveTexBuffer_.data());

    ringLineMesh_ = buildUnitRingLine(64);
    ribbonMesh_ = buildVerticalRibbonMesh();
    glx::glGenVertexArrays(1, &lightMesh_.vao);
    glx::glGenBuffers(1, &lightMesh_.vbo);
    glx::glBindVertexArray(lightMesh_.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER, lightMesh_.vbo);
    glx::glEnableVertexAttribArray(0);
    glx::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(LightVertex), nullptr);
    glx::glEnableVertexAttribArray(1);
    glx::glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(LightVertex),
                               reinterpret_cast<void*>(offsetof(LightVertex, color)));
    glx::glBindVertexArray(0);
    return siteProg_ && hallProg_ && pillarProg_ && basicProg_ && lightProg_ && dustProg_ && blurProg_ && finishProg_;
}

void TempleRenderer::destroyMeshes() {
    auto freeMesh = [](MeshGpu& m) {
        if (m.ebo) glx::glDeleteBuffers(1, &m.ebo);
        if (m.vbo) glx::glDeleteBuffers(1, &m.vbo);
        if (m.vao) glx::glDeleteVertexArrays(1, &m.vao);
        m = MeshGpu{};
    };
    for (auto& look : looks_) {
        freeMesh(look.fine);
        freeMesh(look.coarse);
    }
    looks_.clear();
    lookOf_.clear();
    if (groundTex_) { glDeleteTextures(1, &groundTex_); groundTex_ = 0; }
    skylight_.clear();
    freeMesh(siteMesh_);
}

void TempleRenderer::shutdown() {
    destroyMeshes();
    auto freeMesh = [](MeshGpu& m) {
        if (m.ebo) glx::glDeleteBuffers(1, &m.ebo);
        if (m.vbo) glx::glDeleteBuffers(1, &m.vbo);
        if (m.vao) glx::glDeleteVertexArrays(1, &m.vao);
        m = MeshGpu{};
    };
    freeMesh(ringLineMesh_);
    freeMesh(ribbonMesh_);
    freeMesh(lightMesh_);
    freeTargets();
    for (auto* prog : {&lightProg_, &dustProg_, &blurProg_, &finishProg_})
        if (*prog) { glx::glDeleteProgram(*prog); *prog = 0; }
    if (waveTex_) { glDeleteTextures(1, &waveTex_); waveTex_ = 0; }
    if (siteProg_) { glx::glDeleteProgram(siteProg_); siteProg_ = 0; }
    if (hallProg_) { glx::glDeleteProgram(hallProg_); hallProg_ = 0; }
    if (pillarProg_) { glx::glDeleteProgram(pillarProg_); pillarProg_ = 0; }
    if (basicProg_) { glx::glDeleteProgram(basicProg_); basicProg_ = 0; }
}

TempleRenderer::MeshGpu TempleRenderer::buildPillarMesh(const PillarSpec& spec, TemplePresetId site, int steps) {
    const bool sarsen = site==TemplePresetId::Stonehenge;
    const bool central = spec.ring == 4;
    const auto profile = pillarOutline(spec, site);
    struct Vert { float px, py, pz, nx, ny, nz, hNorm; };
    std::vector<Vert> verts;
    std::vector<unsigned int> indices;
    float orientation = 0;
    if (sarsen) orientation = central ? kPi+((spec.id-31)/2-2)*.34f*kPi
                                      : std::atan2(spec.position.z,spec.position.x);
    auto point = [&](Course c, float a) {
        float r = spec.baseRadiusM*c.r;
        if (c.sides > 0) {
            const float arc = 2*kPi/c.sides;
            r /= std::cos(std::remainder(a,arc));
        } else if (c.sides < 0) r *= .95f+.075f*std::cos(a*c.sides);
        float x=r*std::cos(a), z=r*std::sin(a);
        if (sarsen) {
            float seed=std::sin(5*a+spec.id*17.f+c.h*8);
            x*=.78f+.054f*seed;
            z*=1.43f+.089f*seed;
            return glm::vec3(x*std::cos(orientation)-z*std::sin(orientation),spec.heightM*c.h,
                             x*std::sin(orientation)+z*std::cos(orientation));
        }
        if (site==TemplePresetId::Suleymaniye && spec.id==17) x*=.54f;
        return glm::vec3(x,spec.heightM*c.h,z);
    };
    for(size_t j=1;j<profile.size();++j) {
        const auto lower=profile[j-1], upper=profile[j];
        unsigned int base=static_cast<unsigned int>(verts.size());
        for(int i=0;i<=steps;++i) {
            float a = i * (2*kPi/steps);
            auto lo=point(lower,a), hi=point(upper,a);
            auto tangent=point(lower,a+.001f)-point(lower,a-.001f);
            glm::vec3 n=glm::normalize(glm::cross(hi-lo,tangent));
            verts.push_back({lo.x,lo.y,lo.z,n.x,n.y,n.z,lower.h});
            verts.push_back({hi.x,hi.y,hi.z,n.x,n.y,n.z,upper.h});
            unsigned int k=base+2*i;
            if (i<steps) indices.insert(indices.end(), {k,k+1,k+2,k+2,k+1,k+3});
        }
    }

    MeshGpu m;
    glx::glGenVertexArrays(1, &m.vao);
    glx::glGenBuffers(1, &m.vbo);
    glx::glGenBuffers(1, &m.ebo);
    glx::glBindVertexArray(m.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glx::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vert)), verts.data(), GL_STATIC_DRAW);
    glx::glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glx::glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)), indices.data(), GL_STATIC_DRAW);

    glx::glEnableVertexAttribArray(0);
    glx::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vert), reinterpret_cast<void*>(0));
    glx::glEnableVertexAttribArray(1);
    glx::glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vert), reinterpret_cast<void*>(3 * sizeof(float)));
    glx::glEnableVertexAttribArray(2);
    glx::glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vert), reinterpret_cast<void*>(6 * sizeof(float)));
    glx::glBindVertexArray(0);

    m.indexCount = static_cast<int>(indices.size());
    return m;
}

TempleRenderer::MeshGpu TempleRenderer::buildUnitRingLine(int segments) {
    std::vector<float> pts;
    pts.reserve(static_cast<size_t>(segments + 1) * 3);
    for (int i = 0; i <= segments; ++i) {
        float a = (static_cast<float>(i) / static_cast<float>(segments)) * 2.0f * kPi;
        pts.push_back(std::cos(a));
        pts.push_back(0.03f);
        pts.push_back(std::sin(a));
    }
    MeshGpu m;
    glx::glGenVertexArrays(1, &m.vao);
    glx::glGenBuffers(1, &m.vbo);
    glx::glBindVertexArray(m.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glx::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pts.size() * sizeof(float)), pts.data(), GL_STATIC_DRAW);
    glx::glEnableVertexAttribArray(0);
    glx::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glx::glBindVertexArray(0);
    m.vertexCount = segments + 1;
    return m;
}

TempleRenderer::MeshGpu TempleRenderer::buildVerticalRibbonMesh() {
    // Dynamic line strip for the selected pillar's vertical sound-wave curve
    std::vector<float> pts(kVerticalTiers * 3, 0.0f);
    MeshGpu m;
    glx::glGenVertexArrays(1, &m.vao);
    glx::glGenBuffers(1, &m.vbo);
    glx::glBindVertexArray(m.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glx::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pts.size() * sizeof(float)), pts.data(), GL_DYNAMIC_DRAW);
    glx::glEnableVertexAttribArray(0);
    glx::glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glx::glBindVertexArray(0);
    m.vertexCount = kVerticalTiers;
    return m;
}

void TempleRenderer::rebuildForTemple(const TempleModel& temple) {
    destroyMeshes();
    const auto& pillars = temple.pillars();
    const auto preset = temple.presetId();
    const int steps = preset == TemplePresetId::Belur42 ? 128 : preset == TemplePresetId::Stonehenge ? 32 : 64;
    const bool large = pillars.size() > 200;
    std::vector<const PillarSpec*> models;
    for (const auto& p : pillars) {
        const auto same = std::find_if(models.begin(), models.end(), [&](const PillarSpec* m) {
            return preset != TemplePresetId::Stonehenge && !(preset == TemplePresetId::Suleymaniye && (p.id == 17 || m->id == 17)) &&
                   m->shape == p.shape && m->symmetryFold == p.symmetryFold && (m->ring == 4) == (p.ring == 4) &&
                   m->baseRadiusM == p.baseRadiusM && m->heightM == p.heightM; });
        lookOf_.push_back(static_cast<int>(same - models.begin()));
        if (same != models.end()) continue;
        models.push_back(&p);
        looks_.push_back({buildPillarMesh(p, preset, steps), large ? buildPillarMesh(p, preset, 8) : MeshGpu{}});
    }
    auto site = buildArchitecture(temple);
    if (!site.roofs.empty()) bakeDaylight(temple, site);
    cutawayCount_ = site.cutawayCount;
    if (site.vertices.empty()) return;
    siteMesh_.vertexCount = static_cast<int>(site.vertices.size());
    glx::glGenVertexArrays(1,&siteMesh_.vao);
    glx::glGenBuffers(1,&siteMesh_.vbo);
    glx::glBindVertexArray(siteMesh_.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER,siteMesh_.vbo);
    glx::glBufferData(GL_ARRAY_BUFFER,site.vertices.size()*sizeof(SiteVertex),site.vertices.data(),GL_STATIC_DRAW);
    for (int i=0;i<3;++i) glx::glEnableVertexAttribArray(i);
    glx::glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(SiteVertex),nullptr);
    glx::glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(SiteVertex),reinterpret_cast<void*>(offsetof(SiteVertex,normal)));
    glx::glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(SiteVertex),reinterpret_cast<void*>(offsetof(SiteVertex,material)));
    glx::glBindVertexArray(0);
}

// Lepakshi has too many pillars to look for shadows in every pixel. Work out once where
// the sun gets past roofs and walls, how much sky each spot sees, and the pillar shadows.
void TempleRenderer::bakeDaylight(const TempleModel& temple, const Architecture& site) {
    constexpr int kCells = 1024;
    const float half = .5f * std::max(temple.room().lengthM, temple.room().widthM) + 2.f, cell = 2 * half / kCells;
    groundMap_ = {.5f / half, .5f / half, .5f, .5f};
    auto at = [&](int i) { return (i + .5f) * cell - half; };
    auto index = [&](float x) { return std::clamp(static_cast<int>((x + half) / cell), 0, kCells - 1); };
    std::vector<unsigned char> image(static_cast<size_t>(kCells) * kCells * 4, 255);
    auto darken = [&](int x, int z, int channel, float v) {
        auto& texel = image[(static_cast<size_t>(z) * kCells + x) * 4 + channel];
        texel = std::min(texel, static_cast<unsigned char>(std::clamp(v, 0.f, 1.f) * 255));
    };
    // Sunlight falls along (.65, -1, -.95).
    for (const auto& r : site.roofs)
        for (int z = index(r.z0 - .95f * r.height); z <= index(r.z1 - .95f * r.height); ++z)
            for (int x = index(r.x0 + .65f * r.height); x <= index(r.x1 + .65f * r.height); ++x) darken(x, z, 0, 0);
    for (const auto& s : temple.solids())
        for (int z = index(s.z0 - .95f * s.height); z <= index(s.z1); ++z)
            for (int x = index(s.x0); x <= index(s.x1 + .65f * s.height); ++x) {
                // Follow the ray up and see whether it meets the block.
                float from = 0, to = s.height;
                from = std::max({from, (at(x) - s.x1) / .65f, (s.z0 - at(z)) / .95f});
                to = std::min({to, (at(x) - s.x0) / .65f, (s.z1 - at(z)) / .95f});
                if (from < to) darken(x, z, 0, 0);
            }
    for (const auto& p : temple.pillars()) {
        const float r = p.baseRadiusM;
        const glm::vec2 foot(p.position.x, p.position.z), shaft = glm::vec2(.65f, -.95f) * p.heightM;
        for (int z = index(foot.y + shaft.y - 3 * r); z <= index(foot.y + 3 * r); ++z)
            for (int x = index(foot.x - 3 * r); x <= index(foot.x + shaft.x + 3 * r); ++x) {
                const glm::vec2 d = glm::vec2(at(x), at(z)) - foot;
                const float t = std::clamp(glm::dot(d, shaft) / glm::dot(shaft, shaft), 0.f, 1.f);
                const float away = glm::length(d - t * shaft) / r;
                darken(x, z, 2, glm::smoothstep(.8f, 1.2f + .9f * t, away));
                darken(x, z, 3, .5f + .5f * glm::smoothstep(.85f, 2.4f, glm::length(d) / r));
            }
    }
    // Skylight fades with the way from the nearest open spot, around walls and shrines.
    constexpr int kCoarse = 256;
    const float step = 2 * half / kCoarse;
    std::vector<float> way(kCoarse * kCoarse, 1e9f);
    std::vector<char> blocked(way.size(), 0);
    std::vector<int> open;
    for (int z = 0; z < kCoarse; ++z)
        for (int x = 0; x < kCoarse; ++x) {
            const float px = (x + .5f) * step - half, pz = (z + .5f) * step - half;
            const int i = z * kCoarse + x;
            for (const auto& s : temple.solids())
                blocked[i] |= s.kind != Solid::Kind::Sculpture && px > s.x0 - .2f && px < s.x1 + .2f && pz > s.z0 - .2f && pz < s.z1 + .2f;
            const bool roofed = std::any_of(site.roofs.begin(), site.roofs.end(), [&](const auto& r) {
                return px > r.x0 && px < r.x1 && pz > r.z0 && pz < r.z1; });
            if (!roofed && !blocked[i] && std::abs(px) < .5f * temple.room().lengthM && std::abs(pz) < .5f * temple.room().widthM) {
                way[i] = 0;
                open.push_back(i);
            }
        }
    for (size_t k = 0; k < open.size(); ++k) {
        const int i = open[k], x = i % kCoarse, z = i / kCoarse;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx, nz = z + dz, n = nz * kCoarse + nx;
                if (nx < 0 || nz < 0 || nx >= kCoarse || nz >= kCoarse || blocked[n]) continue;
                const float far = way[i] + step * std::hypot(static_cast<float>(dx), static_cast<float>(dz));
                if (far < way[n] - 1e-3f) { way[n] = far; open.push_back(n); }
            }
    }
    auto sky = [&](int x, int z) {
        const int i = std::clamp(z, 0, kCoarse - 1) * kCoarse + std::clamp(x, 0, kCoarse - 1);
        return way[i] > 1e8f ? .34f : .34f + .66f * std::exp(-way[i] / 7.f);
    };
    for (int z = 0; z < kCells; ++z)
        for (int x = 0; x < kCells; ++x) {
            const float gx = (x + .5f) * kCoarse / kCells - .5f, gz = (z + .5f) * kCoarse / kCells - .5f;
            const int ix = static_cast<int>(std::floor(gx)), iz = static_cast<int>(std::floor(gz));
            const float fx = gx - ix, fz = gz - iz;
            darken(x, z, 1, glm::mix(glm::mix(sky(ix, iz), sky(ix + 1, iz), fx), glm::mix(sky(ix, iz + 1), sky(ix + 1, iz + 1), fx), fz));
        }
    skylight_.resize(way.size());
    for (int i = 0; i < kCoarse * kCoarse; ++i) skylight_[i] = sky(i % kCoarse, i / kCoarse);
    glGenTextures(1, &groundTex_);
    glBindTexture(GL_TEXTURE_2D, groundTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kCells, kCells, 0, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
    for (GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, side, GL_CLAMP_TO_EDGE);
    for (GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
}

void TempleRenderer::setDaylight(unsigned int program, const char* image, const char* map, const char* roofed, bool roof) const {
    glx::glUniform1i(glx::glGetUniformLocation(program, image), 1);
    glx::glUniform4fv(glx::glGetUniformLocation(program, map), 1, glm::value_ptr(groundMap_));
    glx::glUniform1f(glx::glGetUniformLocation(program, roofed), roof ? 1.f : 0.f);
    glx::glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, groundTex_ ? groundTex_ : waveTex_);
    glx::glActiveTexture(GL_TEXTURE0);
}

void TempleRenderer::freeTargets() {
    auto drop = [](Target& t) {
        if (t.fbo) glx::glDeleteFramebuffers(1, &t.fbo);
        if (t.tex) glDeleteTextures(1, &t.tex);
        t = {};
    };
    drop(flat_);
    for (auto& t : glow_) drop(t);
    if (sceneFbo_) glx::glDeleteFramebuffers(1, &sceneFbo_);
    if (sceneColor_) glx::glDeleteRenderbuffers(1, &sceneColor_);
    if (sceneDepth_) glx::glDeleteRenderbuffers(1, &sceneDepth_);
    sceneFbo_ = sceneColor_ = sceneDepth_ = 0;
    targetW_ = targetH_ = 0;
}

bool TempleRenderer::resizeTargets(int width, int height) {
    if (targetsFailed_) return false;
    if (width == targetW_ && height == targetH_) return true;
    freeTargets();
    const auto complete = [] { return glx::glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE; };
    const int samples = static_cast<int64_t>(width) * height > 5'000'000 ? 2 : 4;
    glx::glGenFramebuffers(1, &sceneFbo_);
    glx::glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo_);
    glx::glGenRenderbuffers(1, &sceneColor_);
    glx::glBindRenderbuffer(GL_RENDERBUFFER, sceneColor_);
    glx::glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA16F, width, height);
    glx::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sceneColor_);
    glx::glGenRenderbuffers(1, &sceneDepth_);
    glx::glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth_);
    glx::glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
    glx::glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, sceneDepth_);
    bool ok = complete();
    auto make = [&](Target& t, int w, int h) {
        t.w = std::max(1, w);
        t.h = std::max(1, h);
        glGenTextures(1, &t.tex);
        glBindTexture(GL_TEXTURE_2D, t.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, t.w, t.h, 0, GL_RGBA, GL_FLOAT, nullptr);
        for (GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, side, GL_CLAMP_TO_EDGE);
        for (GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
        glx::glGenFramebuffers(1, &t.fbo);
        glx::glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glx::glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
        ok = ok && complete();
    };
    make(flat_, width, height);
    for (int i = 0; i < 4; ++i) make(glow_[i], width >> (i < 2 ? 1 : 3), height >> (i < 2 ? 1 : 3));
    glx::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    targetW_ = width;
    targetH_ = height;
    if (!ok) {
        // Old driver: draw straight to the window, without glow.
        std::cerr << "HDR image unavailable. Drawing without glow.\n";
        freeTargets();
        targetsFailed_ = true;
    }
    return ok;
}

void TempleRenderer::finish(int width, int height, const CameraState& camera) {
    glx::glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo_);
    glx::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, flat_.fbo);
    glx::glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glx::glBindVertexArray(lightMesh_.vao); // The screen triangle needs no vertex data
    glx::glActiveTexture(GL_TEXTURE0);

    glx::glUseProgram(blurProg_);
    glx::glUniform1i(glx::glGetUniformLocation(blurProg_, "image"), 0);
    const GLint stride = glx::glGetUniformLocation(blurProg_, "stride");
    const GLint threshold = glx::glGetUniformLocation(blurProg_, "threshold");
    auto blur = [&](const Target& from, const Target& to, float dx, float dy, float cut) {
        glx::glBindFramebuffer(GL_FRAMEBUFFER, to.fbo);
        glViewport(0, 0, to.w, to.h);
        glBindTexture(GL_TEXTURE_2D, from.tex);
        glx::glUniform2f(stride, dx / to.w, dy / to.h);
        glx::glUniform1f(threshold, cut);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    blur(flat_, glow_[1], 1, 0, .82f);
    blur(glow_[1], glow_[0], 0, 1, 0);
    blur(glow_[0], glow_[2], 1, 0, 0);
    for (int pass = 0; pass < 2; ++pass) {
        blur(glow_[2], glow_[3], 0, 1.f + pass, 0);
        blur(glow_[3], glow_[2], 1.f + pass, 0, 0);
    }

    glx::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glx::glUseProgram(finishProg_);
    const char* names[] = {"image", "near", "wide"};
    const unsigned int textures[] = {flat_.tex, glow_[0].tex, glow_[2].tex};
    for (int i = 0; i < 3; ++i) {
        glx::glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glx::glUniform1i(glx::glGetUniformLocation(finishProg_, names[i]), i);
    }
    glx::glUniform1f(glx::glGetUniformLocation(finishProg_, "vignette"), camera.plan ? 0.f : .55f);
    glx::glUniform1f(glx::glGetUniformLocation(finishProg_, "exposure"), exposure_ * (camera.walking || camera.plan ? 1.f : 1.2f));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glx::glActiveTexture(GL_TEXTURE0);
    glx::glBindVertexArray(0);
}

void TempleRenderer::lightQuad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec4 ab, glm::vec4 cd) {
    lightQuad({{a, ab}, {b, ab}, {c, cd}, {d, cd}});
}

void TempleRenderer::lightQuad(const LightVertex (&corner)[4]) {
    for (int i : {0, 1, 2, 0, 2, 3}) light_.push_back(corner[i]);
}

// A flat band that is brightest in the middle and fades to both sides
void TempleRenderer::lightRing(glm::vec3 center, float radius, float width, glm::vec4 color) {
    const int n = std::clamp(static_cast<int>(radius * 14.f), 24, 96);
    const glm::vec4 clear(glm::vec3(color), 0.f);
    auto at = [&](int i, float r) {
        const float a = 2.f * kPi * i / n;
        return center + glm::vec3(std::cos(a), 0, std::sin(a)) * std::max(0.f, r);
    };
    for (int i = 0; i < n; ++i) {
        lightQuad(at(i, radius), at(i + 1, radius), at(i + 1, radius + width), at(i, radius + width), color, clear);
        lightQuad(at(i, radius), at(i + 1, radius), at(i + 1, radius - width), at(i, radius - width), color, clear);
    }
}

void TempleRenderer::addPlayheads(const TempleModel& temple, const TelemetrySnapshot& telemetry,
                                  const LabSettings& lab, float saHz) {
    const auto& view = telemetry.lab;
    if (!view.running || !lab.playing || lab.reader == ReaderMode::Off) return;
    const glm::vec3 center(view.center.x, .05f, view.center.z);
    const glm::vec3 warm(1.f, .80f, .42f);
    const glm::vec4 bright(warm, .55f), faint(warm, 0.f);
    const float tall = std::min(2.6f, .6f * temple.room().heightM);
    const glm::vec3 up(0, tall, 0);
    if (lab.reader == ReaderMode::Radar) {
        const int arms = std::clamp(lab.arms, 1, 8);
        for (int arm = 0; arm < arms; ++arm) {
            const float angle = 2.f * kPi * (view.phase + static_cast<float>(arm) / arms);
            auto tip = [&](float a) { return center + glm::vec3(std::cos(a), 0, std::sin(a)) * view.reach; };
            // The sheet fades in over the first steps, so it never cuts the view at its axis.
            const glm::vec3 near = glm::mix(center, tip(angle), std::min(1.f, 2.2f / view.reach));
            lightQuad({{center, faint}, {near, bright}, {near + up, faint}, {center + up, faint}});
            lightQuad(near, tip(angle), tip(angle) + up, near + up, bright, faint);
            // The trail shows where the arm has just been.
            const float back = (lab.reverse ? 1.f : -1.f) * std::min(.9f, 4.f / arms) / 16.f;
            for (int i = 0; i < 16; ++i) {
                auto fade = [&](int k) { return glm::vec4(warm, .16f * (1.f - k / 16.f)); };
                const glm::vec3 a = tip(angle + back * i), b = tip(angle + back * (i + 1));
                light_.push_back({center, fade(i)});
                light_.push_back({a, fade(i)});
                light_.push_back({b, fade(i + 1)});
            }
        }
    } else if (lab.reader == ReaderMode::Ripple) {
        const float r = view.phase * view.reach;
        auto at = [&](int k, float wider = 0.f) {
            const float a = 2.f * kPi * k / 120;
            return center + glm::vec3(std::cos(a), 0, std::sin(a)) * std::max(0.f, r * rippleEdge(lab.rippleShape, a) + wider);
        };
        for (int i = 0; i < 120; ++i) {
            for (float side : {.35f, -.35f}) lightQuad(at(i), at(i + 1), at(i + 1, side), at(i, side), bright, faint);
            lightQuad(at(i), at(i + 1), at(i + 1) + .45f * up, at(i) + .45f * up, glm::vec4(warm, .34f), faint);
        }
    } else if (lab.reader == ReaderMode::Sweep) {
        const float a = lab.sweepAngle * kPi / 180.f;
        const glm::vec3 along(std::cos(a), 0, std::sin(a)), side(-along.z, 0, along.x);
        float wide = 1.f;
        for (const auto& p : temple.pillars())
            wide = std::max(wide, std::abs(glm::dot(glm::vec3(p.position.x, 0, p.position.z) - center * glm::vec3(1, 0, 1), side)));
        const glm::vec3 mid = center + along * (view.sweepFrom + 2.f * view.reach * view.phase);
        const glm::vec3 l = mid - side * (wide + .8f), r = mid + side * (wide + .8f);
        lightQuad(l, r, r + up, l + up, bright, faint);
        const glm::vec3 trail = along * (lab.reverse ? 2.2f : -2.2f);
        lightQuad(l, r, r + trail, l + trail, glm::vec4(warm, .20f), faint);
    } else if (lab.reader == ReaderMode::Rise) {
        // A ring of light around every pillar at the height of the sheet
        const float y = view.phase * view.reach;
        for (const auto& p : temple.pillars()) {
            if (!(lab.rings >> std::clamp(p.ring - 1, 0, 3) & 1) || y > p.position.y + p.heightM) continue;
            const float r = p.baseRadiusM * 1.45f;
            const glm::vec3 c(p.position.x, y, p.position.z);
            const glm::vec3 corner[] = {{-r, 0, -r}, {r, 0, -r}, {r, 0, r}, {-r, 0, r}};
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 a = c + corner[i], b = c + corner[(i + 1) % 4];
                lightQuad(a, b, c + corner[(i + 1) % 4] * 1.9f, c + corner[i] * 1.9f, glm::vec4(warm, .75f), faint);
                lightQuad(a, b, b - glm::vec3(0, .35f, 0), a - glm::vec3(0, .35f, 0), glm::vec4(warm, .35f), faint);
            }
        }
    } else if (lab.reader == ReaderMode::Carving && view.carvedPillar < static_cast<int>(temple.pillars().size())) {
        const auto& p = temple.pillars()[view.carvedPillar];
        const glm::vec3 foot(p.position.x, 0, p.position.z);
        const float reach = p.baseRadiusM * 1.75f + .1f;
        lightRing(foot + glm::vec3(0, p.heightM * view.phase, 0), reach, .22f, glm::vec4(warm, .95f));
        for (int i = 0; i < view.carvedCount; ++i) {
            const auto& note = view.carved[i];
            float hz = note.pillar < static_cast<int>(telemetry.pillarFreqsHz.size()) ? telemetry.pillarFreqsHz[note.pillar] : saHz;
            if (note.tier >= 0) hz *= p.tiers[note.tier].ratio;
            const float near = std::abs(note.height - view.phase);
            const glm::vec4 c(pitchColor(hz, saHz), .16f + .8f * std::exp(-near * 40.f));
            lightRing(foot + glm::vec3(0, p.heightM * note.height, 0), reach, .05f, c);
        }
    }
}

// Morning sun through the lattice windows of Belur, as thin sheets of lit dust
void TempleRenderer::addSunShafts() {
    const glm::vec3 fall = glm::vec3(-.83f, -.42f, .56f) * 5.2f;
    const glm::vec4 lit(1.f, .78f, .46f, .050f), gone(1.f, .72f, .4f, 0.f);
    for (int bay = -2; bay <= 2; ++bay)
        for (int k = 0; k < 4; ++k) {
            const float at = 4.8f * bay - 1.35f + .9f * k;
            const glm::vec3 a(at, 1.15f, -11.9f), b(at, 3.7f, -11.9f);
            lightQuad(a, b, b + fall, a + fall, lit, gone);
            if (bay == 0) continue; // The door has its own light
            const glm::vec3 c(11.9f, 1.15f, at), d(11.9f, 3.7f, at);
            lightQuad(c, d, d + fall, c + fall, lit, gone);
        }
    const glm::vec4 door(1.f, .84f, .56f, .075f);
    for (int k = -2; k <= 2; ++k) {
        const glm::vec3 a(11.5f, .1f, k * .5f), b(11.5f, 3.f, k * .5f);
        lightQuad(a, b, b + fall * 1.2f, a + fall * 1.2f, door, gone);
    }
}

void TempleRenderer::drawLight(const glm::mat4& vp) {
    if (light_.empty()) return;
    glx::glUseProgram(lightProg_);
    glx::glUniformMatrix4fv(glx::glGetUniformLocation(lightProg_, "vp"), 1, GL_FALSE, glm::value_ptr(vp));
    glx::glBindVertexArray(lightMesh_.vao);
    glx::glBindBuffer(GL_ARRAY_BUFFER, lightMesh_.vbo);
    glx::glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(light_.size() * sizeof(LightVertex)), light_.data(), GL_DYNAMIC_DRAW);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(light_.size()));
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    light_.clear();
}

void TempleRenderer::setLamps(unsigned int program) const {
    glx::glUniform4fv(glx::glGetUniformLocation(program, "lamps[0]"), 16, glm::value_ptr(lamps_[0]));
    glx::glUniform3fv(glx::glGetUniformLocation(program, "lampColors[0]"), 16, glm::value_ptr(lampColors_[0]));
}

void TempleRenderer::render(int fbWidth,
                            int fbHeight,
                            const TempleModel& temple,
                            const TelemetrySnapshot& telemetry,
                            const VerticalWaveField& waveField,
                            int selectedPillarIdx,
                            const CameraState& camera,
                            const LabSettings& lab,
                            float saHz,
                            float timeSec) {
    if (fbWidth <= 0 || fbHeight <= 0) return;

    const bool hdr = resizeTargets(fbWidth, fbHeight);
    glx::glBindFramebuffer(GL_FRAMEBUFFER, hdr ? sceneFbo_ : 0);
    glViewport(0, 0, fbWidth, fbHeight);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (hdr) glClearColor(0, 0, 0, 0); // finish() paints the dusk behind
    else glClearColor(0.055f, 0.052f, 0.068f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const float aspect = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
    glm::mat4 vp = camera.projMatrix(aspect) * camera.viewMatrix();
    glm::vec3 camPos = camera.position();

    // Belur is lit by small openings, so the eye opens up there.
    exposure_ = temple.presetId() == TemplePresetId::Belur42 ? 1.22f
              : temple.presetId() == TemplePresetId::Halebidu125 ? 1.14f
              : 1.0f;
    if (!skylight_.empty() && camera.walking) {
        // Deep inside the halls the eye opens, out in the court it narrows.
        const int n = static_cast<int>(std::lround(std::sqrt(static_cast<float>(skylight_.size()))));
        auto cell = [&](float v, float scale, float offset) { return std::clamp(static_cast<int>((v * scale + offset) * n), 0, n - 1); };
        const float light = skylight_[cell(camPos.z, groundMap_.y, groundMap_.w) * n + cell(camPos.x, groundMap_.x, groundMap_.z)];
        exposure_ = 1.75f - .65f * light;
    }

    // The sixteen loudest pillars become light sources.
    std::vector<std::pair<float, int>> loud;
    for (size_t i = 0; i < telemetry.pillarEnvelopes.size() && i < temple.pillars().size(); ++i)
        if (telemetry.pillarEnvelopes[i] > .004f) loud.push_back({telemetry.pillarEnvelopes[i], static_cast<int>(i)});
    std::sort(loud.rbegin(), loud.rend());
    for (int k = 0; k < 16; ++k) {
        lamps_[k] = {};
        if (k >= static_cast<int>(loud.size())) continue;
        const auto [level, i] = loud[k];
        const auto& p = temple.pillars()[i];
        lamps_[k] = {p.position.x, p.position.z, std::min(1.f, level * 3.f), 0};
        lampColors_[k] = pitchColor(i < static_cast<int>(telemetry.pillarFreqsHz.size()) ? telemetry.pillarFreqsHz[i] : saHz, saHz);
    }

    // 1. Upload live vertical wave amplitudes (64 tiers x numPillars) to GPU texture
    const size_t numPillars = std::min<size_t>(temple.pillars().size(), kMaxPillars);
    for (size_t i = 0; i < numPillars; ++i) {
        const auto& u = waveField.waveAmp(static_cast<int>(i));
        std::copy(u.begin(), u.end(), waveTexBuffer_.begin() + i * kVerticalTiers);
    }
    glx::glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, waveTex_);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kVerticalTiers, static_cast<GLsizei>(numPillars),
                    GL_RED, GL_FLOAT, waveTexBuffer_.data());

    // 2. Draw the site and listener marker
    glx::glUseProgram(basicProg_);
    GLint locVP = glx::glGetUniformLocation(basicProg_, "uViewProj");
    GLint locModel = glx::glGetUniformLocation(basicProg_, "uModel");
    GLint locColor = glx::glGetUniformLocation(basicProg_, "uColor");
    glx::glUniformMatrix4fv(locVP, 1, GL_FALSE, glm::value_ptr(vp));

    glm::mat4 ident(1.0f);
    glx::glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(ident));
    if (temple.presetId() == TemplePresetId::Belur42) {
        glx::glUseProgram(hallProg_);
        glx::glUniformMatrix4fv(glx::glGetUniformLocation(hallProg_,"vp"),1,GL_FALSE,glm::value_ptr(vp));
        glx::glUniform3f(glx::glGetUniformLocation(hallProg_,"eye"),camPos.x,camPos.y,camPos.z);
        GLint base = glx::glGetUniformLocation(hallProg_,"columns[0]");
        for (size_t i=0;i<numPillars && i<42;++i) {
            const auto& p=temple.pillars()[i];
            glx::glUniform3f(base+static_cast<GLint>(i),p.position.x,p.position.z,p.baseRadiusM);
        }
        setLamps(hallProg_);
        glx::glBindVertexArray(ringLineMesh_.vao);
        glDrawArrays(GL_TRIANGLES, 0, camera.walking ? 36 : 6);
    }
    {
        glx::glUseProgram(siteProg_);
        glx::glUniformMatrix4fv(glx::glGetUniformLocation(siteProg_,"vp"),1,GL_FALSE,glm::value_ptr(vp));
        glx::glUniform3f(glx::glGetUniformLocation(siteProg_,"eye"),camPos.x,camPos.y,camPos.z);
        glx::glUniform1i(glx::glGetUniformLocation(siteProg_,"site"),static_cast<int>(temple.presetId()));
        constexpr size_t kPosts=128;
        const size_t shading=groundTex_ ? 0 : std::min(numPillars,kPosts);
        const int extras=std::min(int(kPosts-shading),int(temple.bluestones().size()));
        glx::glUniform1i(glx::glGetUniformLocation(siteProg_,"count"),static_cast<int>(shading)+extras);
        GLint base=glx::glGetUniformLocation(siteProg_,"posts[0]");
        for (size_t i=0;i<shading;++i) {
            const auto& p=temple.pillars()[i];
            glx::glUniform4f(base+static_cast<GLint>(i),p.position.x,p.position.z,p.baseRadiusM,p.heightM);
        }
        for (int j=0;j<extras;++j) {
            const auto& s=temple.bluestones()[j];
            glx::glUniform4f(base+static_cast<GLint>(shading)+j,s.position.x,s.position.z,.4f,s.height);
        }
        setLamps(siteProg_);
        glx::glBindVertexArray(siteMesh_.vao);
        bool showRoof = camera.walking || (temple.presetId()==TemplePresetId::Stonehenge && camera.pitch<1.38f);
        setDaylight(siteProg_,"ground","groundMap","roofed",showRoof);
        glDrawArrays(GL_TRIANGLES,0,showRoof ? siteMesh_.vertexCount : cutawayCount_);
        glx::glUseProgram(basicProg_);
    }

    // Listener / Singer avatar ring at chosen 3D temple position (default: center of 4 pillars)
    if (!camera.walking) {
        glm::vec3 lp(telemetry.listener.pos.x, 0.05f, telemetry.listener.pos.z);
        glm::mat4 lm = glm::translate(glm::mat4(1.0f), lp) * glm::scale(glm::mat4(1.0f), glm::vec3(0.55f));
        glx::glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(lm));
        float pulse = telemetry.micVoiced ? 1.0f : 0.65f;
        glx::glUniform4f(locColor, 0.25f * pulse, 0.95f * pulse, 0.72f * pulse, 0.95f);
        glLineWidth(2.5f);
        glx::glBindVertexArray(ringLineMesh_.vao);
        glDrawArrays(GL_LINE_STRIP, 0, ringLineMesh_.vertexCount);
        glLineWidth(1.0f);
    }

    // 4. Render all 3D Temple Pillars with live vertical sound-wave displacement & glow
    glx::glUseProgram(pillarProg_);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_,"uSite"), static_cast<int>(temple.presetId()));
    glx::glUniformMatrix4fv(glx::glGetUniformLocation(pillarProg_, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
    glx::glUniform3f(glx::glGetUniformLocation(pillarProg_, "uCameraPos"), camPos.x, camPos.y, camPos.z);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_, "uWaveTex"), 0);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_, "uMaxPillars"), kMaxPillars);
    glx::glUniform1f(glx::glGetUniformLocation(pillarProg_, "uWaveScale"), 0.025f);
    setLamps(pillarProg_);
    GLint locPitch = glx::glGetUniformLocation(pillarProg_, "uPitchColor");

    GLint locOrigin = glx::glGetUniformLocation(pillarProg_, "uPillarOrigin");
    GLint locIdx = glx::glGetUniformLocation(pillarProg_, "uPillarIndex");
    GLint locBaseCol = glx::glGetUniformLocation(pillarProg_, "uBaseColor");
    GLint locEnv = glx::glGetUniformLocation(pillarProg_, "uEnvelope");
    GLint locSel = glx::glGetUniformLocation(pillarProg_, "uSelected");
    GLint locSymp = glx::glGetUniformLocation(pillarProg_, "uSympathetic");

    setDaylight(pillarProg_, "uGround", "uGroundMap", "uRoofed", camera.walking);
    const GLint locHeight = glx::glGetUniformLocation(pillarProg_, "uHeight");
    const GLint locTierCount = glx::glGetUniformLocation(pillarProg_, "uTierCount");
    const GLint locTiers = glx::glGetUniformLocation(pillarProg_, "uTiers[0]");
    const GLint locTierLight = glx::glGetUniformLocation(pillarProg_, "uTierLight[0]");

    const auto& pillars = temple.pillars();
    std::vector<char> answers(pillars.size(), 0), alone(pillars.size(), 0), calm(pillars.size(), 0);
    for (int i : telemetry.sympatheticallyExcitedPillars)
        if (i >= 0 && i < static_cast<int>(pillars.size())) answers[i] = 1;
    for (const auto& t : telemetry.ringingTiers)
        if (t.pillar < static_cast<int>(pillars.size())) {
            alone[t.pillar] = 1;
            calm[t.pillar] |= t.level > .04f;
        }
    const glm::mat4 rows = glm::transpose(vp);
    const glm::vec4 sides[] = {rows[3] + rows[0], rows[3] - rows[0], rows[3] + rows[1], rows[3] - rows[1], rows[3] + rows[2]};
    int shownLook = -1;
    bool tierLit = true; // The uniforms start with whatever the last frame left
    for (size_t i = 0; i < lookOf_.size() && i < pillars.size(); ++i) {
        const auto& p = pillars[i];
        const glm::vec3 middle(p.position.x, p.position.y + .5f * p.heightM, p.position.z);
        const float size = .5f * p.heightM + 2.f * p.baseRadiusM;
        if (std::any_of(std::begin(sides), std::end(sides), [&](const glm::vec4& s) {
                return glm::dot(s, glm::vec4(middle, 1)) < -size * glm::length(glm::vec3(s)); })) continue;
        glx::glUniform3f(locOrigin, p.position.x, p.position.y, p.position.z);
        glx::glUniform1i(locIdx, static_cast<int>(i));
        if (lookOf_[i] != shownLook) {
            shownLook = lookOf_[i];
            std::array<glm::vec4, kMaxTiers> tiers{};
            const auto outline = pillarOutline(p, temple.presetId());
            for (int t = 0; t < p.tierCount; ++t) {
                const auto course = std::find_if(outline.begin(), outline.end(), [&](const Course& c) { return c.h > p.tiers[t].middle(); });
                tiers[t] = {p.tiers[t].low, p.tiers[t].high, p.tiers[t].width, course == outline.end() ? 0 : course->sides};
            }
            glx::glUniform4fv(locTiers, kMaxTiers, glm::value_ptr(tiers[0]));
            glx::glUniform1i(locTierCount, p.tierCount);
            glx::glUniform1f(locHeight, p.heightM);
        }
        if (alone[i] || tierLit) {
            std::array<glm::vec4, kMaxTiers> glow{};
            for (const auto& t : telemetry.ringingTiers)
                if (t.pillar == static_cast<int>(i))
                    glow[t.tier] = {pitchColor(telemetry.pillarFreqsHz[i] * p.tiers[t.tier].ratio, saHz),
                                    std::max(glow[t.tier].a, std::min(1.f, t.level * 4.f))};
            glx::glUniform4fv(locTierLight, kMaxTiers, glm::value_ptr(glow[0]));
            tierLit = alone[i];
        }

        // Subtle stone color coding by architectural ring (central dome pillars warmer carved soapstone)
        if (p.ring == 4)      glx::glUniform3f(locBaseCol, 0.54f, 0.46f, 0.36f);
        else if (p.ring == 3) glx::glUniform3f(locBaseCol, 0.46f, 0.42f, 0.37f);
        else if (p.ring == 2) glx::glUniform3f(locBaseCol, 0.40f, 0.39f, 0.37f);
        else                  glx::glUniform3f(locBaseCol, 0.35f, 0.35f, 0.36f);

        // The tiers glow by themselves. Then the rest of the pillar stays calmer.
        float env = (i < telemetry.pillarEnvelopes.size()) ? telemetry.pillarEnvelopes[i] : 0.0f;
        if (calm[i]) env *= .25f;
        glx::glUniform1f(locEnv, std::clamp(env * 3.5f, 0.0f, 1.0f));
        glx::glUniform1f(locSel, (static_cast<int>(i) == selectedPillarIdx) ? 1.0f : 0.0f);
        glx::glUniform1f(locSymp, answers[i] ? 1.0f : 0.0f);
        const glm::vec3 tint = pitchColor(i < telemetry.pillarFreqsHz.size() ? telemetry.pillarFreqsHz[i] : saHz, saHz);
        glx::glUniform3f(locPitch, tint.r, tint.g, tint.b);

        const auto& look = looks_[lookOf_[i]];
        const auto& mesh = look.coarse.vao && glm::length(middle - camPos) > 30.f ? look.coarse : look.fine;
        glx::glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }

    // 5. Render 3D Vertical Sound-Wave Signal-Strength Ribbon alongside the selected pillar
    if (!camera.walking && selectedPillarIdx >= 0 && selectedPillarIdx < static_cast<int>(pillars.size())) {
        const auto& sp = pillars[selectedPillarIdx];
        const auto& amp = waveField.waveAmp(selectedPillarIdx);
        std::vector<float> ribbonPts(kVerticalTiers * 3);
        glm::vec3 toCam = glm::normalize(glm::vec3(camPos.x - sp.position.x, 0.0f, camPos.z - sp.position.z));
        glm::vec3 tangent(-toCam.z, 0.0f, toCam.x);

        for (int y = 0; y < kVerticalTiers; ++y) {
            float h = (static_cast<float>(y) / static_cast<float>(kVerticalTiers - 1)) * sp.heightM;
            float disp = amp[y] * 0.85f;
            glm::vec3 pt = glm::vec3(sp.position.x, h, sp.position.z) +
                           toCam * (sp.baseRadiusM + 0.35f) + tangent * disp;
            ribbonPts[y * 3 + 0] = pt.x;
            ribbonPts[y * 3 + 1] = pt.y;
            ribbonPts[y * 3 + 2] = pt.z;
        }

        glx::glUseProgram(basicProg_);
        glx::glUniformMatrix4fv(locVP, 1, GL_FALSE, glm::value_ptr(vp));
        glx::glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(ident));
        glx::glUniform4f(locColor, 1.0f, 0.90f, 0.38f, 0.98f);
        glx::glBindVertexArray(ribbonMesh_.vao);
        glx::glBindBuffer(GL_ARRAY_BUFFER, ribbonMesh_.vbo);
        glx::glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(ribbonPts.size() * sizeof(float)), ribbonPts.data());
        glLineWidth(3.0f);
        glDrawArrays(GL_LINE_STRIP, 0, ribbonMesh_.vertexCount);
        glLineWidth(1.0f);
    }

    // 6. Light in the air, last because it covers nothing: wavefronts in the color of
    // their note, the playhead of the music lab, sun shafts and dust
    const bool indoors = camera.walking && temple.presetId() != TemplePresetId::ElCastillo &&
                         temple.presetId() != TemplePresetId::Stonehenge;
    if (indoors && temple.presetId() == TemplePresetId::Belur42) addSunShafts();
    for (const auto& wf : telemetry.activeWavefronts) {
        const float age = static_cast<float>(telemetry.audioTimeSec - wf.startTimeSec);
        if (age < 0.0f || age > 3.2f) continue;
        // Slowed down from 343 m/s so that a wave can be seen crossing the hall
        const float left = 1.0f - age / 3.2f;
        const float alpha = std::clamp(left * left * wf.amplitude * .62f, 0.0f, .8f);
        const glm::vec3 c = wf.pillarId < 0 ? glm::vec3(.30f, .96f, .75f) : pitchColor(wf.freqHz, saHz);
        lightRing({wf.origin.x, .045f, wf.origin.z}, .45f + age * 7.5f, .10f + .13f * age, glm::vec4(c, alpha));
    }
    addPlayheads(temple, telemetry, lab, saHz);
    drawLight(vp);
    if (indoors) {
        glEnable(GL_PROGRAM_POINT_SIZE);
        glx::glUseProgram(dustProg_);
        glx::glUniformMatrix4fv(glx::glGetUniformLocation(dustProg_, "vp"), 1, GL_FALSE, glm::value_ptr(vp));
        glx::glUniform3f(glx::glGetUniformLocation(dustProg_, "eye"), camPos.x, camPos.y, camPos.z);
        glx::glUniform1f(glx::glGetUniformLocation(dustProg_, "time"), timeSec);
        glx::glBindVertexArray(lightMesh_.vao);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glDrawArrays(GL_POINTS, 0, 420);
        glDepthMask(GL_TRUE);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    glx::glBindVertexArray(0);
    if (hdr) finish(fbWidth, fbHeight, camera);
}

int TempleRenderer::pickPillar(double mouseX, double mouseY, int winW, int winH,
                               const TempleModel& temple, const CameraState& camera, float* height) const {
    if (winW <= 0 || winH <= 0) return -1;
    float nx = (2.0f * static_cast<float>(mouseX) / static_cast<float>(winW)) - 1.0f;
    float ny = 1.0f - (2.0f * static_cast<float>(mouseY) / static_cast<float>(winH));

    glm::mat4 invVP = glm::inverse(camera.projMatrix(static_cast<float>(winW) / static_cast<float>(winH)) * camera.viewMatrix());
    glm::vec4 nearPt = invVP * glm::vec4(nx, ny, -1.0f, 1.0f);
    glm::vec4 farPt  = invVP * glm::vec4(nx, ny,  1.0f, 1.0f);
    nearPt /= nearPt.w;
    farPt /= farPt.w;

    glm::vec3 ro = glm::vec3(nearPt);
    glm::vec3 rd = glm::normalize(glm::vec3(farPt - nearPt));

    int bestIdx = -1;
    float bestT = 1e9f, bestHeight = 0.f;
    const auto& pillars = temple.pillars();
    for (size_t i = 0; i < pillars.size(); ++i) {
        // Ray vs vertical cylinder test
        glm::vec2 oc(ro.x - pillars[i].position.x, ro.z - pillars[i].position.z);
        glm::vec2 d(rd.x, rd.z);
        float a = glm::dot(d, d);
        if (rd.y < -.001f) {
            float t=(pillars[i].heightM-ro.y)/rd.y;
            float radius=pillars[i].baseRadiusM*1.72f;
            if (t>0 && t<bestT && glm::length(oc+d*t)<radius) {
                bestT=t;
                bestHeight=1.f;
                bestIdx=static_cast<int>(i);
            }
        }
        if (a < 1e-6f) continue;
        float b = 2.0f * glm::dot(oc, d);
        float r = pillars[i].baseRadiusM * 1.35f;
        float c = glm::dot(oc, oc) - r * r;
        float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) continue;
        float t = (-b - std::sqrt(disc)) / (2.0f * a);
        if (t > 0.1f && t < bestT) {
            float hitY = ro.y + t * rd.y;
            if (hitY >= 0.0f && hitY <= pillars[i].heightM) {
                bestT = t;
                bestHeight = hitY / pillars[i].heightM;
                bestIdx = static_cast<int>(i);
            }
        }
    }
    // A wall in front hides the pillars behind it.
    for (const auto& s : temple.solids()) {
        float from = 0.f, to = bestT;
        const float low[] = {s.x0, 0.f, s.z0}, high[] = {s.x1, s.height, s.z1};
        for (int k = 0; k < 3; ++k) {
            const float a = (low[k] - ro[k]) / rd[k], b = (high[k] - ro[k]) / rd[k];
            from = std::max(from, std::min(a, b));
            to = std::min(to, std::max(a, b));
        }
        if (s.kind != Solid::Kind::Sculpture && from > 0.f && from < to) return -1;
    }
    if (height) *height = bestHeight;
    return bestIdx;
}

bool TempleRenderer::pickFloorPoint(double mouseX, double mouseY, int winW, int winH,
                                    const CameraState& camera, Vec3& outPoint) const {
    if (winW <= 0 || winH <= 0) return false;
    float nx = (2.0f * static_cast<float>(mouseX) / static_cast<float>(winW)) - 1.0f;
    float ny = 1.0f - (2.0f * static_cast<float>(mouseY) / static_cast<float>(winH));
    glm::mat4 invVP = glm::inverse(camera.projMatrix(static_cast<float>(winW) / static_cast<float>(winH)) * camera.viewMatrix());
    glm::vec4 nearPt = invVP * glm::vec4(nx, ny, -1.0f, 1.0f);
    glm::vec4 farPt  = invVP * glm::vec4(nx, ny,  1.0f, 1.0f);
    nearPt /= nearPt.w;
    farPt /= farPt.w;

    glm::vec3 ro = glm::vec3(nearPt);
    glm::vec3 rd = glm::normalize(glm::vec3(farPt - nearPt));
    if (std::abs(rd.y) < 1e-4f) return false;
    float t = -ro.y / rd.y;
    if (t <= 0.0f) return false;
    glm::vec3 hit = ro + t * rd;
    outPoint = {hit.x, 1.6f, hit.z};
    return true;
}

bool TempleRenderer::saveFramebufferPng(const std::filesystem::path& path, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    // Flip vertically for PNG top-down layout
    std::vector<unsigned char> flipped(pixels.size());
    const size_t rowBytes = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y) {
        std::copy(pixels.begin() + static_cast<size_t>(height - 1 - y) * rowBytes,
                  pixels.begin() + static_cast<size_t>(height - y) * rowBytes,
                  flipped.begin() + static_cast<size_t>(y) * rowBytes);
    }
    return stbi_write_png(path.string().c_str(), width, height, 4, flipped.data(), width * 4) != 0;
}

} // namespace temple
