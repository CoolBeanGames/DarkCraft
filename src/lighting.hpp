#pragma once

#include "world.hpp"

namespace darkcraft {
struct BouncePatch {
    Vec3 position;
    Cell normal;
    std::array<float, 3> energy;
};

std::array<float, 4> voxelOcclusion(const World& world, Face face);
std::vector<BouncePatch> bakeBounces(const World& world, const std::vector<LightSource>& lights,
                                     int bounceCount, int originX, int originZ);
std::array<float, 3> bounceAtFace(const World& world, Face face, const std::vector<BouncePatch>& patches);
}
