#include "core/TempleModel.h"
#include "core/TuningSystem.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#endif

namespace temple {

namespace {
constexpr float kPi = 3.14159265358979323846f;

std::filesystem::path executableDir() {
#ifdef _WIN32
    wchar_t file[32768];
    DWORD length = GetModuleFileNameW(nullptr, file, DWORD(std::size(file)));
    if (length && length < std::size(file)) return std::filesystem::path(file).parent_path();
#endif
    return {};
}
} // namespace

std::filesystem::path TempleModel::resolveDataDir(const std::filesystem::path& hint) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates = {
        hint,
        fs::current_path() / "data",
        fs::current_path().parent_path() / "data",
        executableDir().parent_path() / "data",
        executableDir() / "data"
    };
    for (const auto& c : candidates) {
        if (!c.empty() && fs::exists(c / "belur-42-pillars.json")) {
            return c;
        }
    }
    return hint;
}

void TempleModel::populateMoldingProfile(PillarSpec& p) {
    // Sculpt realistic Hoysala / ancient temple vertical molding profile w(y) in [0..63]
    // Plinth base (0..10), tapered & lathe-turned kalasha/bell rings (11..52), capital abacus (53..63)
    const float baseR = p.baseRadiusM;
    const float foldFactor = (p.symmetryFold >= 64) ? 0.14f :
                             (p.symmetryFold >= 16) ? 0.11f :
                             (p.symmetryFold == 8)  ? 0.08f : 0.06f;

    for (int i = 0; i < kVerticalTiers; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(kVerticalTiers - 1);
        float r = baseR;

        if (t < 0.14f) {
            // Square/stepped plinth base
            float u = t / 0.14f;
            r = baseR * (1.28f - 0.22f * u + 0.05f * std::sin(u * kPi * 3.0f));
        } else if (t > 0.86f) {
            // Flared capital + bracket abacus
            float u = (t - 0.86f) / 0.14f;
            r = baseR * (0.96f + 0.34f * u + 0.06f * std::sin(u * kPi * 2.0f));
        } else {
            // Main shaft: bell/vase (kalasha) lathe-turned rings
            float u = (t - 0.14f) / 0.72f;
            float bellCurve = 1.0f + 0.16f * std::sin(u * kPi) - 0.08f * std::cos(u * kPi * 2.0f);
            float rings = foldFactor * std::sin(u * kPi * 10.0f) + 0.04f * std::cos(u * kPi * 22.0f);
            if (p.shape.find("Narasimha") != std::string::npos) {
                rings += 0.09f * std::sin(u * kPi * 16.0f);
            } else if (p.shape.find("Central") != std::string::npos) {
                bellCurve += 0.10f * std::sin(u * kPi * 3.0f);
            }
            r = baseR * (bellCurve + rings);
        }

        p.profileRadius[i] = std::max(0.12f, r);
    }
}

bool TempleModel::loadPreset(TemplePresetId preset, const std::filesystem::path& dataDir) {
    presetId_ = preset;
    pillars_.clear();
    bluestones_.clear();
    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

    switch (preset) {
        case TemplePresetId::Belur42:
            return buildBelur42(resolveDataDir(dataDir));
        case TemplePresetId::Halebidu125:
            buildHalebidu125();
            return true;
        case TemplePresetId::ElCastillo:
            buildElCastillo();
            return true;
        case TemplePresetId::Stonehenge:
            buildStonehenge();
            return true;
        case TemplePresetId::Suleymaniye:
            buildSuleymaniye();
            return true;
    }
    return false;
}

bool TempleModel::buildBelur42(const std::filesystem::path& dataDir) {
    name_ = "Chennakeshava Temple (Belur)";
    location_ = "Belur, Karnataka, India (1117 CE)";

    room_ = RoomGeometry{};
    room_.lengthM = 24.0f;
    room_.widthM = 24.0f;
    room_.heightM = 4.8f;
    room_.hasDome = true;
    room_.domeRadiusM = 1.5f;   // 3.0 m diameter lotus dome
    room_.domeDepthM = 1.8f;    // 6 ft deep
    room_.domeCenter = {0.0f, 4.8f, 0.0f};
    room_.octaveAbsorption = {0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    room_.targetRT60 = 2.6f;
    room_.enableBraggChirp = false;
    room_.enableHelmholtzJars = false;
    room_.openAir = false;

    // Default main listener: exact center of the 4 central pillars (under the lotus dome)
    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

    std::ifstream f(dataDir / "belur-42-pillars.json");
    if (!f.is_open()) {
        return false;
    }

    nlohmann::json j;
    f >> j;

    if (!j.contains("pillars") || !j["pillars"].is_array()) {
        return false;
    }

    // Group pillars by ring for architectural placement
    std::vector<PillarSpec> ring1, ring2, ring3, ring4;
    for (const auto& jp : j["pillars"]) {
        PillarSpec p;
        p.id = jp.value("id", 1);
        p.ring = jp.value("ring", 1);
        p.ringName = jp.value("ring_name", "");
        p.shape = jp.value("shape", "Octagon");
        p.symmetryFold = jp.value("symmetry_fold", 8);
        p.noteAt440 = jp.value("note", "A2");
        p.baseHzAt440 = jp.value("measured_hz_cited", jp.value("approx_hz", 110.0f));
        p.heightM = (p.ring == 4) ? 4.8f : 4.5f;
        // Inverse-width scaling: lower frequency = physically wider pillar shaft
        p.baseRadiusM = std::clamp(38.0f / std::max(p.baseHzAt440, 50.0f), 0.22f, 0.56f);
        p.instrument = InstrumentType::ModalBell;
        populateMoldingProfile(p);

        if (p.ring == 1) ring1.push_back(p);
        else if (p.ring == 2) ring2.push_back(p);
        else if (p.ring == 3) ring3.push_back(p);
        else ring4.push_back(p);
    }

    // Place Ring 4 (4 Central Pillars, IDs 39-42) symmetrically around (0,0,0)
    // Listener at (0, 1.6, 0) is equidistant from all 4 central pillars (d_horiz = sqrt(2.4^2 + 2.4^2) = 3.394m)
    const Vec3 ring4Coords[4] = {
        { 2.4f, 0.0f,  2.4f},
        {-2.4f, 0.0f,  2.4f},
        {-2.4f, 0.0f, -2.4f},
        { 2.4f, 0.0f, -2.4f}
    };
    for (size_t i = 0; i < ring4.size(); ++i) {
        ring4[i].position = ring4Coords[i % 4];
    }

    // Place Ring 3 (8 pillars around the dome) on a square-octagonal ring at radius ~5.4m
    for (size_t i = 0; i < ring3.size(); ++i) {
        float angle = (static_cast<float>(i) / static_cast<float>(ring3.size())) * 2.0f * kPi;
        float r = 5.4f;
        ring3[i].position = {r * std::cos(angle), 0.0f, r * std::sin(angle)};
    }

    // Place Ring 2 (16 aisle pillars) clockwise from East (+X) at radius ~8.4m
    for (size_t i = 0; i < ring2.size(); ++i) {
        float angle = (static_cast<float>(i) / static_cast<float>(ring2.size())) * 2.0f * kPi;
        float r = 8.4f;
        ring2[i].position = {r * std::cos(angle), 0.0f, r * std::sin(angle)};
    }

    // Place Ring 1 (14 outer wall pillars) clockwise from East entrance (+X) at radius ~10.8m
    for (size_t i = 0; i < ring1.size(); ++i) {
        // Leave slight doorway opening at angle = 0 (+X East door)
        float angle = ((static_cast<float>(i) + 0.5f) / static_cast<float>(ring1.size())) * 2.0f * kPi;
        float r = 10.8f;
        ring1[i].position = {r * std::cos(angle), 0.0f, r * std::sin(angle)};
    }

    // Recombine in canonical pillar ID order (1..42)
    pillars_.insert(pillars_.end(), ring1.begin(), ring1.end());
    pillars_.insert(pillars_.end(), ring2.begin(), ring2.end());
    pillars_.insert(pillars_.end(), ring3.begin(), ring3.end());
    pillars_.insert(pillars_.end(), ring4.begin(), ring4.end());
    std::sort(pillars_.begin(), pillars_.end(), [](const PillarSpec& a, const PillarSpec& b) {
        return a.id < b.id;
    });

    return pillars_.size() == 42;
}

void TempleModel::buildHalebidu125() {
    name_ = "Hoysaleswara Twin Temple (Halebidu)";
    location_ = "Halebidu, Karnataka, India (c. 1121 CE)";

    room_ = RoomGeometry{};
    room_.lengthM = 44.0f;
    room_.widthM = 40.0f;
    room_.heightM = 4.9f;
    room_.hasDome = true;
    room_.mirrorDomeAcrossZ = true;
    room_.domeRadiusM = 2.6f;
    room_.domeDepthM = 1.8f;
    room_.domeCenter = {-8.0f, 4.9f, 9.0f};
    room_.octaveAbsorption = {0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    room_.targetRT60 = 2.9f;
    defaultListener_ = ListenerPose{{-8.0f, 1.6f, 9.0f}, 0.0f, 0.0f};

    // Keep the original 24 tunings and score/MCP IDs as the first of each group.
    struct VoiceDef { const char* shape; int fold; float hz; const char* note; int ring; const char* rname; };
    const VoiceDef defs[24] = {
        {"Srikara Grand Round", 0,  355.0f, "F4",  4, "south dome"},
        {"Srikara Grand Round", 0,  355.0f, "F4",  4, "south dome"},
        {"Srikara Grand Round", 0,  355.0f, "F4",  4, "north dome"},
        {"Srikara Grand Round", 0,  355.0f, "F4",  4, "north dome"},
        {"Turned Nandi Pillar", 0,  357.0f, "F4",  3, "south nandi"},
        {"Turned Nandi Pillar", 0,  330.0f, "E4",  3, "south nandi"},
        {"Turned Nandi Pillar", 0,  357.0f, "F4",  3, "north nandi"},
        {"Turned Nandi Pillar", 0,  370.0f, "F#4", 3, "north nandi"},
        {"Indrakantha Fluted",  64, 392.0f, "G4",  2, "aisles"},
        {"Indrakantha Fluted",  64, 415.3f, "G#4", 2, "aisles"},
        {"Indrakantha Fluted",  64, 440.0f, "A4",  2, "aisles"},
        {"Indrakantha Fluted",  64, 466.2f, "A#4", 2, "aisles"},
        {"Bhadraka Stepped",    16, 493.9f, "B4",  2, "aisles"},
        {"Bhadraka Stepped",    16, 523.3f, "C5",  2, "aisles"},
        {"Bhadraka Stepped",    16, 554.4f, "C#5", 2, "aisles"},
        {"Bhadraka Stepped",    16, 587.3f, "D5",  2, "aisles"},
        {"Outer Bench Pillar",  8,  478.0f, "A#4", 1, "outer bench"},
        {"Outer Bench Pillar",  8,  478.0f, "A#4", 1, "outer bench"},
        {"Outer Bench Pillar",  8,  478.0f, "A#4", 1, "outer bench"},
        {"Outer Bench Pillar",  8,  478.0f, "A#4", 1, "outer bench"},
        {"Outer Bench Pillar",  8,  523.3f, "C5",  1, "outer bench"},
        {"Outer Bench Pillar",  8,  587.3f, "D5",  1, "outer bench"},
        {"Slender Niche Pillar",16, 830.6f, "G#5", 1, "inner niche"},
        {"Slender Niche Pillar",16, 830.6f, "G#5", 1, "inner niche"}
    };

    // Approximate plan in metres, east +X and south +Z. Family counts from temples.json.
    std::array<std::vector<Vec3>, 24> sites;
    int aisle = 0, bench = 0;
    auto addBench = [&](float x, float z) {
        const int group = bench < 29 ? 16 + bench % 4 : 20 + bench % 2;
        sites[group].push_back({x,0,z});
        ++bench;
    };
    for (int hall = 0; hall < 2; ++hall) {
        const float side = hall == 0 ? 1.f : -1.f;
        const float z = side * 9.f;
        for (float dx : {-3.f, 3.f}) {
            sites[2*hall].push_back({-8+dx,0,z-3});
            sites[2*hall+1].push_back({-8+dx,0,z+3});
        }
        for (float x : {-15.f, -1.f}) {
            for (float dz : {-6.f,-3.f,3.f,6.f}) {
                sites[aisle < 15 ? 8 + aisle % 4 : 12].push_back({x,0,z+dz});
                ++aisle;
            }
        }
        for (int j=0; j<3; ++j)
            sites[13+j].push_back({-11.f+3*j,0,side*15});
        for (float x : {-19.f,2.55f})
            for (float dz : {-7.5f,-5.f,-2.5f,2.5f,5.f,7.5f}) addBench(x,z+dz);
        for (int k = 0; k < 8; ++k) addBench(-16.75f + 2.5f*k,side*17.6f);
        for (float x : {-15.f,-11.f,-5.f})
            sites[22+hall].push_back({x,0,side*1.25f});

        // A path through each pavilion lines up with its hall and western shrine.
        int post = 0;
        auto nandi = [&](float dx, float dz) {
            sites[4+2*hall+(post++ % 2)].push_back({14+dx,0,z+dz});
        };
        for (float sign : {-1.f,1.f}) {
            const int count = hall == 0 ? 7 : 5;
            for (int i=0; i<count; ++i) nandi(-6+12.f*i/(count-1), sign*6);
            for (float dz : {-4.f,-2.f,2.f,4.f}) nandi(sign*6,dz);
        }
        if (hall == 0) {
            for (float dx : {-3.f,3.f})
                for (float dz : {-4.f,-2.f,2.f,4.f}) nandi(dx,dz);
        } else {
            nandi(0,-3);
        }
    }
    auto addPillar = [&](int i, const Vec3& pos) {
        PillarSpec p;
        p.id = static_cast<int>(pillars_.size()) + 1;
        p.ring = defs[i].ring;
        p.ringName = defs[i].rname;
        p.shape = defs[i].shape;
        p.symmetryFold = defs[i].fold;
        p.baseHzAt440 = defs[i].hz;
        p.noteAt440 = defs[i].note;
        p.heightM = room_.heightM;
        p.baseRadiusM = i < 4 ? .52f : i < 8 ? .31f : i < 16 ? .39f : i < 22 ? .29f : .22f;
        p.position = pos;
        populateMoldingProfile(p);
        pillars_.push_back(p);
    };
    for (int i=0; i<24; ++i) addPillar(i,sites[i].front());
    for (int i=0; i<24; ++i)
        for (size_t j=1; j<sites[i].size(); ++j) addPillar(i,sites[i][j]);
}

void TempleModel::buildElCastillo() {
    name_ = "El Castillo (Temple of Kukulcan)";
    location_ = "Chichen Itza, Yucatan, Mexico (c. 900 CE)";

    room_ = RoomGeometry{};
    room_.lengthM = 2*kStairFoot; // Walkable forecourt ends at the foot of the stairs.
    room_.widthM = 55.3f;
    room_.heightM = kStairRise;
    room_.hasDome = false;
    room_.octaveAbsorption = {0.02f, 0.02f, 0.03f, 0.04f, 0.05f, 0.05f};
    room_.targetRT60 = 1.2f;
    room_.enableBraggChirp = true;
    room_.openAir = true;
    // Only the pyramid's lowest terrace faces the plaza. The other sides are open.
    room_.wallReflection = {0.34f, 0.f, 0.f, 0.f};
    room_.floorReflection = 0.5f;

    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

    // 13 Ajaw altars arranged radially in front of the staircase
    const float hz13[13] = {
        110.0f, 123.47f, 130.81f, 146.83f, 164.81f, 174.61f,
        196.0f, 220.0f, 246.94f, 261.63f, 293.66f, 329.63f, 392.0f
    };
    const char* notes13[13] = {
        "A2","B2","C3","D3","E3","F3","G3","A3","B3","C4","D4","E4","G4"
    };
    for (int i = 0; i < 13; ++i) {
        PillarSpec p;
        p.id = i + 1;
        p.ring = (i < 4) ? 4 : 2;
        p.ringName = "13 Ajaw Katun Wheel";
        p.shape = "Stepped Limestone Altar";
        p.symmetryFold = 4;
        p.baseHzAt440 = hz13[i];
        p.noteAt440 = notes13[i];
        p.heightM = 1.12f;
        p.baseRadiusM = .51f;
        float angle = (static_cast<float>(i) / 13.0f) * 2.0f * kPi;
        float r = 7.0f;
        p.position = {r * std::cos(angle), 0.0f, r * std::sin(angle)};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
}

void TempleModel::buildStonehenge() {
    name_ = "Stonehenge (Sarsen Ring)";
    location_ = "Wiltshire, England (c. 2200 BCE)";

    room_ = RoomGeometry{};
    room_.lengthM = 44.0f;
    room_.widthM = 44.0f;
    room_.heightM = 7.0f;
    room_.hasDome = false;
    room_.octaveAbsorption = {0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    room_.targetRT60 = 0.64f; // Cox & Fazenda (2020) 1:12 scale model measurement
    room_.openAir = true;
    // No walls. The echoes come from the stones themselves, over turf.
    room_.wallReflection = {0.f, 0.f, 0.f, 0.f};
    room_.floorReflection = 0.3f;

    defaultListener_ = ListenerPose{{9.f,1.6f,0},kPi,0};
    auto blue = [&](float angle, float radius, float height) {
        bluestones_.push_back({{radius*std::cos(angle),0,radius*std::sin(angle)},height,angle});
    };
    for (int i=1;i<48;++i) blue(i*kPi/24,10.9f,1.58f+.49f*std::sin(i*13.4f));
    for (int i=-9;i<=9;++i) blue(kPi+i*.22f,4.8f,1.85f+.38f*std::cos(i*9.3f));

    // 30 outer sarsen uprights (r = 15 m) + 10 inner trilithon uprights (r = 7.5 m)
    for (int i = 0; i < 30; ++i) {
        PillarSpec p;
        p.id = i + 1;
        p.ring = 1;
        p.ringName = "Sarsen Circle";
        p.shape = "Sarsen Megalith";
        p.symmetryFold = 4;
        float semi = static_cast<float>(i % 12);
        p.baseHzAt440 = 82.41f * std::pow(2.0f, semi / 12.0f);
        p.noteAt440 = TuningSystem{}.analyzeFrequency(p.baseHzAt440).noteName;
        p.heightM = 4.1f;
        p.baseRadiusM = 0.74f;
        float angle = ((static_cast<float>(i)+.5f) / 30.0f) * 2.0f * kPi;
        p.position = {15.0f * std::cos(angle), 0.0f, 15.0f * std::sin(angle)};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
    for (int i = 0; i < 10; ++i) {
        PillarSpec p;
        p.id = 31 + i;
        p.ring = 4;
        p.ringName = "Trilithon Horseshoe";
        p.shape = "Trilithon Upright";
        p.symmetryFold = 4;
        p.baseHzAt440 = 65.41f * std::pow(2.0f, static_cast<float>(i % 5) * 2.0f / 12.0f);
        p.noteAt440 = TuningSystem{}.analyzeFrequency(p.baseHzAt440).noteName;
        const int pair = i/2;
        p.heightM = 7.f - .8f*std::abs(pair-2);
        p.baseRadiusM = .85f;
        const float angle = kPi + (pair-2) * .34f * kPi;
        const float offset = (i%2 == 0 ? -1.35f : 1.35f);
        p.position = {7.5f*std::cos(angle) - offset*std::sin(angle), 0.f,
                      7.5f*std::sin(angle) + offset*std::cos(angle)};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
    for (const auto& p : pillars_)
        room_.reflectors.push_back({p.position.x,.45f*p.heightM,p.position.z});
}

void TempleModel::buildSuleymaniye() {
    name_ = "Suleymaniye Mosque (Mimar Sinan)";
    location_ = "Istanbul, Turkey (1557 CE)";

    room_ = RoomGeometry{};
    room_.lengthM = 59.0f;
    room_.widthM = 58.0f;
    room_.heightM = 53.0f;
    room_.hasDome = true;
    room_.domeRadiusM = 13.25f; // 26.5 m dome
    room_.domeDepthM = 13.25f;
    room_.domeCenter = {0.0f, 40.0f, 0.0f};
    room_.octaveAbsorption = {0.04f, 0.05f, 0.06f, 0.07f, 0.08f, 0.08f}; // Horasan plaster
    room_.targetRT60 = 4.8f; // Occupied target (empty low-freq up to 15s)
    room_.enableHelmholtzJars = true;

    defaultListener_ = ListenerPose{{-22.f,1.6f,0},0,0};
    // The four great piers support the arches at the corners of the dome bay.
    const float r = room_.domeRadiusM;
    const Vec3 piers[4] = {{r,0,r}, {-r,0,r}, {-r,0,-r}, {r,0,-r}};
    for (int i = 0; i < 4; ++i) {
        PillarSpec p;
        p.id = i + 1;
        p.ring = 4;
        p.ringName = "Central Dome Pier";
        p.shape = "Masonry Pier";
        p.symmetryFold = 8;
        p.baseHzAt440 = 98.0f; // G2 foundation
        p.noteAt440 = "G2";
        p.heightM = 22.0f;
        p.baseRadiusM = 1.95f;
        p.position = piers[i];
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
    for (int i = 0; i < 13; ++i) {
        PillarSpec p;
        p.id = 5 + i;
        p.ring = 2;
        // Map the thirteen dome tones to the side arcades and the mihrab.
        p.ringName = i < 12 ? "Side Arcade" : "Mihrab";
        p.shape = i < 12 ? "Marble Column" : "Carved Mihrab";
        p.symmetryFold = 16;
        p.baseHzAt440 = 783.0f * std::pow(2.0f, static_cast<float>(i) / 13.0f);
        p.noteAt440 = TuningSystem{}.analyzeFrequency(p.baseHzAt440).noteName;
        p.heightM = i < 12 ? 12.f : 8.f;
        p.baseRadiusM = i < 12 ? .62f : 1.45f;
        p.position = i < 12 ? Vec3{-27.f+10.8f*(i%6),0,i<6 ? 19.f : -19.f}
                            : Vec3{27.5f,0,0};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
}

Vec3 TempleModel::walkablePosition(Vec3 p) const {
    const float x = .5f*room_.lengthM-.4f, z = .5f*room_.widthM-.4f;
    p.y = std::clamp(p.y,.35f,room_.heightM-.25f);
    auto avoid = [&](Vec3 center, float radius) {
        float dx = p.x-center.x, dz = p.z-center.z;
        if (dx*dx+dz*dz >= radius*radius) return;
        float d = std::hypot(dx,dz);
        if (d<.0001f) { dx=1.f; dz=0; d=1.f; }
        p.x = center.x + dx*radius/d;
        p.z = center.z + dz*radius/d;
    };
    // Two passes handle a post next to a wall or another stone.
    for (int pass=0; pass<2; ++pass) {
        p.x = std::clamp(p.x,-x,x);
        p.z = std::clamp(p.z,-z,z);
        for (const auto& col : pillars_) {
            float radius = 1.48f*col.baseRadiusM+.15f;
            if (presetId_==TemplePresetId::Suleymaniye && col.id==17) {
                if (p.x>26.4f && std::abs(p.z)<2.1f) p.x=26.4f;
            } else {
                avoid(col.position,radius);
            }
        }
        for (const auto& stone : bluestones_) avoid(stone.position,.53f);
        if (presetId_==TemplePresetId::Halebidu125) {
            // Keep the walk around both Nandi plinths open.
            if (std::abs(p.x-14.f)<2.57f && std::abs(std::abs(p.z)-9.f)<1.33f) {
                float dz=std::abs(p.z)-9;
                if (2.57f-std::abs(p.x-14.f)<1.33f-std::abs(dz)) p.x=p.x<14 ? 11.43f : 16.57f;
                else p.z=std::copysign(9.f+std::copysign(1.33f,dz),p.z);
            }
            // Doorways on both axes connect to the open court.
            if (p.x<3.66f) {
                p.x=std::max(-18.1f,p.x);
                p.z=std::clamp(p.z,-17.4f,17.4f);
            }
            if (std::abs(std::abs(p.z)-9.f)>2.f && std::abs(p.z)<18.4f &&
                std::abs(p.x-3.66f)<.4f) p.x=p.x<3.66f ? 3.26f : 4.06f;
        }
    }
    p.x = std::clamp(p.x,-x,x);
    p.z = std::clamp(p.z,-z,z);
    return p;
}

const PillarSpec* TempleModel::findPillarById(int id) const {
    for (const auto& p : pillars_) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

int TempleModel::findPillarIndexById(int id) const {
    for (size_t i = 0; i < pillars_.size(); ++i) {
        if (pillars_[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

} // namespace temple
