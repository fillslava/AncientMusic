#include "core/TempleModel.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>

namespace temple {

namespace {
constexpr float kPi = 3.14159265358979323846f;
} // namespace

std::filesystem::path TempleModel::resolveDataDir(const std::filesystem::path& hint) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates = {
        hint,
        fs::current_path() / "data",
        fs::current_path().parent_path() / "data",
        fs::path("E:/AI/AncientMusic/data")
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
    room_.lengthM = 36.0f;
    room_.widthM = 22.0f;
    room_.heightM = 4.9f;
    room_.hasDome = true;
    room_.domeRadiusM = 2.0f;
    room_.domeDepthM = 1.8f;
    room_.domeCenter = {0.0f, 4.9f, 0.0f};
    room_.octaveAbsorption = {0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    room_.targetRT60 = 2.9f;

    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

    // 24 grouped acoustic voices representing Halebidu's 125 pillars (E4..G#5)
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

    const Vec3 center4[4] = {{2.4f,0,2.4f}, {-2.4f,0,2.4f}, {-2.4f,0,-2.4f}, {2.4f,0,-2.4f}};
    for (int i = 0; i < 24; ++i) {
        PillarSpec p;
        p.id = i + 1;
        p.ring = defs[i].ring;
        p.ringName = defs[i].rname;
        p.shape = defs[i].shape;
        p.symmetryFold = defs[i].fold;
        p.baseHzAt440 = defs[i].hz;
        p.noteAt440 = defs[i].note;
        p.heightM = 4.9f;
        p.baseRadiusM = std::clamp(135.0f / defs[i].hz, 0.18f, 0.45f);
        if (i < 4) {
            p.position = center4[i];
        } else {
            float angle = (static_cast<float>(i - 4) / 20.0f) * 2.0f * kPi;
            float rx = (defs[i].ring == 1) ? 14.0f : (defs[i].ring == 2 ? 9.0f : 6.0f);
            float rz = (defs[i].ring == 1) ? 9.0f  : (defs[i].ring == 2 ? 6.5f : 4.5f);
            p.position = {rx * std::cos(angle), 0.0f, rz * std::sin(angle)};
        }
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
}

void TempleModel::buildElCastillo() {
    name_ = "El Castillo (Temple of Kukulcan)";
    location_ = "Chichen Itza, Yucatan, Mexico (c. 900 CE)";

    room_ = RoomGeometry{};
    room_.lengthM = 55.3f;
    room_.widthM = 55.3f;
    room_.heightM = 24.0f;
    room_.hasDome = false;
    room_.octaveAbsorption = {0.02f, 0.02f, 0.03f, 0.04f, 0.05f, 0.05f};
    room_.targetRT60 = 1.2f;
    room_.enableBraggChirp = true;
    room_.openAir = true;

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
        p.heightM = 3.2f;
        p.baseRadiusM = 0.36f;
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
    room_.lengthM = 32.0f;
    room_.widthM = 32.0f;
    room_.heightM = 7.0f;
    room_.hasDome = false;
    room_.octaveAbsorption = {0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    room_.targetRT60 = 0.64f; // Cox & Fazenda (2020) 1:12 scale model measurement
    room_.openAir = true;

    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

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
        p.noteAt440 = "E2+";
        p.heightM = 4.1f;
        p.baseRadiusM = 0.55f;
        float angle = (static_cast<float>(i) / 30.0f) * 2.0f * kPi;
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
        p.noteAt440 = "C2+";
        p.heightM = 6.5f;
        p.baseRadiusM = 0.68f;
        float angle = -0.8f * kPi + (static_cast<float>(i) / 9.0f) * 1.6f * kPi;
        p.position = {7.2f * std::cos(angle), 0.0f, 7.2f * std::sin(angle)};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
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

    defaultListener_ = ListenerPose{{0.0f, 1.6f, 0.0f}, 0.0f, 0.0f};

    // 4 massive elephant-foot piers + 13 measured dome tones (lowest G5 = 783 Hz)
    const Vec3 piers[4] = {{11.0f,0,11.0f}, {-11.0f,0,11.0f}, {-11.0f,0,-11.0f}, {11.0f,0,-11.0f}};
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
        p.baseRadiusM = 1.4f;
        p.position = piers[i];
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
    for (int i = 0; i < 13; ++i) {
        PillarSpec p;
        p.id = 5 + i;
        p.ring = 2;
        p.ringName = "Dome Radial Rib";
        p.shape = "Dome Rib";
        p.symmetryFold = 16;
        // 13 measured dome tones ascending from 783 Hz (G5)
        p.baseHzAt440 = 783.0f * std::pow(2.0f, static_cast<float>(i) / 13.0f);
        p.noteAt440 = "G5+";
        p.heightM = 12.0f;
        p.baseRadiusM = 0.30f;
        float angle = (static_cast<float>(i) / 13.0f) * 2.0f * kPi;
        p.position = {13.25f * std::cos(angle), 0.0f, 13.25f * std::sin(angle)};
        populateMoldingProfile(p);
        pillars_.push_back(p);
    }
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
