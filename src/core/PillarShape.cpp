#include "core/PillarShape.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace temple {

namespace {
constexpr float kPi = 3.14159265358979323846f;

// Lepakshi's pillars are stacks of blocks. Heights are shares of the shaft and each tone
// lies in the range measured for its family. The width follows: width = constant / tone.
struct Block { float low, high, hz; int sides; };
using Blocks = std::vector<Block>;

const Blocks& lepakshiBlocks(std::string_view shape) {
    static const Blocks hanging = {{0,.09f,437,4},{.09f,.30f,528,4},{.30f,.40f,549,8},{.40f,.58f,533,4},
                                   {.58f,.68f,549,8},{.68f,.88f,539,4},{.88f,1,508,4}};
    static const Blocks three = {{0,.10f,418,4},{.10f,.29f,462,4},{.29f,.39f,641,8},{.39f,.57f,470,4},
                                 {.57f,.67f,620,8},{.67f,.86f,478,4},{.86f,1,430,4}};
    static const Blocks twin = {{0,.11f,227,4},{.11f,.34f,262,4},{.34f,.50f,338,8},{.50f,.70f,270,4},
                                {.70f,.84f,318,8},{.84f,1,240,4}};
    static const Blocks corner = {{0,.12f,290,4},{.12f,.38f,344,4},{.38f,.52f,430,8},{.52f,.80f,356,4},{.80f,1,330,4}};
    static const Blocks eight = {{0,.12f,392,4},{.12f,.30f,455,4},{.30f,.56f,545,8},{.56f,.66f,430,4},
                                 {.66f,.86f,560,8},{.86f,1,410,4}};
    static const Blocks musician = {{0,.12f,182,4},{.12f,.55f,232,4},{.55f,.62f,215,4},{.62f,.84f,243,8},{.84f,1,218,4}};
    static const Blocks creeper = {{0,.12f,459,4},{.12f,.32f,505,4},{.32f,.46f,647,-16},{.46f,.62f,520,4},
                                   {.62f,.80f,610,-16},{.80f,1,478,4}};
    static const Blocks cloister = {{0,.10f,328,4},{.10f,.42f,560,4},{.42f,.62f,575,8},{.62f,.84f,560,4},{.84f,1,430,4}};
    static const Blocks gate = {{0,.14f,350,4},{.14f,.36f,420,4},{.36f,.48f,540,8},{.48f,.66f,428,4},
                                {.66f,.80f,520,8},{.80f,1,392,4}};
    static const Blocks swing = {{0,.10f,505,4},{.10f,.28f,590,4},{.28f,.52f,745,8},{.52f,.62f,560,4},
                                 {.62f,.86f,760,8},{.86f,1,520,4}};
    static const Blocks wedding = {{0,.11f,238,4},{.11f,.40f,296,4},{.40f,.50f,385,8},{.50f,.72f,300,4},
                                   {.72f,.84f,372,8},{.84f,1,262,4}};
    if (shape == "Hanging Pillar" || shape == "Hall Pillar") return hanging;
    if (shape == "Double Pillar") return twin;
    if (shape == "Corner Pillar") return corner;
    if (shape == "Eight-sided Pillar") return eight;
    if (shape == "Musician Pier") return musician;
    if (shape == "Creeper Pillar") return creeper;
    if (shape == "Cloister Pillar") return cloister;
    if (shape == "Gate Pillar") return gate;
    if (shape == "Swing Pillar") return swing;
    if (shape == "Wedding Pillar") return wedding;
    return three;
}

// Blocks are cut exactly between two width samples, so no sample mixes two of them.
int cutAt(float height) { return static_cast<int>(std::lround(height * kVerticalTiers)); }

std::vector<Course> blockOutline(Blocks blocks) {
    for (auto& b : blocks) {
        b.low = static_cast<float>(cutAt(b.low)) / kVerticalTiers;
        b.high = static_cast<float>(cutAt(b.high)) / kVerticalTiers;
    }
    float mean = 0;
    for (const auto& b : blocks) mean += (b.high - b.low) / b.hz;
    std::vector<Course> out;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const auto& b = blocks[i];
        const float r = 1.0f / (b.hz * mean);
        // Each block has a cut edge above and below, so its stone catches the light.
        const float edge = .007f;
        out.push_back({b.low, r * (i ? .94f : 1.0f), b.sides});
        out.push_back({b.low + edge, r, b.sides});
        out.push_back({b.high - edge, r, b.sides});
        out.push_back({b.high, r * (i + 1 < blocks.size() ? .94f : 1.0f), b.sides});
    }
    out.push_back({1.0f, 0.0f, 4});
    return out;
}

// `cuts` holds count + 1 borders in width samples.
void setTiers(PillarSpec& p, const int* cuts, int count) {
    auto mean = [&](int from, int to) {
        float sum = 0;
        for (int i = from; i < to; ++i) sum += p.profileRadius[i];
        return sum / static_cast<float>(to - from);
    };
    const float whole = mean(0, kVerticalTiers);
    float widest = 0;
    p.tierCount = count;
    for (int k = 0; k < count; ++k) {
        auto& t = p.tiers[k];
        t.low = static_cast<float>(cuts[k]) / kVerticalTiers;
        t.high = static_cast<float>(cuts[k + 1]) / kVerticalTiers;
        t.width = mean(cuts[k], cuts[k + 1]);
        t.ratio = whole / t.width;
        widest = std::max(widest, t.width);
    }
    for (int k = 0; k < count; ++k) p.tiers[k].level = p.tiers[k].width / widest;
}
} // namespace

std::vector<Course> pillarOutline(const PillarSpec& spec, TemplePresetId site) {
    const bool central = spec.ring == 4;
    std::vector<Course> profile;
    if (site == TemplePresetId::Lepakshi) return blockOutline(lepakshiBlocks(spec.shape));
    if (site == TemplePresetId::Belur42 || site == TemplePresetId::Halebidu125) {
        int shaft = central ? 0 : (spec.symmetryFold >= 16 ? -16 : spec.symmetryFold);
        if (site==TemplePresetId::Halebidu125 && spec.symmetryFold==16) shaft=8;
        profile = {{0,1.46f,4},{.028f,1.46f,4},{.035f,1.38f,4},{.045f,1.38f,4},
            {.051f,1.23f,4},{.066f,1.31f,4},{.074f,1.31f,4},{.083f,1.14f,4},
            {.095f,1.14f,4},{.106f,1.04f,4},{.22f,1.04f,4},{.228f,1.14f,4},
            {.239f,1.14f,4},{.25f,1.24f,8},{.26f,1.24f,8},{.269f,1.15f,8},
            {.279f,1.2f,8},{.289f,1.2f,8},{.30f,1.03f,0},{.305f,1.03f,0},
            {.31f,1.14f,0},{.323f,1.16f,0},{.332f,1.09f,0},{.341f,.99f,0},
            {.347f,1.07f,0},{.356f,1.07f,0},{.362f,.96f,shaft}};
        auto fillets = [&](float h, int n, float r) {
            for (int j=0; j<n; ++j, h+=.013f) {
                profile.push_back({h,r,0});
                profile.push_back({h+.003f,r+.105f,0});
                profile.push_back({h+.009f,r+.105f,0});
                profile.push_back({h+.012f,r,0});
            }
        };
        // Turned mirror bands, recessed neck, bell capital, petal corbel and square abacus.
        for(int i=1;i<=12;++i) {
            float u = i/12.f;
            profile.push_back({.362f+.175f*u, .96f-.15f*u-.04f*std::sin(kPi*u),shaft});
        }
        fillets(.541f,3,.85f);
        profile.insert(profile.end(), {{.586f,.84f,shaft},{.652f,.79f,shaft},{.659f,.87f,0}});
        fillets(.665f,central ? 6 : 4,.86f);
        profile.insert(profile.end(), {{.748f,.82f,0},{.764f,.76f,0},{.783f,.76f,0},
            {.791f,.83f,0},{.798f,.98f,0},{.808f,1.13f,0},{.823f,1.26f,0},
            {.837f,1.31f,0},{.851f,1.31f,0},{.857f,1.18f,0},{.862f,1.33f,0},
            {.874f,1.33f,0},{.88f,1.13f,0},{.892f,1.12f,-16},{.927f,1.51f,-16},
            {.936f,1.54f,8},{.942f,1.54f,8},{.95f,1.36f,4},{.972f,1.64f,4},
            {.986f,1.64f,4},{.99f,1.74f,4},{1.f,1.74f,4},{1.f,0.f,4}});
    } else if (site == TemplePresetId::Stonehenge) {
        profile={{0,1.03f,4},{.09f,1.04f,4},{.36f,1,4},{.66f,1.01f,4},
                 {.88f,.95f,4},{.976f,.96f,4},{1,.82f,4},{1,0,4}};
    } else if (site == TemplePresetId::ElCastillo) {
        profile={{0,1.55f,4},{.16f,1.55f,4},{.17f,1.35f,4},{.29f,1.35f,4},
            {.31f,1.07f,4},{.76f,.91f,4},{.78f,1.18f,4},{.85f,1.18f,4},
            {.86f,1.28f,4},{.99f,1.28f,4},{1,1.22f,4},{1,0,4}};
    } else {
        const int shape = central ? 8 : spec.id==17 ? 4 : 0;
        profile={{0,1.31f,4},{.035f,1.31f,4},{.04f,1.19f,4},{.055f,1.19f,4},
            {.071f,1.05f,shape},{.085f,1.12f,shape},{.096f,1,shape},{.878f,.91f,shape},
            {.886f,1,shape},{.895f,.98f,shape},{.912f,.98f,-16},{.967f,1.27f,-16},
            {.976f,1.32f,4},{1,1.32f,4},{1,0,4}};
    }
    return profile;
}

void shapePillar(PillarSpec& p, TemplePresetId site) {
    const auto outline = pillarOutline(p, site);
    auto width = [&](float h) {
        for (size_t i = 1; i < outline.size(); ++i) {
            const auto& a = outline[i - 1];
            const auto& b = outline[i];
            if (h <= b.h && b.h > a.h) return a.r + (b.r - a.r) * std::clamp((h - a.h) / (b.h - a.h), 0.0f, 1.0f);
        }
        return outline.size() > 1 ? outline[outline.size() - 2].r : 1.0f;
    };
    constexpr int kFine = 8;
    for (int i = 0; i < kVerticalTiers; ++i) {
        float sum = 0;
        for (int k = 0; k < kFine; ++k) sum += width((i + (k + .5f) / kFine) / kVerticalTiers);
        p.profileRadius[i] = std::max(.02f, p.baseRadiusM * sum / kFine);
    }
    if (site != TemplePresetId::Lepakshi) return findTiers(p);
    // Here the blocks are known. Two of them may be nearly as wide as each other.
    const auto& blocks = lepakshiBlocks(p.shape);
    std::array<int, kMaxTiers + 1> cuts{};
    for (size_t i = 0; i < blocks.size(); ++i) cuts[i + 1] = cutAt(blocks[i].high);
    setTiers(p, cuts.data(), static_cast<int>(blocks.size()));
}

void findTiers(PillarSpec& p) {
    constexpr int n = kVerticalTiers;
    constexpr int kShortest = 3;
    std::array<double, n + 1> sum{}, square{};
    for (int i = 0; i < n; ++i) {
        const double r = p.profileRadius[i];
        sum[i + 1] = sum[i] + r;
        square[i + 1] = square[i] + r * r;
    }
    const double mean = sum[n] / n;
    // Best cut into even blocks: the misfit inside each block plus a price for every
    // block. Raise the price until few enough blocks are left.
    std::array<int, kMaxTiers + 1> cuts{};
    int count = 0;
    for (double price = .010 * mean * mean;; price *= 1.4) {
        std::array<double, n + 1> cost;
        std::array<int, n + 1> from{}, blocks{};
        cost.fill(1e30);
        cost[0] = 0;
        for (int end = kShortest; end <= n; ++end)
            for (int start = 0; start <= end - kShortest; ++start) {
                if (cost[start] > 1e29) continue;
                const double s = sum[end] - sum[start];
                const double misfit = square[end] - square[start] - s * s / (end - start);
                const double total = cost[start] + misfit + price;
                if (total < cost[end]) { cost[end] = total; from[end] = start; blocks[end] = blocks[start] + 1; }
            }
        if (blocks[n] > kMaxTiers) continue;
        count = blocks[n];
        cuts[count] = n;
        for (int k = count, at = n; k > 0; --k) cuts[k - 1] = at = from[at];
        break;
    }
    setTiers(p, cuts.data(), count);
}

int tierAt(const PillarSpec& p, float height) {
    for (int i = 0; i + 1 < p.tierCount; ++i)
        if (height < p.tiers[i].high) return i;
    return std::max(0, p.tierCount - 1);
}

} // namespace temple
