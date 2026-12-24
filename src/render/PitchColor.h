#pragma once

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace temple {

// One color per note name, the same in every octave. Sa is gold and the wheel runs
// once around, so notes a step apart get neighbouring colors.
inline glm::vec3 pitchColor(float hz, float saHz) {
    if (hz <= 0.0f || saHz <= 0.0f) return {1.0f, 0.7f, 0.3f};
    const float turn = std::log2(hz / saHz);
    const float hue = 6.0f * (turn - std::floor(turn)) + 0.62f; // 0.62 of 6 = gold
    auto channel = [&](float shift) {
        const float x = std::abs(std::remainder(hue - shift, 6.0f));
        return std::clamp(2.0f - x, 0.0f, 1.0f);
    };
    const glm::vec3 pure(channel(0.0f), channel(2.0f), channel(4.0f));
    return glm::mix(glm::vec3(1.0f), pure, 0.72f);
}

// Light enough to read as text on a dark panel
inline glm::vec3 pitchTextColor(float hz, float saHz) {
    return glm::mix(pitchColor(hz, saHz), glm::vec3(1.0f), 0.32f);
}

} // namespace temple
