#pragma once

#include "blocks.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>
#include <unordered_map>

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
struct CellHash {
    std::size_t operator()(Cell c) const {
        const auto x = std::uint32_t(c.x) * 0x9e3779b1u;
        const auto y = std::uint32_t(c.y) * 0x85ebca77u;
        const auto z = std::uint32_t(c.z) * 0xc2b2ae3du;
        return x ^ y ^ z;
    }
};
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
    BlockState state(Cell cell) const;
    bool damage(Cell cell, float amount);
    bool setStress(Cell cell, float amount);
    float groundDamage(Vec3 feet) const;
    std::vector<Face> exposedFaces() const;
    std::optional<Hit> trace(Vec3 origin, Vec3 direction, float reach) const;

private:
    std::array<Material, width * height * depth> blocks_{};
    std::unordered_map<Cell, BlockState, CellHash> states_;
    static bool contains(Cell cell);
    static int index(Cell cell);
};
}
