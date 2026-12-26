#pragma once

#include "core/Types.h"
#include <array>
#include <cmath>
#include <vector>

namespace temple {

// One step of a pillar's outline, from the floor up. `r` is the half width as a share of
// the pillar's base radius. `sides`: 0 = round, 4 or 8 = flat faces, negative = fluted.
struct Course {
    float h, r;
    int sides;
};

// The carving drawn in the 3D view. The sound uses the same outline, so what a pillar
// looks like at some height is also how it sounds there.
std::vector<Course> pillarOutline(const PillarSpec& pillar, TemplePresetId site);

// Fills the 64 width samples from an outline and splits the shaft into its tiers.
void shapePillar(PillarSpec& pillar, TemplePresetId site);

// Splits the width samples into blocks of nearly even width. Wide blocks sound lower
// and louder than the whole pillar, narrow ones higher and softer.
void findTiers(PillarSpec& pillar);

// Tier at a height from 0 (floor) to 1 (top)
int tierAt(const PillarSpec& pillar, float height);

// Ways to play a pillar. Positive numbers name one tier, counted from 1 at the floor.
struct Touch {
    static constexpr int Whole = 0, Up = -1, Down = -2, UpDown = -3, Chord = -4;
};
inline constexpr std::array<const char*, 5> kTouchKeys = {"whole", "up", "down", "up_down", "chord"};

// Calls play(tier, wait, gain) for every strike of a touch. Tier -1 is the whole pillar
// and `wait` counts in climbs: 1 is the time from floor to ceiling.
template <typename Play>
void spreadTouch(const PillarSpec& p, int touch, Play&& play) {
    if (touch > 0 && touch <= p.tierCount) return play(touch - 1, 0.0f, p.tiers[touch - 1].level);
    if (touch >= 0 || p.tierCount < 1) return play(-1, 0.0f, 1.0f);
    if (touch == Touch::Up || touch == Touch::UpDown)
        for (int i = 0; i < p.tierCount; ++i) play(i, p.tiers[i].low, p.tiers[i].level);
    if (touch == Touch::Down || touch == Touch::UpDown) {
        // On the way back the top tier has just sounded.
        const bool back = touch == Touch::UpDown;
        for (int i = p.tierCount - (back ? 2 : 1); i >= 0; --i)
            play(i, (back ? 1.0f : 0.0f) + 1.0f - p.tiers[i].high, p.tiers[i].level);
    }
    if (touch == Touch::Chord) {
        // As loud as one strike on the whole pillar
        const float share = 1.15f / std::sqrt(static_cast<float>(p.tierCount));
        for (int i = 0; i < p.tierCount; ++i) play(i, 0.0f, share * p.tiers[i].level);
    }
}

} // namespace temple
