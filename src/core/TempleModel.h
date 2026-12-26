#pragma once

#include "core/Types.h"
#include <filesystem>
#include <string>
#include <vector>

namespace temple {

struct StandingStone {
    Vec3 position;
    float height, angle;
};

// A block nobody can walk through, seen from above
struct Solid {
    enum class Kind { Wall, Shrine, Sculpture };
    float x0, z0, x1, z1, height;
    Kind kind;
};

class TempleModel {
public:
    TempleModel() = default;

    bool loadPreset(TemplePresetId preset, const std::filesystem::path& dataDir = "data");

    TemplePresetId presetId() const { return presetId_; }
    const std::string& name() const { return name_; }
    const std::string& location() const { return location_; }
    const RoomGeometry& room() const { return room_; }
    const std::vector<PillarSpec>& pillars() const { return pillars_; }
    std::vector<PillarSpec>& pillarsMut() { return pillars_; }
    const std::vector<StandingStone>& bluestones() const { return bluestones_; }
    const std::vector<Solid>& solids() const { return solids_; }
    Vec3 walkablePosition(Vec3 p) const;
    const ListenerPose& defaultListener() const { return defaultListener_; }

    const PillarSpec* findPillarById(int id) const;
    int findPillarIndexById(int id) const;

    // Resolve data directory across repo root, build dir, or explicit override
    static std::filesystem::path resolveDataDir(const std::filesystem::path& hint);

private:
    bool buildBelur42(const std::filesystem::path& dataDir);
    void buildHalebidu125();
    void buildElCastillo();
    void buildStonehenge();
    void buildSuleymaniye();
    void buildLepakshi();

    TemplePresetId presetId_ = TemplePresetId::Belur42;
    std::string name_;
    std::string location_;
    RoomGeometry room_;
    ListenerPose defaultListener_;
    std::vector<PillarSpec> pillars_;
    std::vector<StandingStone> bluestones_;
    std::vector<Solid> solids_;
};

} // namespace temple
