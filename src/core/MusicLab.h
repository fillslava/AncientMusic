#pragma once

#include "core/TempleModel.h"
#include "core/Types.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace temple {

// How the building is read as a score. Every mode moves a playhead through the
// architecture and strikes whatever it touches.
enum class ReaderMode : int {
    Off = 0,
    Radar = 1,   // An arm turns around the centre like a clock hand
    Ripple = 2,  // A ring opens from the centre
    Sweep = 3,   // A wall of light crosses the plan
    Carving = 4, // The playhead climbs one pillar and plays its mouldings
    Rise = 5     // A level sheet of light climbs all pillars at once
};
constexpr int kReaderCount = 6;

inline constexpr std::array<const char*, kReaderCount> kReaderKeys = {"off", "radar", "ripple", "sweep", "carving", "rise"};

inline bool parseReader(const std::string& s, ReaderMode& out) {
    for (int i = 0; i < kReaderCount; ++i)
        if (s == kReaderKeys[i]) { out = static_cast<ReaderMode>(i); return true; }
    return false;
}

// Outline of the ripple as it opens
enum class RippleShape : int { Circle = 0, Square = 1, Triangle = 2, Star = 3 };
constexpr int kRippleShapeCount = 4;
inline constexpr std::array<const char*, kRippleShapeCount> kRippleKeys = {"circle", "square", "triangle", "star"};
// Distance from the middle to the outline in one direction, 1 at its corners
float rippleEdge(RippleShape shape, float angle);

constexpr int kGridRows = 8;
constexpr int kMaxGridSteps = 32;

struct GridRow {
    int pillar = -1;       // Index into the hall's pillars, -1 = empty row
    int length = 16;       // Rows of different lengths drift against each other
    bool mute = false;
    float chance = 1.0f;
    int touch = 0;         // See Touch: the whole pillar, one tier, a climb or a chord
    std::array<float, kMaxGridSteps> level{};
};

// Plain data, copied whole from the interface to the audio thread.
struct LabSettings {
    bool playing = false;
    float bpm = 72.0f;
    float swing = 0.0f;       // 0 = straight, 1 = triplet feel
    float climbBeats = 1.0f;  // Time from floor to ceiling when a touch climbs a pillar
    uint32_t seed = 1;        // Repeats the same chances every time

    ReaderMode reader = ReaderMode::Off;
    float turnBeats = 16.0f;  // One full pass of the playhead
    int arms = 1;
    bool reverse = false;
    bool aroundListener = false;
    float sweepAngle = 0.0f;  // Degrees, direction of the crossing wall
    int snap = 4;             // Steps per beat, 0 = strike exactly on contact
    int density = 3;          // Most strikes allowed on one step
    float chance = 1.0f;
    float level = 0.6f;
    int rings = 0xF;          // Bit n plays ring n+1
    int carvedPillar = -1;    // Index of the pillar to read, -1 = first
    bool ownStone = false;    // The carved pillar sounds itself. Otherwise the hall answers.
    int touch = 0;            // How the playhead plays each pillar it meets
    bool thereAndBack = false;
    RippleShape rippleShape = RippleShape::Circle;

    bool grid = false;
    std::array<GridRow, kGridRows> rows{};

    int loopBars = 2;
    int loopSnap = 4;
    bool loopMute = false;
    bool click = false;

    bool drone = false;
    float droneLevel = 0.4f;
};

enum class LoopState : int { Empty = 0, Waiting = 1, Recording = 2, Playing = 3 };

struct LoopNote {
    float beat;
    int pillar;
    float velocity;
    int layer;
    int touch = 0;
};

// A moulding of the carved pillar, heard through the pillar tuned closest to it or
// through its own tier
struct CarvedNote {
    float height;
    int pillar;
    int tier = -1;
};

// Snapshot for drawing
struct LabView {
    bool running = false;
    double beat = 0.0;
    float phase = 0.0f; // Playhead position in one pass
    Vec3 center{};
    float reach = 1.0f; // Ripple radius or half the sweep distance
    float sweepFrom = 0.0f;
    LoopState loop = LoopState::Empty;
    int loopNotes = 0;
    int loopLayers = 0;
    float loopBeat = 0.0f;
    int64_t gridStep = -1; // Sixteenths since the start, -1 = not running
    int carvedCount = 0;
    int carvedPillar = 0;
    std::array<CarvedNote, 24> carved{};
};

// Runs entirely on the audio thread. Positions are kept in beats, so a loop keeps
// its shape when the tempo changes. No allocation after construction.
class MusicLab {
public:
    static constexpr size_t kMaxLoopNotes = 1024;
    static constexpr int kMaxStrikes = 1024;
    struct Strike { int pillar; float velocity; float delaySec; int tier; }; // tier -1 = whole pillar

    void reset(const TempleModel& hall);
    void configure(const LabSettings& s);
    const LabSettings& settings() const { return s_; }

    void toggleRecord();
    void undoLayer();
    void clearLoop();
    void loadLoop(const LoopNote* notes, int count);
    const LoopNote* loopNotes() const { return loop_.data(); }
    int loopCount() const { return loopCount_; }
    uint32_t loopVersion() const { return loopVersion_; }
    // A note played by hand. Returns true if the loop kept it.
    bool played(int pillar, float velocity, int touch = 0);
    float climbSeconds() const { return s_.climbBeats * 60.0f / s_.bpm; }
    void stop();

    // Move time forward and collect the strikes that fall due
    int advance(double seconds, const TempleModel& hall, const std::vector<float>& pitches, const Vec3& listener,
                std::array<Strike, kMaxStrikes>& out);
    bool clickDue(bool& accent);
    LabView view() const;
    bool running() const { return running_; }

private:
    struct Mark { float at; int pillar; float level; int touch; };
    void rebuildMarks(const TempleModel& hall, const std::vector<float>& pitches, const Vec3& listener);
    bool wantsToRun() const;
    void restart();
    float random();
    double stepBeat(int64_t step) const;

    LabSettings s_{};
    bool running_ = false, dirty_ = true;
    double beat_ = 0.0;
    double phase_ = 0.0;
    int64_t nextStep_ = 0;
    int64_t nextClick_ = 0;
    int clicks_ = 0; // bit 0 = click due, bit 1 = accent
    uint32_t rng_ = 1;

    std::vector<Mark> marks_; // Room for every tier of the hall, reserved in reset()
    Vec3 center_{}, seenListener_{};
    float reach_ = 1.0f, sweepFrom_ = 0.0f;
    std::array<CarvedNote, 24> carved_{};
    int carvedCount_ = 0, carvedPillar_ = 0;
    int64_t crowdedStep_ = -1;
    int crowd_ = 0;

    std::array<LoopNote, kMaxLoopNotes> loop_{};
    std::array<int64_t, kMaxLoopNotes> firstPass_{};
    int loopCount_ = 0, layer_ = 0;
    uint32_t loopVersion_ = 0; // Changes whenever a note is added or removed
    LoopState loopState_ = LoopState::Empty;
};

} // namespace temple
