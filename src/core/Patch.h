#pragma once

#include "dsp/AudioEngine.h"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

namespace temple {

// A patch is one small JSON object that holds a whole musical setup: hall, tuning,
// room, instruments, readers, grid, loop and drone. The app, the MCP server and the
// files in data/patches share this format. docs/patch-format.md describes it.

// Everything the engine is currently set to, ready to be saved or sent.
nlohmann::json patchToJson(const AudioEngine& engine);

// Change only the parts named in `patch`. The whole patch is checked first, so a
// mistake leaves the engine as it was. Throws std::invalid_argument with a message
// that names the faulty field.
void applyPatch(AudioEngine& engine, const nlohmann::json& patch);

// Return to the hall's own settings, then apply. Use it for files and fresh starts.
void loadPatch(AudioEngine& engine, const nlohmann::json& patch);
void loadPatchFile(AudioEngine& engine, const std::filesystem::path& path);

// A complete, playable idea for this hall. The same seed always gives the same idea.
nlohmann::json surprisePatch(const TempleModel& hall, uint32_t seed);
// A relative of the current setup: a few musical choices move, the rest stays.
nlohmann::json variationPatch(const AudioEngine& engine, uint32_t seed);

// "X..x" style step patterns. X loud, x normal, o soft, anything else in ".-_" a rest.
std::string stepsToText(const GridRow& row);
bool textToSteps(const std::string& text, GridRow& row);

// "whole", "up", "down", "up_down", "chord", or a tier number counted from the floor.
// A pillar limits the numbers to the tiers it has. Throws like applyPatch.
int touchFromJson(const nlohmann::json& value, const PillarSpec* pillar, const std::string& where);
nlohmann::json touchToJson(int touch);

} // namespace temple
