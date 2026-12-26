#pragma once

#include "core/TempleModel.h"
#include <glm/glm.hpp>

namespace temple {

struct SiteVertex {
    glm::vec3 position, normal;
    float material;
};

// Static geometry. The cutaway ends before ceilings, arches and overhead lintels.
struct Architecture {
    std::vector<SiteVertex> vertices;
    int cutawayCount = 0;
    // Slabs that keep the sun out, for sites whose daylight is worked out in advance
    struct RoofSlab { float x0, z0, x1, z1, height; };
    std::vector<RoofSlab> roofs;
};

Architecture buildArchitecture(const TempleModel& temple);

} // namespace temple
