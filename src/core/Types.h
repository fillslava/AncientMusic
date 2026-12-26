#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace temple {

constexpr int kVerticalTiers = 64;
constexpr int kWaveHistoryFrames = 128;
constexpr int kMaxPillars = 800;
constexpr int kMaxTiers = 12;       // Blocks of one pillar that can have a tone of their own
constexpr int kMaxWavefronts = 128; // Rings of sound on display at once
// Metres from the plaza origin, shared by the rendered stairs and chirp delays.
constexpr int kStairCount = 91;
constexpr float kStairFoot = 18.f, kStairRun = .262f*kStairCount, kStairRise = 24.f;
constexpr float kSpeedOfSound = 343.0f;

enum class InstrumentType : int {
    ModalBell = 0,
    BansuriFlute = 1,
    PipeOrgan = 2,
    RubbedStone = 3,
    ProfileWavetable = 4,
    BreathDrone = 5,
    GlassMallet = 6,
    PluckedString = 7,
    TempleDrum = 8
};
constexpr int kInstrumentCount = 9;

inline const char* instrumentTypeName(InstrumentType t) {
    switch (t) {
        case InstrumentType::ModalBell:        return "modal_bell";
        case InstrumentType::BansuriFlute:     return "bansuri_flute";
        case InstrumentType::PipeOrgan:        return "pipe_organ";
        case InstrumentType::RubbedStone:      return "rubbed_stone";
        case InstrumentType::ProfileWavetable: return "profile_wavetable";
        case InstrumentType::BreathDrone:      return "breath_drone";
        case InstrumentType::GlassMallet:      return "glass_mallet";
        case InstrumentType::PluckedString:    return "plucked_string";
        case InstrumentType::TempleDrum:       return "temple_drum";
    }
    return "modal_bell";
}

inline const char* instrumentDisplayName(InstrumentType t) {
    switch (t) {
        case InstrumentType::ModalBell:        return "Soapstone bell";
        case InstrumentType::BansuriFlute:     return "Bansuri flute";
        case InstrumentType::PipeOrgan:        return "Pipe organ";
        case InstrumentType::RubbedStone:      return "Rubbed stone";
        case InstrumentType::ProfileWavetable: return "Carved-shape wave";
        case InstrumentType::BreathDrone:      return "Breath drone";
        case InstrumentType::GlassMallet:      return "Glass mallet";
        case InstrumentType::PluckedString:    return "Plucked string";
        case InstrumentType::TempleDrum:       return "Temple drum";
    }
    return "Soapstone bell";
}

inline bool parseInstrumentType(const std::string& s, InstrumentType& out) {
    if (s == "modal_bell" || s == "bell")               { out = InstrumentType::ModalBell; return true; }
    if (s == "bansuri_flute" || s == "flute")           { out = InstrumentType::BansuriFlute; return true; }
    if (s == "pipe_organ" || s == "organ")              { out = InstrumentType::PipeOrgan; return true; }
    if (s == "rubbed_stone" || s == "rubbed")           { out = InstrumentType::RubbedStone; return true; }
    if (s == "profile_wavetable" || s == "wavetable")   { out = InstrumentType::ProfileWavetable; return true; }
    if (s == "breath_drone" || s == "drone")            { out = InstrumentType::BreathDrone; return true; }
    if (s == "glass_mallet" || s == "mallet")          { out = InstrumentType::GlassMallet; return true; }
    if (s == "plucked_string" || s == "string")        { out = InstrumentType::PluckedString; return true; }
    if (s == "temple_drum" || s == "drum")             { out = InstrumentType::TempleDrum; return true; }
    return false;
}

enum class TemplePresetId : int {
    Belur42 = 0,
    Halebidu125 = 1,
    ElCastillo = 2,
    Stonehenge = 3,
    Suleymaniye = 4,
    Lepakshi = 5
};
constexpr int kTemplePresetCount = 6;

inline const char* templePresetName(TemplePresetId id) {
    switch (id) {
        case TemplePresetId::Belur42:     return "belur-chennakeshava";
        case TemplePresetId::Halebidu125: return "halebidu-hoysaleswara";
        case TemplePresetId::ElCastillo:  return "chichen-itza-el-castillo";
        case TemplePresetId::Stonehenge:  return "stonehenge";
        case TemplePresetId::Suleymaniye: return "istanbul-suleymaniye";
        case TemplePresetId::Lepakshi:    return "lepakshi-veerabhadra";
    }
    return "belur-chennakeshava";
}

inline const char* templeDisplayName(TemplePresetId id) {
    switch (id) {
        case TemplePresetId::Belur42:     return "Chennakeshava Temple, Belur (42 Pillars)";
        case TemplePresetId::Halebidu125: return "Hoysaleswara Temple, Halebidu (125 Pillars)";
        case TemplePresetId::ElCastillo:  return "El Castillo, Chichen Itza (Bragg Chirp)";
        case TemplePresetId::Stonehenge:  return "Stonehenge (30m Sarsen Ring)";
        case TemplePresetId::Suleymaniye: return "Suleymaniye Mosque (Helmholtz Dome)";
        case TemplePresetId::Lepakshi:    return "Veerabhadra Temple, Lepakshi (781 Pillars)";
    }
    return "Chennakeshava Temple, Belur (42 Pillars)";
}

inline bool parseTemplePreset(const std::string& s, TemplePresetId& out) {
    if (s == "belur" || s == "belur-chennakeshava" || s == "Belur42")         { out = TemplePresetId::Belur42; return true; }
    if (s == "halebidu" || s == "halebidu-hoysaleswara" || s == "Halebidu125"){ out = TemplePresetId::Halebidu125; return true; }
    if (s == "el_castillo" || s == "chichen-itza-el-castillo" || s == "ElCastillo") { out = TemplePresetId::ElCastillo; return true; }
    if (s == "stonehenge" || s == "Stonehenge")                               { out = TemplePresetId::Stonehenge; return true; }
    if (s == "suleymaniye" || s == "istanbul-suleymaniye" || s == "Suleymaniye") { out = TemplePresetId::Suleymaniye; return true; }
    if (s == "lepakshi" || s == "lepakshi-veerabhadra" || s == "Lepakshi")    { out = TemplePresetId::Lepakshi; return true; }
    return false;
}

enum class SequenceMode : int {
    Manual = 0,
    OutwardStagger = 1,
    FourVoiceRound = 2,
    PilgrimWalk = 3,
    GamelanLayers = 4,
    AllTogether = 5
};

inline const char* sequenceModeName(SequenceMode m) {
    switch (m) {
        case SequenceMode::Manual:         return "manual";
        case SequenceMode::OutwardStagger: return "outward_stagger";
        case SequenceMode::FourVoiceRound: return "four_voice_round";
        case SequenceMode::PilgrimWalk:    return "pilgrim_walk";
        case SequenceMode::GamelanLayers:  return "gamelan_layers";
        case SequenceMode::AllTogether:    return "all_together";
    }
    return "manual";
}

inline bool parseSequenceMode(const std::string& s, SequenceMode& out) {
    if (s == "manual")           { out = SequenceMode::Manual; return true; }
    if (s == "outward_stagger")  { out = SequenceMode::OutwardStagger; return true; }
    if (s == "four_voice_round") { out = SequenceMode::FourVoiceRound; return true; }
    if (s == "pilgrim_walk")     { out = SequenceMode::PilgrimWalk; return true; }
    if (s == "gamelan_layers")   { out = SequenceMode::GamelanLayers; return true; }
    if (s == "all_together" || s == "simultaneous") { out = SequenceMode::AllTogether; return true; }
    return false;
}

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// A block of a pillar between two heights, with a tone of its own
struct PillarTier {
    float low = 0.0f, high = 1.0f; // Shares of the pillar's height
    float width = 0.0f;            // Mean half width in metres
    float ratio = 1.0f;            // Tone relative to the whole pillar. Narrow stone rings higher.
    float level = 1.0f;            // The widest block is the loudest
    float middle() const { return 0.5f * (low + high); }
};

struct PillarSpec {
    int id = 1;
    int ring = 1;
    std::string ringName;
    std::string shape;
    int symmetryFold = 8;
    float baseHzAt440 = 110.0f;
    std::string noteAt440 = "A2";
    Vec3 position{0.0f, 0.0f, 0.0f};
    float heightM = 4.6f;
    float baseRadiusM = 0.34f;
    std::array<float, kVerticalTiers> profileRadius{};
    InstrumentType instrument = InstrumentType::ModalBell;
    std::array<PillarTier, kMaxTiers> tiers{};
    int tierCount = 0;
    bool hanging = false; // Held by the ceiling, with a gap above the floor
};

struct RoomGeometry {
    float lengthM = 24.0f;
    float widthM = 24.0f;
    float heightM = 4.8f;
    bool hasDome = true;
    bool mirrorDomeAcrossZ = false;
    float domeRadiusM = 1.5f;
    float domeDepthM = 1.8f;
    Vec3 domeCenter{0.0f, 4.8f, 0.0f};
    std::array<float, 6> octaveAbsorption{0.01f, 0.01f, 0.02f, 0.02f, 0.03f, 0.03f};
    float targetRT60 = 2.6f;
    float liveVolumeM3 = 0.0f; // Air that answers the listener, 0 = the whole box
    bool enableBraggChirp = false;
    bool enableHelmholtzJars = false;
    bool openAir = false;
    // Share of sound returned by the +X, -X, +Z and -Z boundaries and by the ground.
    std::array<float, 4> wallReflection{0.72f, 0.72f, 0.72f, 0.72f};
    float floorReflection = 0.55f;
    // Free-standing stones that throw the room's sound back at the listener.
    std::vector<Vec3> reflectors;
};

struct ListenerPose {
    Vec3 pos{0.0f, 1.6f, 0.0f}; // Default: center of the 4 central pillars
    float yawRad = 0.0f;        // 0 = looking along +X (East entrance)
    float pitchRad = 0.0f;
};

struct WavefrontEvent {
    Vec3 origin{0.0f, 1.5f, 0.0f};
    double startTimeSec = 0.0;
    float freqHz = 110.0f;
    float amplitude = 1.0f;
    int pillarId = -1; // -1 = singer/listener voice
};

struct AcousticMetrics {
    float peakDbfs = -120.0f;
    float rmsDbfs = -120.0f;
    float estimatedRT60 = 0.0f;
    float edtSeconds = 0.0f;
    float clarityC80Db = 0.0f;
    float spectralCentroidHz = 0.0f;
    std::vector<std::pair<float, float>> dominantPeaksHzDb;
};

} // namespace temple
