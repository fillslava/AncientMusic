#include "app/UiPanels.h"
#include "render/PitchColor.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace temple {

namespace {
// Sand on a square plate gathers where the plate stands still, as Chladni showed in
// 1787. Each loud pillar shakes the plate in a mode picked by its pitch.
struct PlateMode { int n, m; float weight, sign; };

std::vector<PlateMode> plateModes(const AudioEngine& engine, const TelemetrySnapshot& telemetry) {
    static constexpr int kShapes[][2] = {{1,2},{1,3},{2,3},{1,4},{2,4},{3,4},{1,5},{2,5},{3,5},{4,5},{1,6},{2,6},{3,6},
                                         {4,6},{5,6},{2,7},{3,7},{4,7},{5,7},{6,7},{3,8},{5,8},{6,8},{7,8}};
    std::vector<std::pair<float, int>> loud;
    for (size_t i = 0; i < telemetry.pillarEnvelopes.size() && i < engine.temple().pillars().size(); ++i)
        if (telemetry.pillarEnvelopes[i] > .003f) loud.push_back({telemetry.pillarEnvelopes[i], static_cast<int>(i)});
    std::sort(loud.rbegin(), loud.rend());
    std::vector<PlateMode> modes;
    float total = 0;
    for (size_t k = 0; k < std::min<size_t>(3, loud.size()); ++k) {
        const float hz = engine.pillarHz(engine.temple().pillars()[loud[k].second]);
        const int i = std::clamp(static_cast<int>(std::lround(5.2f * std::log2(hz / 62.0f))), 0, static_cast<int>(std::size(kShapes)) - 1);
        modes.push_back({kShapes[i][0], kShapes[i][1], loud[k].first, i % 2 ? 1.f : -1.f});
        total += loud[k].first;
    }
    for (auto& m : modes) m.weight /= total;
    return modes;
}

void drawPlate(const AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui, float size) {
    constexpr float kPi = 3.14159265f;
    auto random = [&] {
        ui.sandRandom ^= ui.sandRandom << 13;
        ui.sandRandom ^= ui.sandRandom >> 17;
        ui.sandRandom ^= ui.sandRandom << 5;
        return static_cast<float>(ui.sandRandom >> 8) / 16777216.0f;
    };
    if (ui.sand.empty()) {
        ui.sand.resize(3200);
        for (auto& g : ui.sand) g = {random(), random()};
    }
    const auto modes = plateModes(engine, telemetry);
    const float peak = std::max(telemetry.masterPeakL, telemetry.masterPeakR);
    // Quiet sound moves sand slowly. The square root keeps soft music visible.
    const float push = modes.empty() ? 0.f : std::sqrt(std::min(1.f, peak * 2.5f)) * std::min(.03f, ImGui::GetIO().DeltaTime);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + size, at.y + size}, IM_COL32(24, 19, 17, 255), 6 * ui.scale);
    const float grain = std::max(1.0f, .85f * ui.scale);
    for (auto& g : ui.sand) {
        if (push > 0) {
            // The plate's bend here and its slope. Grains slide to where it stays still.
            float bend = 0, sx = 0, sy = 0;
            for (const auto& m : modes) {
                const float a = m.n * kPi, b = m.m * kPi;
                const float cax = std::cos(a * g.x), cby = std::cos(b * g.y), cbx = std::cos(b * g.x), cay = std::cos(a * g.y);
                bend += m.weight * (cax * cby + m.sign * cbx * cay);
                sx -= m.weight * (a * std::sin(a * g.x) * cby + m.sign * b * std::sin(b * g.x) * cay);
                sy -= m.weight * (b * cax * std::sin(b * g.y) + m.sign * a * cbx * std::sin(a * g.y));
            }
            const float slide = -.07f * push * bend, shake = push * (.22f + .9f * std::abs(bend));
            g.x += std::clamp(slide * sx, -.01f, .01f) + (random() - .5f) * shake;
            g.y += std::clamp(slide * sy, -.01f, .01f) + (random() - .5f) * shake;
            // Fresh sand rains down, and grains that fall off return, so the plate stays covered.
            if (g.x < 0 || g.x > 1 || g.y < 0 || g.y > 1 || random() < .8f * push) g = {random(), random()};
        }
        const ImVec2 p{at.x + 4 + g.x * (size - 8), at.y + 4 + g.y * (size - 8)};
        draw->AddRectFilled(p, {p.x + grain, p.y + grain}, IM_COL32(246, 214, 156, 205));
    }
    draw->AddRect(at, {at.x + size, at.y + size}, IM_COL32(150, 112, 66, 170), 6 * ui.scale);
    ImGui::Dummy({size, size});
}

void drawSpectrum(const AudioEngine& engine, const TelemetrySnapshot& telemetry, float height, float scale) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(24, 19, 17, 255), 6 * scale);
    constexpr int n = TelemetrySnapshot::kSpectrumBins;
    const float span = std::log2(TelemetrySnapshot::kSpectrumHighHz / TelemetrySnapshot::kSpectrumLowHz);
    const float sa = engine.tuning().saHz();
    for (int i = 0; i < n; ++i) {
        const float hz = TelemetrySnapshot::kSpectrumLowHz * std::exp2(span * (i + .5f) / n);
        const auto c = pitchColor(hz, sa);
        const float x0 = at.x + 3 + (width - 6) * i / n, x1 = at.x + 3 + (width - 6) * (i + 1) / n;
        const float h = (height - 6) * telemetry.spectrumBins[i];
        if (h < .5f) continue;
        draw->AddRectFilled({x0, at.y + height - 3 - h}, {std::max(x0 + 1, x1 - 1), at.y + height - 3},
                            ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, .85f}));
    }
    ImGui::Dummy({width, height});
    if (ImGui::IsItemHovered()) {
        const float t = std::clamp((ImGui::GetIO().MousePos.x - at.x - 3) / (width - 6), 0.f, 1.f);
        const float hz = TelemetrySnapshot::kSpectrumLowHz * std::exp2(span * t);
        ImGui::SetTooltip("%.0f Hz   %s", hz, engine.tuning().analyzeFrequency(hz).noteName.c_str());
    }
}

// The pillar seen from the side. Every block has the color of its note and can be played.
void drawBlocks(AudioEngine& engine, const TelemetrySnapshot& telemetry, int pillar, float width, float height, float scale) {
    const auto& p = engine.temple().pillars()[pillar];
    const ImVec2 at = ImGui::GetCursorScreenPos();
    auto* draw = ImGui::GetWindowDrawList();
    ImGui::InvisibleButton("blocks", {width, height});
    const bool over = ImGui::IsItemHovered();
    float widest = 1e-3f;
    for (int i = 0; i < p.tierCount; ++i) widest = std::max(widest, p.tiers[i].width);
    draw->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(24, 19, 17, 255), 6 * scale);
    const float room = height - 8 * scale, base = at.y + height - 4 * scale - (p.hanging ? 4 * scale : 0);
    for (int i = 0; i < p.tierCount; ++i) {
        const auto& t = p.tiers[i];
        const float hz = engine.tierHz(p, i);
        const auto c = pitchColor(hz, engine.tuning().saHz());
        const float half = .5f * (width - 8 * scale) * t.width / widest, mid = at.x + .5f * width;
        const ImVec2 a{mid - half, base - room * t.high + (p.hanging ? 4 * scale * t.high : 0)};
        const ImVec2 b{mid + half, base - room * t.low + (p.hanging ? 4 * scale * t.low : 0) - 1};
        const float y = ImGui::GetIO().MousePos.y;
        const bool here = over && y >= a.y && y < b.y + 1;
        float light = here ? .62f : .40f;
        for (const auto& ring : telemetry.ringingTiers)
            if (ring.pillar == pillar && ring.tier == i) light = std::max(light, std::min(1.1f, .45f + 4 * ring.level));
        draw->AddRectFilled(a, b, ImGui::ColorConvertFloat4ToU32({c.r * light, c.g * light, c.b * light, 1}), 2 * scale);
        const std::string note = pillarNote(engine, p, i);
        const auto size = ImGui::CalcTextSize(note.c_str());
        if (b.y - a.y > size.y * .82f)
            draw->AddText({mid - .5f * size.x, .5f * (a.y + b.y - size.y)}, IM_COL32(255, 246, 230, 235), note.c_str());
        if (!here) continue;
        ImGui::SetTooltip("Block %d   %s   %.1f Hz", i + 1, note.c_str(), hz);
        // Hold the button and slide to run through the blocks.
        static int last = -1;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) last = -1;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsItemActive() && last != i) {
            engine.playPillar(pillar, .85f, i + 1);
            last = i;
        }
    }
}

void drawWave(const AudioEngine& engine, int pillar, float height, float scale) {
    const auto note = pitchColor(engine.pillarHz(engine.temple().pillars()[pillar]), engine.tuning().saHz());
    // Height on the pillar runs upward, time from left to right.
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(24, 19, 17, 255), 6 * scale);
    constexpr int step = 2;
    const float w = (width - 6) / (kWaveHistoryFrames / step), h = (height - 6) / (kVerticalTiers / step);
    for (int t = 0; t < kWaveHistoryFrames; t += step)
        for (int y = 0; y < kVerticalTiers; y += step) {
            const float v = engine.waveField().historySample(y, t, pillar);
            const float a = std::clamp(std::abs(v) * 1.8f, 0.f, 1.f);
            if (a < .04f) continue;
            const ImU32 c = ImGui::ColorConvertFloat4ToU32(v >= 0 ? ImVec4(note.r, note.g, note.b, a)
                                                                  : ImVec4(.34f, .38f, .50f, .8f * a));
            const float x0 = at.x + 3 + (t / step) * w, y0 = at.y + height - 3 - (y / step + 1) * h;
            draw->AddRectFilled({x0, y0}, {x0 + w + .5f, y0 + h + .5f}, c);
        }
    ImGui::Dummy({width, height});
}
} // namespace

void drawInspector(AudioEngine& engine, const TelemetrySnapshot& telemetry, UiState& ui) {
    const auto& io = ImGui::GetIO();
    const float s = ui.scale;
    const auto when = ui.relayout ? ImGuiCond_Always : ImGuiCond_Appearing;
    const float width = 286 * s;
    ImGui::SetNextWindowPos({io.DisplaySize.x - width - 12 * s, 12 * s}, when);
    ImGui::SetNextWindowSize({width, std::min(io.DisplaySize.y - 24 * s, 748 * s)}, when);
    if (!ImGui::Begin("Listen", &ui.showInspector)) {
        ImGui::End();
        return;
    }
    const auto& pillars = engine.temple().pillars();
    if (!pillars.empty()) {
        const int sel = std::clamp(engine.selectedPillarIndex(), 0, static_cast<int>(pillars.size()) - 1);
        const auto& p = pillars[sel];
        const float hz = engine.pillarHz(p);
        const auto note = engine.tuning().analyzeFrequency(hz);
        const auto c = pitchTextColor(hz, engine.tuning().saHz());
        ImGui::TextColored({c.r, c.g, c.b, 1}, "Pillar #%d   %s", p.id, pillarNote(engine, p).c_str());
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("%s, %s. %.1f Hz, %s.", p.shape.c_str(), p.ringName.c_str(), hz, note.swaraName.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("Ring it")) engine.playPillar(sel, .9f, ui.hand ? kHands[ui.hand].touch : Touch::Whole);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##voice", instrumentDisplayName(p.instrument))) {
            for (int i = 0; i < kInstrumentCount; ++i) {
                const auto type = static_cast<InstrumentType>(i);
                if (ImGui::Selectable(instrumentDisplayName(type), type == p.instrument)) engine.setPillarInstrument(p.id, type);
            }
            ImGui::EndCombo();
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Sand on a ringing plate");
        drawPlate(engine, telemetry, ui, std::min(ImGui::GetContentRegionAvail().x, 196 * s));
        ImGui::TextDisabled("Low to high, one color per note");
        drawSpectrum(engine, telemetry, 58 * s, s);
        ImGui::TextDisabled(p.hanging ? "Pillar #%d hangs. Click its blocks." : "Pillar #%d, block by block. Click them.", p.id);
        const float tall = std::max(120 * s, std::min(210 * s, ImGui::GetContentRegionAvail().y));
        drawBlocks(engine, telemetry, sel, 104 * s, tall, s);
        ImGui::SameLine();
        drawWave(engine, sel, tall, s);
    }
    ImGui::End();
}

} // namespace temple
