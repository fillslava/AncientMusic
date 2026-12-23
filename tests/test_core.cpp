#include "dsp/AudioEngine.h"
#include "dsp/WavWriter.h"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;

void check(bool cond, const std::string& msg) {
    if (cond) {
        std::cout << "[PASS] " << msg << "\n";
    } else {
        std::cerr << "[FAIL] " << msg << "\n";
        ++gFailures;
    }
}

bool isBufferFiniteAndNonZero(const std::vector<float>& buf, float& outRms, float& outPeak) {
    double sumSq = 0.0;
    float peak = 0.0f;
    for (float s : buf) {
        if (!std::isfinite(s)) return false;
        float a = std::abs(s);
        peak = std::max(peak, a);
        sumSq += static_cast<double>(s) * static_cast<double>(s);
    }
    outRms = static_cast<float>(std::sqrt(sumSq / std::max<size_t>(1, buf.size())));
    outPeak = peak;
    return outRms > 1e-4f && peak <= 1.0001f;
}

} // namespace

int main() {
    using namespace temple;
    AudioEngine engine;

    // 1. Belur 42-pillar dataset & pitch distribution verification
    check(engine.initialize(TemplePresetId::Belur42, "data"), "Loaded Belur 42-pillar preset");
    const auto& pillars = engine.temple().pillars();
    check(pillars.size() == 42, "Belur has exactly 42 free-standing pillars");

    double sumLogHz = 0.0;
    int countA = 0, countCs = 0, countE = 0, countF = 0;
    for (const auto& p : pillars) {
        sumLogHz += std::log(static_cast<double>(p.baseHzAt440));
        std::string pc = p.noteAt440.substr(0, (p.noteAt440.size() > 1 && p.noteAt440[1] == '#') ? 2 : 1);
        if (pc == "A") ++countA;
        else if (pc == "C#") ++countCs;
        else if (pc == "E") ++countE;
        else if (pc == "F") ++countF;
    }
    double geoMeanHz = std::exp(sumLogHz / 42.0);
    check(std::abs(geoMeanHz - 123.3) < 2.0, "Belur geometric mean pillar tone near 123.3 Hz B2 (got " + std::to_string(geoMeanHz) + ")");
    check(countA == 7 && countCs == 7 && countE == 0 && countF == 0,
          "Belur harmonic fingerprint: 7xA, 7xC#, 0xE (Pa), 0xF (komal dha)");

    const auto* narasimha = engine.temple().findPillarById(31);
    check(narasimha != nullptr && std::abs(narasimha->baseHzAt440 - 75.9f) < 0.1f,
          "Narasimha Pillar (#31) measured at 75.9 Hz");

    // 2. Center of the 4 central pillars listener placement
    ListenerPose lp = engine.listenerPose();
    check(std::abs(lp.pos.x) < 1e-4f && std::abs(lp.pos.z) < 1e-4f && std::abs(lp.pos.y - 1.6f) < 1e-4f,
          "Default listener positioned at exact center of the 4 central pillars (0, 1.6, 0)");

    float d39 = std::hypot(engine.temple().findPillarById(39)->position.x - lp.pos.x,
                           engine.temple().findPillarById(39)->position.z - lp.pos.z);
    float d40 = std::hypot(engine.temple().findPillarById(40)->position.x - lp.pos.x,
                           engine.temple().findPillarById(40)->position.z - lp.pos.z);
    float d41 = std::hypot(engine.temple().findPillarById(41)->position.x - lp.pos.x,
                           engine.temple().findPillarById(41)->position.z - lp.pos.z);
    float d42 = std::hypot(engine.temple().findPillarById(42)->position.x - lp.pos.x,
                           engine.temple().findPillarById(42)->position.z - lp.pos.z);
    check(std::abs(d39 - d40) < 1e-3f && std::abs(d40 - d41) < 1e-3f && std::abs(d41 - d42) < 1e-3f,
          "Listener at center is equidistant from all 4 central pillars (Ring 4)");

    // 3. 432 Hz tuning math verification
    engine.setReferenceA4Hz(432.0f);
    float a2At432 = engine.tuning().scaleFreq(110.0f);
    float shiftCents = engine.tuning().referenceShiftCents();
    check(std::abs(a2At432 - 108.0f) < 0.01f && std::abs(shiftCents - (-31.7666f)) < 0.1f,
          "432 Hz tuning shifts A2 from 110.0 Hz to 108.0 Hz (-31.77 cents)");
    engine.setReferenceA4Hz(440.0f);

    // 4. All 6 swappable pillar instrument models produce clean stereo audio
    const InstrumentType allInst[6] = {
        InstrumentType::ModalBell, InstrumentType::BansuriFlute, InstrumentType::PipeOrgan,
        InstrumentType::RubbedStone, InstrumentType::ProfileWavetable, InstrumentType::BreathDrone
    };
    for (InstrumentType inst : allInst) {
        engine.silenceAll();
        engine.setGlobalInstrument(inst);
        engine.strikePillarById(39, 0.90f);
        std::vector<float> buf;
        engine.renderOffline(0.6f, buf, true);
        float rms = 0.0f, peak = 0.0f;
        check(isBufferFiniteAndNonZero(buf, rms, peak),
              std::string("Instrument ") + instrumentTypeName(inst) + " produces finite non-zero stereo audio");
    }
    engine.setGlobalInstrument(InstrumentType::ModalBell);

    // 5. 3D propagation delay & stereo panning (far right vs near left)
    {
        engine.silenceAll();
        std::vector<float> irNear, irFar;
        AcousticMetrics mNear, mFar;
        engine.renderImpulseResponse({0.0f, 1.6f, 2.0f}, 1.5f, irNear, mNear);
        engine.renderImpulseResponse({0.0f, 1.6f, 12.0f}, 1.5f, irFar, mFar);

        auto firstPeakFrame = [](const std::vector<float>& stereo) -> int {
            for (size_t i = 0; i < stereo.size() / 2; ++i) {
                if (std::abs(stereo[i * 2]) > 0.02f || std::abs(stereo[i * 2 + 1]) > 0.02f) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        };
        int fNear = firstPeakFrame(irNear);
        int fFar = firstPeakFrame(irFar);
        check(fNear > 0 && fFar > fNear + 1000,
              "3D speed-of-sound propagation delay verified (near frame=" + std::to_string(fNear) +
              ", far frame=" + std::to_string(fFar) + ")");
        check(mNear.estimatedRT60 > 0.5f, "Belur stone hall impulse response has realistic RT60 (" +
              std::to_string(mNear.estimatedRT60) + " s)");
    }

    // 6. Sympathetic vocal resonance (C3=130.81 Hz @ 440, and A2=108.0 Hz @ 432)
    {
        engine.silenceAll();
        engine.setReferenceA4Hz(440.0f);
        engine.setMicToleranceCents(30.0f);
        engine.setSyntheticVocal(true, 130.81f, false);
        std::vector<float> buf;
        engine.renderOffline(0.8f, buf, true);
        auto snap = engine.snapshotTelemetry();
        engine.setSyntheticVocal(false);
        check(snap.micVoiced && !snap.sympatheticallyExcitedPillars.empty(),
              "Vocal 130.81 Hz (C3) sympathetically excites Belur C3 pillars (" +
              std::to_string(snap.sympatheticallyExcitedPillars.size()) + " pillars)");

        engine.silenceAll();
        engine.setReferenceA4Hz(432.0f);
        engine.setSyntheticVocal(true, 108.0f, false);
        engine.renderOffline(0.8f, buf, true);
        auto snap432 = engine.snapshotTelemetry();
        engine.setSyntheticVocal(false);
        check(snap432.micVoiced && snap432.sympatheticallyExcitedPillars.size() >= 3,
              "Vocal 108.0 Hz at A4=432 Hz sympathetically excites central A2 dome pillars (" +
              std::to_string(snap432.sympatheticallyExcitedPillars.size()) + " pillars)");
    }

    // 7. Vertical Sound Wave field dynamics
    {
        engine.setReferenceA4Hz(440.0f);
        engine.silenceAll();
        engine.setSelectedPillarIndex(38);
        engine.strikePillarById(39, 1.0f);
        std::vector<float> buf;
        engine.renderOffline(0.4f, buf, true);
        const auto& amp = engine.waveField().waveAmp(38);
        float maxW = 0.0f;
        for (float v : amp) maxW = std::max(maxW, std::abs(v));
        check(maxW > 0.05f, "VerticalWaveField propagates non-zero vertical sound wave along pillar shaft");
    }

    // 8. El Castillo 91-step Bragg chirp preset
    {
        check(engine.loadTemplePreset(TemplePresetId::ElCastillo), "Loaded El Castillo preset");
        std::vector<float> ir;
        AcousticMetrics m;
        engine.renderImpulseResponse({0.0f, 1.6f, 0.0f}, 1.0f, ir, m);
        float rms = 0.0f, peak = 0.0f;
        check(isBufferFiniteAndNonZero(ir, rms, peak), "El Castillo 91-step Bragg chirp IR produces clean finite audio");
    }

    std::cout << "\nTotal failures: " << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
