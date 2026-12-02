#pragma once

#include "world.hpp"

#include <windows.h>
#include <filesystem>
#include <string>

namespace darkcraft {
struct BugContext {
    Vec3 feet;
    float yaw, pitch, fps, frameMs;
    int width, height;
    std::string worldId;
    std::uint32_t seed;
};
std::string captureBug(const BugContext& context, const std::filesystem::path& root, HWND owner=nullptr);
}
