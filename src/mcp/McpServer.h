#pragma once

#include "dsp/AudioEngine.h"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

namespace temple {

class McpServer {
public:
    bool initialize(const std::filesystem::path& dataDir,
                    const std::filesystem::path& rendersDir);

    // Handle a single JSON-RPC 2.0 request line; returns empty string for notifications
    std::string handleMessage(const std::string& jsonLine);

private:
    nlohmann::json buildToolsList() const;
    nlohmann::json buildResourcesList() const;
    nlohmann::json dispatchToolCall(const std::string& name, const nlohmann::json& args);

    // Individual MCP tool handlers
    nlohmann::json toolGetTempleState(const nlohmann::json& args);
    nlohmann::json toolDescribePillar(const nlohmann::json& args);
    nlohmann::json toolSetTemplePreset(const nlohmann::json& args);
    nlohmann::json toolSetListenerPosition(const nlohmann::json& args);
    nlohmann::json toolSetTuning(const nlohmann::json& args);
    nlohmann::json toolSetPillarInstrument(const nlohmann::json& args);
    std::filesystem::path outputPath(const std::string& name, const char* extension) const;
    nlohmann::json toolRenderScore(const nlohmann::json& args);
    nlohmann::json toolSimulateStrikeExperiment(const nlohmann::json& args);
    nlohmann::json toolSimulateVocalResonance(const nlohmann::json& args);
    nlohmann::json toolCompareTuning432Vs440(const nlohmann::json& args);
    nlohmann::json toolMeasureRoomImpulseResponse(const nlohmann::json& args);
    nlohmann::json toolGetVerticalWaveSnapshot(const nlohmann::json& args);
    nlohmann::json toolRenderAcousticMapPng(const nlohmann::json& args);

    nlohmann::json toolDescribeMusicLab();
    nlohmann::json toolRenderPatch(const nlohmann::json& args);
    nlohmann::json live(const nlohmann::json& request);
    std::vector<std::filesystem::path> patchFiles() const;
    nlohmann::json patchArgument(const nlohmann::json& args) const;

    static nlohmann::json metricsToJson(const AcousticMetrics& m);

    AudioEngine engine_;
    std::filesystem::path dataDir_ = "data";
    std::filesystem::path rendersDir_ = "renders";
};

} // namespace temple
