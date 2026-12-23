#pragma once

#include "dsp/AudioEngine.h"
#include "render/TempleRenderer.h"
#include <string>

namespace temple {

struct UiState {
    int currentPresetIdx = 0;
    int globalInstrumentIdx = 0;
    int sequenceModeIdx = 0;
    float staggerSec = 0.10f;
    float micGain = 1.5f;
    float micToleranceCents = 30.0f;
    float micVoiceWet = 0.75f;
    bool synthVocalOn = false;
    float synthVocalHz = 130.81f;
    bool synthVocalSweep = false;
    std::string statusBanner = "Ready - Click any pillar to strike, Shift+Click floor to move listener.";
};

void drawTempleUiPanels(AudioEngine& engine,
                        TempleRenderer& renderer,
                        CameraState& camera,
                        const TelemetrySnapshot& telemetry,
                        UiState& ui);

} // namespace temple
