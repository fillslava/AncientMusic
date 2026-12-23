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
};

Architecture buildArchitecture(const TempleModel& temple);

} // namespace temple
