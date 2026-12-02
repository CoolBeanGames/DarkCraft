#pragma once
#include <windows.h>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace darkcraft {
struct WorldChoice {
    std::filesystem::path path;
    std::uint32_t seed;
};
class WorldLock {
public:
    explicit WorldLock(const std::filesystem::path& world);
    ~WorldLock();
    WorldLock(const WorldLock&)=delete;
    WorldLock& operator=(const WorldLock&)=delete;
private:
    HANDLE handle_=INVALID_HANDLE_VALUE;
};

std::optional<WorldChoice> chooseWorld(HINSTANCE instance, const std::filesystem::path& saves,
                                       const std::filesystem::path& capture = {});
}
