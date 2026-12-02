#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace darkcraft {
struct Vec3 {
    float x, y, z;
    Vec3 operator+(Vec3 other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vec3 operator*(float scale) const { return {x * scale, y * scale, z * scale}; }
};
struct Cell {
    int x, y, z;
    bool operator==(const Cell&) const = default;
};
enum class Material : std::uint8_t { air, slate, limestone, ironstone, timber, books, growth, ember, count };
struct Face {
    Cell cell;
    int side;
    Material material;
};
struct Hit { Cell block; Cell adjacent; };
inline constexpr std::array<Cell, 6> neighbors{{
    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
}};

class World {
public:
    static constexpr int width = 40, height = 16, depth = 52;
    static constexpr std::uint32_t defaultSeed = 7241;
    explicit World(std::uint32_t seed = defaultSeed);
    Material get(Cell cell) const;
    bool set(Cell cell, Material material);
    bool overlaps(Vec3 feet) const;
    std::vector<Face> exposedFaces() const;
    std::optional<Hit> trace(Vec3 origin, Vec3 direction, float reach) const;

private:
    std::array<Material, width * height * depth> blocks_{};
    static bool contains(Cell cell);
    static int index(Cell cell);
};
}
