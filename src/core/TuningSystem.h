#pragma once

#include <cmath>
#include <cstdio>
#include <string>

namespace temple {

class TuningSystem {
public:
    float referenceA4Hz = 440.0f;
    int saPitchClass = 9; // A, as in the Belur measurements

    // Scale a frequency measured under A4=440 Hz to the active reference pitch (e.g. 432 Hz)
    float scaleFreq(float baseHzAt440) const {
        return baseHzAt440 * (referenceA4Hz / 440.0f);
    }

    // Sa in octave 2. At Belur that is A2 under the dome (110 Hz at A4=440, 108 Hz at 432).
    float saHz() const {
        return referenceA4Hz * std::exp2((static_cast<float>(saPitchClass) - 33.0f) / 12.0f);
    }

    static float centsBetween(float f1, float f2) {
        if (f1 <= 1e-6f || f2 <= 1e-6f) return 1e6f;
        return 1200.0f * std::log2(f1 / f2);
    }

    float referenceShiftCents() const {
        return centsBetween(referenceA4Hz, 440.0f);
    }

    struct NoteInfo {
        std::string noteName;
        int midiNote = 69;
        float centsOffset = 0.0f;
        std::string swaraName;
    };

    NoteInfo analyzeFrequency(float hz) const {
        NoteInfo info;
        if (hz <= 1.0f) {
            info.noteName = "--";
            info.swaraName = "--";
            return info;
        }

        static const char* kNotes[12] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        static const char* kSwaras[12] = {
            "Sa", "komal re", "Re", "komal ga", "Ga", "Ma",
            "tivra Ma", "Pa", "komal dha", "Dha", "komal ni", "Ni"
        };

        float exactMidi = 69.0f + 12.0f * std::log2(hz / referenceA4Hz);
        int nearestMidi = static_cast<int>(std::lround(exactMidi));
        info.midiNote = nearestMidi;
        info.centsOffset = (exactMidi - static_cast<float>(nearestMidi)) * 100.0f;

        int pc = ((nearestMidi % 12) + 12) % 12;
        int octave = (nearestMidi / 12) - 1;
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%s%d", kNotes[pc], octave);
        info.noteName = buf;

        int swaraIdx = ((nearestMidi - saPitchClass) % 12 + 12) % 12;
        info.swaraName = kSwaras[swaraIdx];
        return info;
    }
};

} // namespace temple
