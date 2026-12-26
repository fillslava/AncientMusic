#pragma once

#include "dsp/AudioEngine.h"
#include "live/LiveLink.h"
#include "render/TempleRenderer.h"
#include <array>
#include <imgui.h>
#include <future>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace temple {

enum class PadOrder : int { Song = 0, Pitch = 1, Number = 2, Blocks = 3 };

// How the player's hand meets a pillar. "Where I point" plays the block under the mouse.
struct Hand { const char* name; int touch; };
inline constexpr std::array<Hand, 6> kHands = {{{"Where I point", 1}, {"Whole pillar", Touch::Whole}, {"Floor to top", Touch::Up},
                                                {"Top to floor", Touch::Down}, {"Up and down", Touch::UpDown}, {"All blocks", Touch::Chord}}};

struct UiState {
    float scale = 1.0f; // Monitor scaling, 1.5 on a 150 % display
    ImVec2 laidOut{0, 0};
    bool relayout = true;
    bool compact = false;
    bool showInspector = true;

    PadOrder padOrder = PadOrder::Song;
    int padBank = 0;
    std::array<float, 16> padFlash{};
    int hand = 0;                       // Index into kHands
    int strumPillar = -1, strumTier = -1; // Last block touched while the mouse button is down
    int stageTab = -1, mainTab = -1; // Tabs to open on the next frame

    int sequenceModeIdx = 0;
    float staggerSec = 0.10f;
    float micGain = 1.0f;
    float micToleranceCents = 30.0f;
    float micVoiceWet = 0.75f;
    bool synthVocalOn = false;
    float synthVocalHz = 130.81f;
    bool synthVocalSweep = false;
    bool resonate = true;
    bool micFailed = false;

    bool playAlong = false;
    struct Cue { float seconds; int id; };
    std::vector<Cue> fluteCues;
    float scoreDuration = 0.0f;

    // Ideas and the way back
    uint32_t seed = 1;
    std::vector<nlohmann::json> history;
    std::string patchName;
    std::array<char, 64> saveName{};
    std::vector<std::filesystem::path> patches;
    bool patchesListed = false;
    std::future<std::string> bounce;

    // Step grid painting
    int paintRow = -1;
    float paintLevel = 0.0f;

    // Sand on the vibrating plate
    struct Grain { float x, y; };
    std::vector<Grain> sand;
    uint32_t sandRandom = 7;

    bool liveWanted = true;
    double liveSeen = -1.0;
    std::string liveAction;

    std::string takeStatus;
    std::string statusBanner = "Click a pillar low or high to ring that block. Shift-click the floor to walk there.";
};

// Keep the current setup so that it can be brought back.
void rememberSetup(const AudioEngine& engine, UiState& ui);
void undoSetup(AudioEngine& engine, UiState& ui);
void loadPatchByName(AudioEngine& engine, UiState& ui, const std::string& name);
void setUpStyle(float scale);

void loadExample(AudioEngine& engine, UiState& ui, bool play, bool playAlong = false);
void saveTake(AudioEngine& engine, UiState& ui);

// Pads, step grid and loop. Keys work even while the window is hidden.
void drawStage(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui, bool visible);
void drawInspector(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui);
void drawTempleUiPanels(AudioEngine& engine,
                        TempleRenderer& renderer,
                        CameraState& camera,
                        const TelemetrySnapshot& telemetry,
                        UiState& ui);

// Small shared pieces
bool sliderRow(const char* label, float* value, float low, float high, const char* format = "%.2f", const char* tip = nullptr);
void stopEverything(AudioEngine& engine, UiState& ui);
const char* shortInstrument(InstrumentType type);
// Note of a whole pillar, or of one of its blocks
std::string pillarNote(const AudioEngine& engine, const PillarSpec& pillar, int tier = -1);
const char* ringTitle(TemplePresetId site, int ring);
std::string touchName(int touch);

} // namespace temple
