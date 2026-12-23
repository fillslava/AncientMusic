#include "render/TempleRenderer.h"
#include "render/Shaders.h"
#include "render/Architecture.h"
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
    return siteProg_ != 0 && hallProg_ != 0 && pillarProg_ != 0 && basicProg_ != 0;
}

void TempleRenderer::destroyMeshes() {
    auto freeMesh = [](MeshGpu& m) {
        if (m.ebo) glx::glDeleteBuffers(1, &m.ebo);
        if (m.vbo) glx::glDeleteBuffers(1, &m.vbo);
        if (m.vao) glx::glDeleteVertexArrays(1, &m.vao);
        m = MeshGpu{};
    };
    for (auto& m : pillarMeshes_) freeMesh(m);
    pillarMeshes_.clear();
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
    if (waveTex_) { glDeleteTextures(1, &waveTex_); waveTex_ = 0; }
    if (siteProg_) { glx::glDeleteProgram(siteProg_); siteProg_ = 0; }
    if (hallProg_) { glx::glDeleteProgram(hallProg_); hallProg_ = 0; }
    if (pillarProg_) { glx::glDeleteProgram(pillarProg_); pillarProg_ = 0; }
    if (basicProg_) { glx::glDeleteProgram(basicProg_); basicProg_ = 0; }
}

TempleRenderer::MeshGpu TempleRenderer::buildPillarMesh(const PillarSpec& spec, TemplePresetId site) {
    const bool hoysala = site==TemplePresetId::Belur42 || site==TemplePresetId::Halebidu125;
    const bool sarsen = site==TemplePresetId::Stonehenge;
    // A profile independent of the 64 audio tiers lets thin fillets cast crisp highlights.
    struct Course { float h, r; int sides; };
    std::vector<Course> profile;
    const bool central = spec.ring == 4;
    int shaft = central ? 0 : (spec.symmetryFold >= 16 ? -16 : spec.symmetryFold);
    if (hoysala) {
        if (site==TemplePresetId::Halebidu125 && spec.symmetryFold==16) shaft=8;
        profile = {{0,1.46f,4},{.028f,1.46f,4},{.035f,1.38f,4},{.045f,1.38f,4},
            {.051f,1.23f,4},{.066f,1.31f,4},{.074f,1.31f,4},{.083f,1.14f,4},
            {.095f,1.14f,4},{.106f,1.04f,4},{.22f,1.04f,4},{.228f,1.14f,4},
            {.239f,1.14f,4},{.25f,1.24f,8},{.26f,1.24f,8},{.269f,1.15f,8},
            {.279f,1.2f,8},{.289f,1.2f,8},{.30f,1.03f,0},{.305f,1.03f,0},
            {.31f,1.14f,0},{.323f,1.16f,0},{.332f,1.09f,0},{.341f,.99f,0},
            {.347f,1.07f,0},{.356f,1.07f,0},{.362f,.96f,shaft}};
        auto fillets = [&](float h, int n, float r) {
            for (int j=0; j<n; ++j, h+=.013f) {
                profile.push_back({h,r,0});
                profile.push_back({h+.003f,r+.105f,0});
                profile.push_back({h+.009f,r+.105f,0});
                profile.push_back({h+.012f,r,0});
            }
        };
        // Turned mirror bands, recessed neck, bell capital, petal corbel and square abacus.
        for(int i=1;i<=12;++i) {
            float u = i/12.f;
            profile.push_back({.362f+.175f*u, .96f-.15f*u-.04f*std::sin(kPi*u),shaft});
        }
        fillets(.541f,3,.85f);
        profile.insert(profile.end(), {{.586f,.84f,shaft},{.652f,.79f,shaft},{.659f,.87f,0}});
        fillets(.665f,central ? 6 : 4,.86f);
        profile.insert(profile.end(), {{.748f,.82f,0},{.764f,.76f,0},{.783f,.76f,0},
            {.791f,.83f,0},{.798f,.98f,0},{.808f,1.13f,0},{.823f,1.26f,0},
            {.837f,1.31f,0},{.851f,1.31f,0},{.857f,1.18f,0},{.862f,1.33f,0},
            {.874f,1.33f,0},{.88f,1.13f,0},{.892f,1.12f,-16},{.927f,1.51f,-16},
            {.936f,1.54f,8},{.942f,1.54f,8},{.95f,1.36f,4},{.972f,1.64f,4},
            {.986f,1.64f,4},{.99f,1.74f,4},{1.f,1.74f,4},{1.f,0.f,4}});
    } else if (sarsen) {
        profile={{0,1.03f,4},{.09f,1.04f,4},{.36f,1,4},{.66f,1.01f,4},
                 {.88f,.95f,4},{.976f,.96f,4},{1,.82f,4},{1,0,4}};
    } else if (site==TemplePresetId::ElCastillo) {
        profile={{0,1.55f,4},{.16f,1.55f,4},{.17f,1.35f,4},{.29f,1.35f,4},
            {.31f,1.07f,4},{.76f,.91f,4},{.78f,1.18f,4},{.85f,1.18f,4},
            {.86f,1.28f,4},{.99f,1.28f,4},{1,1.22f,4},{1,0,4}};
    } else {
        const int shape = central ? 8 : spec.id==17 ? 4 : 0;
        profile={{0,1.31f,4},{.035f,1.31f,4},{.04f,1.19f,4},{.055f,1.19f,4},
            {.071f,1.05f,shape},{.085f,1.12f,shape},{.096f,1,shape},{.878f,.91f,shape},
            {.886f,1,shape},{.895f,.98f,shape},{.912f,.98f,-16},{.967f,1.27f,-16},
            {.976f,1.32f,4},{1,1.32f,4},{1,0,4}};
    }
    struct Vert { float px, py, pz, nx, ny, nz, hNorm; };
    std::vector<Vert> verts;
    std::vector<unsigned int> indices;
    const int steps = site==TemplePresetId::Belur42 ? 128 : sarsen ? 32 : 64;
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
    pillarMeshes_.reserve(pillars.size());
    for (const auto& p : pillars) {
        pillarMeshes_.push_back(buildPillarMesh(p, temple.presetId()));
    }
    auto site = buildArchitecture(temple);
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

void TempleRenderer::render(int fbWidth,
                            int fbHeight,
                            const TempleModel& temple,
                            const TelemetrySnapshot& telemetry,
                            const VerticalWaveField& waveField,
                            int selectedPillarIdx,
                            const CameraState& camera) {
    if (fbWidth <= 0 || fbHeight <= 0) return;

    glViewport(0, 0, fbWidth, fbHeight);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClearColor(0.055f, 0.052f, 0.068f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const float aspect = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
    glm::mat4 vp = camera.projMatrix(aspect) * camera.viewMatrix();
    glm::vec3 camPos = camera.position();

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
        glx::glBindVertexArray(ringLineMesh_.vao);
        glDrawArrays(GL_TRIANGLES, 0, camera.walking ? 36 : 6);
        glx::glUseProgram(basicProg_);
    } else {
        glx::glUseProgram(siteProg_);
        glx::glUniformMatrix4fv(glx::glGetUniformLocation(siteProg_,"vp"),1,GL_FALSE,glm::value_ptr(vp));
        glx::glUniform3f(glx::glGetUniformLocation(siteProg_,"eye"),camPos.x,camPos.y,camPos.z);
        glx::glUniform1i(glx::glGetUniformLocation(siteProg_,"site"),static_cast<int>(temple.presetId()));
        const int extras=std::min(int(kMaxPillars-numPillars),int(temple.bluestones().size()));
        glx::glUniform1i(glx::glGetUniformLocation(siteProg_,"count"),static_cast<int>(numPillars)+extras);
        GLint base=glx::glGetUniformLocation(siteProg_,"posts[0]");
        for (size_t i=0;i<numPillars;++i) {
            const auto& p=temple.pillars()[i];
            glx::glUniform4f(base+static_cast<GLint>(i),p.position.x,p.position.z,p.baseRadiusM,p.heightM);
        }
        for (int j=0;j<extras;++j) {
            const auto& s=temple.bluestones()[j];
            glx::glUniform4f(base+static_cast<GLint>(numPillars)+j,s.position.x,s.position.z,.4f,s.height);
        }
        glx::glBindVertexArray(siteMesh_.vao);
        bool showRoof = camera.walking || (temple.presetId()==TemplePresetId::Stonehenge && camera.pitch<1.38f);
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

    // 3. Expanding 3D acoustic wavefront rings traveling across the temple floor
    glx::glBindVertexArray(ringLineMesh_.vao);
    for (const auto& wf : telemetry.activeWavefronts) {
        float age = static_cast<float>(telemetry.audioTimeSec - wf.startTimeSec);
        if (age < 0.0f || age > 3.2f) continue;
        // Visual propagation velocity scaled so sound crossing a 24m hall is clearly visible (~7.5 m/s visual)
        float radius = 0.45f + age * 7.5f;
        float alpha = std::clamp((1.0f - age / 3.2f) * wf.amplitude * 0.75f, 0.0f, 0.85f);
        glm::mat4 rm = glm::translate(glm::mat4(1.0f), glm::vec3(wf.origin.x, 0.04f, wf.origin.z)) *
                       glm::scale(glm::mat4(1.0f), glm::vec3(radius, 1.0f, radius));
        glx::glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(rm));
        if (wf.pillarId < 0) {
            glx::glUniform4f(locColor, 0.30f, 0.96f, 0.75f, alpha); // Singer voice wave
        } else {
            glx::glUniform4f(locColor, 1.0f, 0.78f, 0.32f, alpha);  // Pillar resonance wave
        }
        glDrawArrays(GL_LINE_STRIP, 0, ringLineMesh_.vertexCount);
    }

    // 4. Render all 3D Temple Pillars with live vertical sound-wave displacement & glow
    glx::glUseProgram(pillarProg_);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_,"uSite"), static_cast<int>(temple.presetId()));
    glx::glUniformMatrix4fv(glx::glGetUniformLocation(pillarProg_, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
    glx::glUniform3f(glx::glGetUniformLocation(pillarProg_, "uCameraPos"), camPos.x, camPos.y, camPos.z);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_, "uWaveTex"), 0);
    glx::glUniform1i(glx::glGetUniformLocation(pillarProg_, "uMaxPillars"), kMaxPillars);
    glx::glUniform1f(glx::glGetUniformLocation(pillarProg_, "uWaveScale"), 0.025f);

    GLint locOrigin = glx::glGetUniformLocation(pillarProg_, "uPillarOrigin");
    GLint locIdx = glx::glGetUniformLocation(pillarProg_, "uPillarIndex");
    GLint locBaseCol = glx::glGetUniformLocation(pillarProg_, "uBaseColor");
    GLint locEnv = glx::glGetUniformLocation(pillarProg_, "uEnvelope");
    GLint locSel = glx::glGetUniformLocation(pillarProg_, "uSelected");
    GLint locSymp = glx::glGetUniformLocation(pillarProg_, "uSympathetic");

    const auto& pillars = temple.pillars();
    for (size_t i = 0; i < pillarMeshes_.size() && i < pillars.size(); ++i) {
        const auto& p = pillars[i];
        glx::glUniform3f(locOrigin, p.position.x, p.position.y, p.position.z);
        glx::glUniform1i(locIdx, static_cast<int>(i));

        // Subtle stone color coding by architectural ring (central dome pillars warmer carved soapstone)
        if (p.ring == 4)      glx::glUniform3f(locBaseCol, 0.54f, 0.46f, 0.36f);
        else if (p.ring == 3) glx::glUniform3f(locBaseCol, 0.46f, 0.42f, 0.37f);
        else if (p.ring == 2) glx::glUniform3f(locBaseCol, 0.40f, 0.39f, 0.37f);
        else                  glx::glUniform3f(locBaseCol, 0.35f, 0.35f, 0.36f);

        float env = (i < telemetry.pillarEnvelopes.size()) ? telemetry.pillarEnvelopes[i] : 0.0f;
        bool isSymp = std::find(telemetry.sympatheticallyExcitedPillars.begin(),
                                telemetry.sympatheticallyExcitedPillars.end(),
                                static_cast<int>(i)) != telemetry.sympatheticallyExcitedPillars.end();

        glx::glUniform1f(locEnv, std::clamp(env * 3.5f, 0.0f, 1.0f));
        glx::glUniform1f(locSel, (static_cast<int>(i) == selectedPillarIdx) ? 1.0f : 0.0f);
        glx::glUniform1f(locSymp, isSymp ? 1.0f : 0.0f);

        glx::glBindVertexArray(pillarMeshes_[i].vao);
        glDrawElements(GL_TRIANGLES, pillarMeshes_[i].indexCount, GL_UNSIGNED_INT, nullptr);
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

    glx::glBindVertexArray(0);
}

int TempleRenderer::pickPillar(double mouseX, double mouseY, int winW, int winH,
                               const TempleModel& temple, const CameraState& camera) const {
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
    float bestT = 1e9f;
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
                bestIdx = static_cast<int>(i);
            }
        }
    }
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
