#pragma once

#include "dsp/AudioEngine.h"
#include "render/TempleRenderer.h"
#include <string>

namespace temple {

struct UiState {
    int padBank = 0;
    int currentPresetIdx = 0;
    int sequenceModeIdx = 0;
    float staggerSec = 0.10f;
    float micGain = 1.0f;
    float micToleranceCents = 30.0f;
    float micVoiceWet = 0.75f;
    bool synthVocalOn = false;
    float synthVocalHz = 130.81f;
    bool synthVocalSweep = false;
    bool playAlong = false;
    bool compact = false;
    bool resonate = true;
    bool micFailed = false;
    struct Cue { float seconds; int id; };
    std::vector<Cue> fluteCues;
    float scoreDuration = 0.0f;
    std::string takeStatus;
    std::string statusBanner = "Ready - Click any pillar to strike, Shift+Click floor to move listener.";
};

void loadExample(AudioEngine& engine, UiState& ui, bool play, bool playAlong = false);
void saveTake(AudioEngine& engine, UiState& ui);
void drawPerformance(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui);

void drawTempleUiPanels(AudioEngine& engine,
                        TempleRenderer& renderer,
                        CameraState& camera,
                        const TelemetrySnapshot& telemetry,
                        UiState& ui);

} // namespace temple
