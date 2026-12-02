#pragma once

#include "world.hpp"
#include "inventory.hpp"

#include <filesystem>

namespace darkcraft {
class SceneRenderer {
public:
    void rebuild(const World& world);
    void draw(Vec3 eye, float yaw, float pitch, int width, int height, unsigned font,
              const char* overlay, const char* status, bool detailed, bool flashlight, const Hotbar& hotbar, float health) const;
private:
    unsigned mesh_ = 0;
    unsigned textures_[int(Material::count)]{};
};

bool saveFrame(const std::filesystem::path& path, int width, int height);
}
