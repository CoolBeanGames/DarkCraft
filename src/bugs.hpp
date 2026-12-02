#pragma once

#include "world.hpp"

#include <filesystem>
#include <string>

namespace darkcraft {
struct BugContext {
    Vec3 feet;
    float yaw, pitch, fps, frameMs;
    int width, height;
    bool outdoors;
};
std::string captureBug(const BugContext& context, const std::filesystem::path& root);
}
