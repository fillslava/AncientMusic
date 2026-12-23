#include "dsp/AudioEngine.h"
#include "dsp/WavWriter.h"

#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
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

    // 4. All 7 swappable pillar instrument models produce clean stereo audio
    const InstrumentType allInst[] = {
        InstrumentType::ModalBell, InstrumentType::BansuriFlute, InstrumentType::PipeOrgan,
        InstrumentType::RubbedStone, InstrumentType::ProfileWavetable, InstrumentType::BreathDrone, InstrumentType::GlassMallet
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
        check(std::abs(fNear - 48000*2.0/343) < 1.1 && std::abs(fFar - 48000*12.0/343) < 1.1,
              "Impulse height is absolute, within one frame of the physical path");
        check(mNear.estimatedRT60 > 0.5f, "Belur stone hall impulse response has realistic RT60 (" +
              std::to_string(mNear.estimatedRT60) + " s)");
    }

    {
        AudioEngine voice;
        voice.initialize(TemplePresetId::Belur42, "data");
        voice.setMicEnabled(true); // Offline test input, no OS capture.
        voice.setVoiceResonance(false);
        std::vector<float> mic(48000), stereo(96000);
        for (size_t n=0;n<9600;++n) mic[n] = .15f*std::sin(float(n)*6.2831853f*180/48000);
        auto listen = [&](bool hall, float wet, float gain, float offset) {
            voice.silenceAll();
            voice.setListenerPose({{offset,1.6f,0},0});
            voice.setMicGain(gain);
            voice.setMicVoiceWetMix(wet);
            auto settings=voice.acousticsParams();
            settings.roomEnabled=hall;
            voice.setAcousticsParams(settings);
            voice.processRealtimeBlock(mic.data(),stereo.data(),48000);
            double tail=0;
            for(size_t i=28800;i<stereo.size();++i) tail+=stereo[i]*stereo[i];
            return tail;
        };
        check(listen(false,0,1,0)==0 && std::abs(stereo[160])>.001f,"Dry microphone monitor");
        auto dry=stereo;
        listen(false,0,.5f,0);
        check(std::abs(stereo[160]/dry[160]-.5f)<.005f,"Gain affects monitored voice");
        check(listen(false,1,1,0)==0 && stereo[160]==0,"Room-only monitor suppresses dry voice");
        check(listen(true,1,1,0)>.0001 && stereo[160]==0,"Reflected mic audible after singing stops");
        auto centre=stereo;
        check(listen(true,1,1,9)>.0001 && centre!=stereo,"Singing near a wall changes room response");
        voice.setListenerPose({{99,1.6f,-99},0});
        check(voice.listenerPose().pos.x<12 && voice.listenerPose().pos.z>-12,"Stay inside the room");
        voice.setListenerPose({{2.4f,1.6f,2.4f},0});
        check(voice.listenerPose().pos.x>2.9f,"Cannot enter a central pillar");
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

    {
        engine.silenceAll();
        engine.setSyntheticVocal(true, 73.42f);
        std::vector<float> audio;
        engine.renderOffline(0.5f, audio);
        check(std::abs(engine.snapshotTelemetry().detectedMicHz - 73.42f) < 1.0f, "YIN tracks low D2");
        engine.setSyntheticVocal(false);
        engine.renderOffline(0.1f, audio);
        auto end = engine.snapshotTelemetry();
        check(!end.micVoiced && end.sympatheticallyExcitedPillars.empty(), "Disabling chant clears mic display");
        engine.setSequenceMode(SequenceMode::AllTogether);
        engine.startSequencer();
        engine.silenceAll();
        engine.renderOffline(.1f, audio);
        check(!engine.sequencerRunning() && std::all_of(audio.begin(), audio.end(), [](float s) { return s == 0; }),
              "Silence stops the sequencer and clears the room");
    }
    {
        std::ifstream file(engine.dataDir() / "river-of-steps.json");
        auto example = Score::parse(nlohmann::json::parse(file), engine.temple(), 48000);
        engine.loadScore(example, false);
        std::vector<float> audio;
        engine.renderOffline(0.1f, audio);
        check(!example.hits.empty() && engine.temple().findPillarById(41)->instrument == InstrumentType::GlassMallet &&
              std::all_of(audio.begin(), audio.end(), [](float s) { return s == 0; }),
              "Load sounds maps the example without playing it");
        nlohmann::json args = {
            {"bpm",120}, {"duration_sec",1.0}, {"voices", {{"glass_mallet", {39,41}}}},
            {"events", {{1,39,0.5}, {0.5,41,0.6}, {0.5,39,0.4}}}
        };
        auto score = Score::parse(args, engine.temple(), 48000);
        check(score.hits.size() == 3 && score.hits[0].frame == 12000 && score.hits[1].frame == 12000 &&
              score.hits[2].frame == 24000, "Fractional beats, chords and unsorted score events");
        engine.loadScore(score, true);
        engine.renderOffline(1, audio);
        check(std::all_of(audio.begin(), audio.begin()+24000, [](float s) { return s == 0; }) &&
              !engine.snapshotTelemetry().scorePlaying && engine.snapshotTelemetry().activeWavefronts.size() == 3,
              "Score respects a leading rest, plays all three strikes and finishes");
        engine.loadScore(score, true);
        engine.recorder().start(48000);
        std::vector<float> block(2*375);
        for (int i = 0; i < 128; ++i) engine.processRealtimeBlock(nullptr, block.data(), 375);
        auto take = engine.recorder().finish();
        check(take == audio && !engine.recorder().recording(), "Recorded live callback matches offline score across block sizes");
        TakeRecorder small;
        small.start(1);
        small.capture(block.data(), 375);
        check(small.full() && small.finish().size() == 360, "Recorder caps length at three minutes");
        auto& waves = engine.waveField();
        float untouched = 0;
        for (int col = 0; col < kWaveHistoryFrames; ++col)
            for (int y = 0; y < kVerticalTiers; ++y)
                untouched += std::abs(waves.historySample(y, col, 0));
        check(untouched == 0, "Untouched pillar has independent zero wave history");
    }

    {
        check(engine.loadTemplePreset(TemplePresetId::Halebidu125), "Loaded Halebidu");
        const auto& hall=engine.temple();
        check(hall.pillars().size()==125 && hall.room().mirrorDomeAcrossZ, "Twin canopy and 125 voices");
        bool valid=true;
        for (const auto& p : hall.pillars()) {
            auto pos=hall.walkablePosition({p.position.x,1.6f,p.position.z});
            valid &= std::hypot(pos.x-p.position.x,pos.z-p.position.z) > p.baseRadiusM;
            valid &= std::abs(p.position.x)<hall.room().lengthM*.5f &&
                     std::abs(p.position.z)<hall.room().widthM*.5f;
            for (const auto& q : hall.pillars())
                if (q.id!=p.id) valid &= std::hypot(p.position.x-q.position.x,p.position.z-q.position.z)
                                          > 1.74f*(p.baseRadiusM+q.baseRadiusM);
        }
        check(valid, "Separate playable posts with clearance for the listener");
        engine.strikeAllPillars(.4f);
        std::vector<float> chord;
        engine.renderOffline(.6f,chord,true);
        float rms=0,peak=0;
        check(isBufferFiniteAndNonZero(chord,rms,peak) && engine.snapshotTelemetry().activeWavefronts.size()==125,
              "All 125 strikes survive audio and visual processing");
        engine.loadTemplePreset(TemplePresetId::Stonehenge);
        const auto& stones=engine.temple().pillars();
        bool pairs=stones.size()==40 && engine.temple().bluestones().size()==66;
        for (size_t i=30;i+1<stones.size();i+=2)
            pairs &= stones[i].heightM==stones[i+1].heightM &&
                     std::abs(std::hypot(stones[i].position.x-stones[i+1].position.x,
                                         stones[i].position.z-stones[i+1].position.z)-2.7f)<.001f;
        check(pairs, "Five paired trilithons and two bluestone settings");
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
