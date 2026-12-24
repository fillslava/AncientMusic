#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace temple {

// Writes 16-bit PCM interleaved stereo WAV files with zero external dependencies
inline bool writeStereoWav16(const std::filesystem::path& path,
                             const std::vector<float>& interleavedStereo,
                             uint32_t sampleRate = 48000) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;

    const uint16_t numChannels = 2;
    const uint16_t bitsPerSample = 16;
    const uint32_t byteRate = sampleRate * numChannels * (bitsPerSample / 8);
    const uint16_t blockAlign = numChannels * (bitsPerSample / 8);
    const uint32_t dataSize = static_cast<uint32_t>(interleavedStereo.size() * sizeof(int16_t));
    const uint32_t riffSize = 36 + dataSize;

    auto writeU32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    auto writeU16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };

    out.write("RIFF", 4);
    writeU32(riffSize);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeU32(16); // PCM chunk size
    writeU16(1);  // PCM format
    writeU16(numChannels);
    writeU32(sampleRate);
    writeU32(byteRate);
    writeU16(blockAlign);
    writeU16(bitsPerSample);
    out.write("data", 4);
    writeU32(dataSize);

    std::vector<int16_t> pcm(interleavedStereo.size());
    for (size_t i = 0; i < interleavedStereo.size(); ++i) {
        float s = std::clamp(interleavedStereo[i], -1.0f, 1.0f);
        pcm[i] = static_cast<int16_t>(std::lround(s * 32767.0f)); // Truncation would add distortion to quiet tails
    }
    out.write(reinterpret_cast<const char*>(pcm.data()), dataSize);
    out.close();
    return out.good();
}

} // namespace temple
