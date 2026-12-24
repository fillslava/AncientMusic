#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace temple {

// A pitch set that a whole hall can be tuned to. Bit n of the mask allows the note
// n semitones above Sa. Index 0 leaves every pillar at its measured pitch.
struct Scale {
    const char* key;
    const char* name;
    const char* mood;
    uint16_t mask;
};

constexpr uint16_t scaleMask(std::initializer_list<int> semitones) {
    uint16_t m = 0;
    for (int s : semitones) m = static_cast<uint16_t>(m | (1u << s));
    return m;
}

inline constexpr std::array<Scale, 13> kScales = {{
    {"as_built",      "As built",             "Measured pitches of the stones",   0},
    {"bhupali",       "Bhupali",              "Open and calm, five notes",        scaleMask({0,2,4,7,9})},
    {"malkauns",      "Malkauns",             "Deep and nocturnal, five notes",   scaleMask({0,3,5,8,10})},
    {"durga",         "Durga",                "Bright evening, five notes",       scaleMask({0,2,5,7,9})},
    {"yaman",         "Yaman",                "Glowing, raised fourth",           scaleMask({0,2,4,6,7,9,11})},
    {"bhairav",       "Bhairav",              "Dawn, wide steps",                 scaleMask({0,1,4,5,7,8,11})},
    {"todi",          "Todi",                 "Tense and searching",              scaleMask({0,1,3,6,7,8,11})},
    {"kafi",          "Kafi / Dorian",        "Warm and folk-like",               scaleMask({0,2,3,5,7,9,10})},
    {"bhairavi",      "Bhairavi / Phrygian",  "Tender farewell",                  scaleMask({0,1,3,5,7,8,10})},
    {"minor_pent",    "Minor pentatonic",     "Blues-friendly, hard to miss",     scaleMask({0,3,5,7,10})},
    {"whole_tone",    "Whole tone",           "Dreamlike, no home note",          scaleMask({0,2,4,6,8,10})},
    {"slendro_like",  "Slendro-like",         "Near-equal five, gamelan color",   scaleMask({0,2,5,7,10})},
    {"fifths",        "Sa and Pa only",       "Just the drone notes",             scaleMask({0,7})},
}};

inline int findScale(const std::string& key) {
    for (size_t i = 0; i < kScales.size(); ++i)
        if (key == kScales[i].key) return static_cast<int>(i);
    return -1;
}

inline constexpr std::array<const char*, 12> kPitchNames = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

inline int findPitchClass(const std::string& name) {
    for (int i = 0; i < 12; ++i)
        if (name == kPitchNames[i]) return i;
    return -1;
}

struct TuningChoice {
    float referenceA4Hz = 440.0f;
    int scale = 0;      // index into kScales
    int rootPc = 9;     // Sa. 9 = A, as in the Belur measurements
    bool just = true;   // Whole-number ratios above Sa instead of equal steps

    // Pitch of a pillar measured at `hzAt440`
    float frequency(float hzAt440) const {
        const float a4 = referenceA4Hz;
        const uint16_t mask = kScales[scale].mask;
        if (!mask) return hzAt440 * (a4 / 440.0f);
        const float fromRoot = 69.0f - static_cast<float>(rootPc) + 12.0f * std::log2(hzAt440 / 440.0f);
        const int nearest = static_cast<int>(std::lround(fromRoot));
        int best = nearest;
        float distance = 99.0f;
        for (int s = nearest - 6; s <= nearest + 6; ++s) {
            if (!(mask >> (((s % 12) + 12) % 12) & 1)) continue;
            const float d = std::abs(static_cast<float>(s) - fromRoot);
            if (d < distance) { distance = d; best = s; }
        }
        return fromSa(best);
    }

    // `semitones` above the Sa in MIDI octave -1
    float fromSa(int semitones) const {
        static constexpr float kJust[12] = {
            1.0f, 16.0f/15, 9.0f/8, 6.0f/5, 5.0f/4, 4.0f/3, 45.0f/32, 3.0f/2, 8.0f/5, 5.0f/3, 9.0f/5, 15.0f/8};
        const float root = referenceA4Hz * std::exp2((static_cast<float>(rootPc) - 69.0f) / 12.0f);
        const int pc = ((semitones % 12) + 12) % 12;
        const int octave = (semitones - pc) / 12;
        const float step = just ? kJust[pc] : std::exp2(static_cast<float>(pc) / 12.0f);
        return root * step * std::exp2(static_cast<float>(octave));
    }

    bool operator==(const TuningChoice&) const = default;
};

} // namespace temple
