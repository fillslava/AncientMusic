#include "core/MusicLab.h"
#include "core/PillarShape.h"

#include <algorithm>
#include <cmath>

namespace temple {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;
constexpr double kBeatsPerBar = 4.0;

double wrap01(double x) { return x - std::floor(x); }

// Off-steps move later, up to two thirds of the way through each pair.
double swungStep(int64_t step, int perBeat, float swing) {
    double at = static_cast<double>(step) / perBeat;
    if ((step & 1) && perBeat % 2 == 0) at += swing / (3.0 * perBeat);
    return at;
}
}

float rippleEdge(RippleShape shape, float angle) {
    if (shape == RippleShape::Circle) return 1.0f;
    if (shape == RippleShape::Star) {
        // Five points. A straight edge runs from each point to the notch beside it.
        const float half = kTwoPi / 10.0f, inner = 0.42f;
        const float a = std::abs(std::remainder(angle, kTwoPi / 5.0f));
        return inner * std::sin(half) / (std::sin(a) + inner * std::sin(half - a));
    }
    const float side = kTwoPi / (shape == RippleShape::Square ? 4.0f : 3.0f);
    // Squares stand on a flat side, triangles point along -Z.
    const float turn = shape == RippleShape::Square ? 0.0f : 0.25f * kTwoPi;
    return std::cos(0.5f * side) / std::cos(std::remainder(angle - turn, side));
}

void MusicLab::reset(const TempleModel& hall) {
    s_ = {};
    size_t tiers = 0;
    for (const auto& p : hall.pillars()) tiers += p.tierCount;
    marks_.clear();
    marks_.reserve(2 * std::max({tiers, hall.pillars().size(), static_cast<size_t>(kVerticalTiers)}));
    running_ = false;
    dirty_ = true;
    beat_ = phase_ = 0.0;
    carvedCount_ = clicks_ = 0;
    clearLoop();
}

void MusicLab::configure(const LabSettings& s) {
    const bool newSeed = s.seed != s_.seed;
    s_ = s;
    s_.bpm = std::clamp(s.bpm, 20.0f, 300.0f);
    s_.turnBeats = std::max(0.5f, s.turnBeats);
    s_.arms = std::clamp(s.arms, 1, 8);
    s_.climbBeats = std::clamp(s.climbBeats, 0.05f, 16.0f);
    s_.loopBars = std::clamp(s.loopBars, 1, 16);
    if (newSeed) rng_ = s_.seed * 2654435761u | 1u;
    dirty_ = true;
}

float MusicLab::random() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ >> 8) / 16777216.0f;
}

double MusicLab::stepBeat(int64_t step) const { return swungStep(step, 4, s_.swing); }

bool MusicLab::wantsToRun() const {
    if (loopState_ == LoopState::Recording) return true;
    return s_.playing && (s_.reader != ReaderMode::Off || s_.grid || s_.click ||
                          (loopCount_ > 0 && !s_.loopMute));
}

void MusicLab::restart() {
    beat_ = phase_ = 0.0;
    nextStep_ = nextClick_ = 0;
    crowdedStep_ = -1;
    crowd_ = 0;
    rng_ = s_.seed * 2654435761u | 1u;
    // Notes kept for a later pass belong to a clock that no longer exists.
    firstPass_.fill(0);
}

void MusicLab::stop() {
    if (loopState_ == LoopState::Recording || loopState_ == LoopState::Waiting)
        loopState_ = loopCount_ ? LoopState::Playing : LoopState::Empty;
    s_.playing = running_ = false;
    clicks_ = 0;
}

void MusicLab::toggleRecord() {
    switch (loopState_) {
        case LoopState::Empty:
            layer_ = 1;
            loopState_ = running_ ? LoopState::Recording : LoopState::Waiting;
            break;
        case LoopState::Playing:
            ++layer_;
            loopState_ = running_ ? LoopState::Recording : LoopState::Waiting;
            break;
        case LoopState::Waiting:
        case LoopState::Recording: {
            const bool used = std::any_of(loop_.begin(), loop_.begin() + loopCount_,
                                          [&](const LoopNote& n) { return n.layer == layer_; });
            if (!used) layer_ = std::max(0, layer_ - 1);
            loopState_ = loopCount_ ? LoopState::Playing : LoopState::Empty;
            break;
        }
    }
}

void MusicLab::undoLayer() {
    int kept = 0;
    for (int i = 0; i < loopCount_; ++i) {
        if (loop_[i].layer == layer_) continue;
        loop_[kept] = loop_[i];
        firstPass_[kept++] = firstPass_[i];
    }
    loopCount_ = kept;
    ++loopVersion_;
    layer_ = std::max(loopState_ == LoopState::Recording ? 1 : 0, layer_ - 1);
    if (!loopCount_ && loopState_ == LoopState::Playing) loopState_ = LoopState::Empty;
}

void MusicLab::clearLoop() {
    loopCount_ = layer_ = 0;
    ++loopVersion_;
    loopState_ = LoopState::Empty;
}

void MusicLab::loadLoop(const LoopNote* notes, int count) {
    clearLoop();
    loopCount_ = std::clamp(count, 0, static_cast<int>(kMaxLoopNotes));
    std::copy_n(notes, loopCount_, loop_.begin());
    firstPass_.fill(0);
    for (int i = 0; i < loopCount_; ++i) layer_ = std::max(layer_, loop_[i].layer);
    if (loopCount_) loopState_ = LoopState::Playing;
}

bool MusicLab::played(int pillar, float velocity, int touch) {
    if (loopState_ == LoopState::Waiting) {
        // The first note starts the clock, so there is no count-in to miss.
        if (!running_) {
            restart();
            running_ = true;
        }
        loopState_ = LoopState::Recording;
    }
    if (loopState_ != LoopState::Recording || loopCount_ >= static_cast<int>(kMaxLoopNotes)) return false;
    const double length = s_.loopBars * kBeatsPerBar;
    const auto pass = static_cast<int64_t>(std::floor(beat_ / length));
    double at = beat_ - pass * length;
    if (s_.loopSnap > 0) at = std::round(at * s_.loopSnap) / s_.loopSnap;
    // The player already heard this one. Repeat it from the next pass on.
    int64_t first = pass + 1;
    if (at >= length) { at -= length; ++first; }
    firstPass_[loopCount_] = first;
    loop_[loopCount_++] = {static_cast<float>(at), pillar, velocity, layer_, touch};
    ++loopVersion_;
    return true;
}

void MusicLab::rebuildMarks(const TempleModel& hall, const std::vector<float>& pitches, const Vec3& listener) {
    dirty_ = false;
    seenListener_ = listener;
    marks_.clear();
    carvedCount_ = 0;
    const auto& pillars = hall.pillars();
    if (pillars.empty()) return;
    const int count = static_cast<int>(pillars.size());
    auto mark = [&](float at, int pillar, float level, int touch) {
        if (marks_.size() + 2 > marks_.capacity()) return;
        if (!s_.thereAndBack) return marks_.push_back({at, pillar, level, touch});
        marks_.push_back({0.5f * at, pillar, level, touch});
        // Both ends belong to the way there and the way back. Sound them once.
        if (at > 0.001f && at < 0.999f) marks_.push_back({static_cast<float>(wrap01(1.0 - 0.5 * at)), pillar, level, touch});
    };

    // The light crosses the parts of the hall that play, not the silent rest.
    auto takesPart = [&](const PillarSpec& p) {
        return (s_.rings & 15) == 0 || (s_.rings >> std::clamp(p.ring - 1, 0, 3) & 1);
    };
    Vec3 low{1e9f, 0, 1e9f}, high{-1e9f, 0, -1e9f};
    for (const auto& p : pillars) {
        if (!takesPart(p)) continue;
        low.x = std::min(low.x, p.position.x);
        low.z = std::min(low.z, p.position.z);
        high.x = std::max(high.x, p.position.x);
        high.z = std::max(high.z, p.position.z);
    }
    if (low.x > high.x) low = high = {}; // This hall has none of the chosen rings.
    center_ = s_.aroundListener ? Vec3{listener.x, 0, listener.z}
                                : Vec3{.5f * (low.x + high.x), 0, .5f * (low.z + high.z)};

    if (s_.reader == ReaderMode::Carving) {
        carvedPillar_ = std::clamp(s_.carvedPillar, 0, count - 1);
        const auto& p = pillars[carvedPillar_];
        const auto& r = p.profileRadius;
        const float widest = *std::max_element(r.begin(), r.end());
        const float base = carvedPillar_ < static_cast<int>(pitches.size()) ? pitches[carvedPillar_] : p.baseHzAt440;
        auto play = [&](int tier) {
            if (carvedCount_ >= static_cast<int>(carved_.size())) return;
            // Width sets pitch: half as wide sounds an octave higher.
            const float hz = base * widest / r[tier];
            int best = carvedPillar_;
            float distance = 1e9f;
            for (int i = 0; i < count && i < static_cast<int>(pitches.size()); ++i) {
                const auto& q = pillars[i].position;
                const float cents = std::abs(1200.0f * std::log2(pitches[i] / hz));
                const float away = std::hypot(q.x - p.position.x, q.z - p.position.z);
                const float d = cents + 1.5f * away; // Among equals take the closest
                if (d < distance) { distance = d; best = i; }
            }
            const float at = static_cast<float>(tier) / kVerticalTiers;
            carved_[carvedCount_++] = {at, best};
            mark(at, best, 0.65f + 0.35f * r[tier] / widest, Touch::Whole);
        };
        if (s_.ownStone) {
            for (int i = 0; i < p.tierCount; ++i) {
                carved_[carvedCount_++] = {p.tiers[i].low, carvedPillar_, i};
                mark(p.tiers[i].low, carvedPillar_, 1.0f, i + 1);
            }
            return;
        }
        play(0);
        for (int i = 1; i + 1 < kVerticalTiers; ++i) {
            const bool ridge = r[i] > r[i - 1] && r[i] >= r[i + 1];
            const bool groove = r[i] < r[i - 1] && r[i] <= r[i + 1];
            if (ridge || groove) play(i);
        }
        return;
    }

    if (s_.reader == ReaderMode::Rise) {
        // Every pillar starts at the floor. A short one is done early.
        reach_ = 1.0f;
        for (const auto& p : pillars) if (takesPart(p)) reach_ = std::max(reach_, p.position.y + p.heightM);
        for (int i = 0; i < count; ++i) {
            const auto& p = pillars[i];
            if (!(s_.rings >> std::clamp(p.ring - 1, 0, 3) & 1)) continue;
            for (int t = 0; t < p.tierCount; ++t) mark(p.tiers[t].low * p.heightM / reach_, i, 1.0f, t + 1);
        }
        return;
    }

    const float angle = s_.sweepAngle * kTwoPi / 360.0f;
    const float ux = std::cos(angle), uz = std::sin(angle);
    float from = 1e9f, to = -1e9f, far = 1.0f; // from > to when nothing takes part
    for (const auto& p : pillars) {
        if (!takesPart(p)) continue;
        const float dx = p.position.x - center_.x, dz = p.position.z - center_.z;
        from = std::min(from, dx * ux + dz * uz);
        to = std::max(to, dx * ux + dz * uz);
        far = std::max(far, std::hypot(dx, dz) / (s_.reader == ReaderMode::Ripple
                                                  ? rippleEdge(s_.rippleShape, std::atan2(dz, dx)) : 1.0f));
    }
    if (s_.reader == ReaderMode::Sweep) {
        if (from > to) from = to = 0.0f;
        const float margin = 0.02f * (to - from) + 0.1f;
        sweepFrom_ = from - margin;
        reach_ = 0.5f * (to - from) + margin;
    } else {
        reach_ = 1.03f * far;
    }
    for (int i = 0; i < count; ++i) {
        const auto& p = pillars[i];
        if (!(s_.rings >> std::clamp(p.ring - 1, 0, 3) & 1)) continue;
        const float dx = p.position.x - center_.x, dz = p.position.z - center_.z;
        float at = 0.0f;
        if (s_.reader == ReaderMode::Radar) at = static_cast<float>(wrap01(std::atan2(dz, dx) / kTwoPi));
        else if (s_.reader == ReaderMode::Ripple)
            at = std::hypot(dx, dz) / (reach_ * rippleEdge(s_.rippleShape, std::atan2(dz, dx)));
        else at = (dx * ux + dz * uz - sweepFrom_) / (2.0f * reach_);
        mark(at, i, 1.0f, s_.touch);
    }
}

int MusicLab::advance(double seconds, const TempleModel& hall, const std::vector<float>& pitches,
                      const Vec3& listener, std::array<Strike, kMaxStrikes>& out) {
    const bool go = wantsToRun();
    if (go && !running_) restart();
    running_ = go;
    if (dirty_ || (s_.aroundListener && std::hypot(listener.x - seenListener_.x, listener.z - seenListener_.z) > .02f))
        rebuildMarks(hall, pitches, listener);
    if (!running_) return 0;

    const double perBeat = 60.0 / s_.bpm;
    const double from = beat_, to = beat_ + seconds / perBeat;
    int found = 0;
    auto strike = [&](int pillar, float velocity, double beat, int touch) {
        if (velocity <= 0.0f || pillar < 0 || pillar >= static_cast<int>(hall.pillars().size())) return;
        const double wait = std::max(0.0, beat - from);
        spreadTouch(hall.pillars()[pillar], touch, [&](int tier, float at, float gain) {
            if (found >= kMaxStrikes) return;
            out[found++] = {pillar, std::clamp(velocity * gain, 0.02f, 1.0f),
                            static_cast<float>((wait + at * s_.climbBeats) * perBeat), tier};
        });
    };

    if (s_.playing && s_.reader != ReaderMode::Off && !marks_.empty()) {
        const double move = (to - from) / s_.turnBeats;
        // Start each pass with a different pillar, so a crowded step does not
        // always choose the same few.
        // In a large hall it also jumps between distant pillars, for the same reason.
        const auto marks = static_cast<int64_t>(marks_.size());
        const int64_t stride = marks <= 128 ? 1 : (marks % 379 ? 379 : 383) % marks;
        const int64_t passes = static_cast<int64_t>(phase_);
        int64_t next = passes * (marks <= 128 ? 5 : 211) % marks;
        const float now = static_cast<float>(phase_ - static_cast<double>(passes));
        const float arms = static_cast<float>(s_.arms), window = static_cast<float>(move * s_.arms) + 1e-3f;
        for (int64_t k = 0; k < marks; ++k) {
            const auto& mark = marks_[next];
            next += stride;
            if (next >= marks) next -= marks;
            // A quick look first, because a large hall has thousands of marks.
            const float rough = ((s_.reverse ? 1.0f - mark.at : mark.at) - now) * arms;
            const float off = rough - std::floor(rough);
            if (off > window && off < 0.999f) continue;
            const double at = s_.reverse ? 1.0 - mark.at : mark.at;
            const double ahead = wrap01((at - phase_) * s_.arms) / s_.arms;
            if (ahead >= move) continue;
            double beat = from + ahead * s_.turnBeats;
            float accent = 1.0f;
            if (s_.snap > 0) {
                const auto step = static_cast<int64_t>(std::ceil(beat * s_.snap - 1e-6));
                if (step != crowdedStep_) { crowdedStep_ = step; crowd_ = 0; }
                if (crowd_ >= s_.density) continue;
                if (s_.chance < 1.0f && random() > s_.chance) continue;
                ++crowd_;
                beat = swungStep(step, s_.snap, s_.swing);
                accent = step % s_.snap == 0 ? 1.0f : 0.72f;
            } else if (s_.chance < 1.0f && random() > s_.chance) {
                continue;
            }
            strike(mark.pillar, s_.level * mark.level * accent * (0.9f + 0.2f * random()), beat, mark.touch);
        }
        phase_ += move;
    }

    while (stepBeat(nextStep_) < to) {
        if (s_.playing && s_.grid) {
            for (const auto& row : s_.rows) {
                if (row.pillar < 0 || row.mute || row.length < 1) continue;
                const float level = row.level[nextStep_ % std::min(row.length, kMaxGridSteps)];
                if (level <= 0.0f || (row.chance < 1.0f && random() > row.chance)) continue;
                strike(row.pillar, level, stepBeat(nextStep_), row.touch);
            }
        }
        ++nextStep_;
    }

    if (loopCount_ && !s_.loopMute) {
        const double length = s_.loopBars * kBeatsPerBar;
        const auto pass = static_cast<int64_t>(std::floor(from / length));
        for (int i = 0; i < loopCount_; ++i) {
            if (loop_[i].beat >= length) continue; // Hidden while the loop is shorter
            for (int64_t p = pass; p <= pass + 1; ++p) {
                const double at = p * length + loop_[i].beat;
                if (p >= firstPass_[i] && at >= from && at < to)
                    strike(loop_[i].pillar, loop_[i].velocity, at, loop_[i].touch);
            }
        }
    }

    while (static_cast<double>(nextClick_) < to) {
        if (s_.click) clicks_ = nextClick_ % 4 == 0 ? 3 : 1;
        ++nextClick_;
    }
    beat_ = to;
    return found;
}

bool MusicLab::clickDue(bool& accent) {
    const int due = clicks_;
    clicks_ = 0;
    accent = due & 2;
    return due & 1;
}

LabView MusicLab::view() const {
    LabView v;
    v.running = running_;
    v.beat = beat_;
    double at = wrap01(phase_);
    if (s_.reverse) at = 1.0 - at;
    if (s_.thereAndBack) at = 1.0 - std::abs(2.0 * at - 1.0);
    v.phase = static_cast<float>(at);
    v.center = center_;
    v.reach = reach_;
    v.sweepFrom = sweepFrom_;
    v.loop = loopState_;
    v.loopNotes = loopCount_;
    v.loopLayers = layer_;
    v.loopBeat = static_cast<float>(std::fmod(beat_, s_.loopBars * kBeatsPerBar));
    v.gridStep = running_ ? nextStep_ - 1 : -1;
    v.carved = carved_;
    v.carvedCount = carvedCount_;
    v.carvedPillar = carvedPillar_;
    return v;
}

} // namespace temple
