#pragma once

#include "blocks.hpp"

#include <cstdint>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

namespace darkcraft {
inline constexpr int chunkSize = 8, seaLevel = 0;
inline constexpr int minY = seaLevel - 64, maxY = seaLevel + 128;
inline constexpr int bounceStepRange = 4;
inline constexpr int lightChunkReach = [] {
    int reach = 1;
    for (const auto& material : catalog)
        while (material.emission > 0 && reach * chunkSize < material.lightRange + 2 * bounceStepRange) ++reach;
    return reach;
}();
inline constexpr int columnCells = chunkSize * chunkSize * (maxY - minY);

struct ChunkKey {
    int x, z;
    bool operator==(const ChunkKey&) const = default;
};
struct ChunkHash {
    std::size_t operator()(ChunkKey key) const {
        return (std::uint64_t(std::uint32_t(key.x)) * 0x9e3779b1u) ^
               (std::uint64_t(std::uint32_t(key.z)) * 0x85ebca77u);
    }
};
constexpr int floorDiv(int value, int divisor) {
    const int q = value / divisor;
    return q - (value % divisor < 0);
}
constexpr ChunkKey chunkAt(int x, int z) { return {floorDiv(x, chunkSize), floorDiv(z, chunkSize)}; }
constexpr int columnIndex(int localX, int y, int localZ) {
    return ((y - minY) * chunkSize + localZ) * chunkSize + localX;
}

enum class Biome { desert, plains, forest, ocean, tundra, mountain, iceMountain };
enum class Dimension { overworld, sorrow };
struct TerrainColumn {
    std::array<Material, columnCells> blocks{};
    std::unordered_map<int, BlockState> states;
    std::unordered_set<int> lights;
};
Biome biomeAt(std::uint32_t seed, int x, int z);
int surfaceAt(std::uint32_t seed, int x, int z);
ChunkKey spawnSite(std::uint32_t seed);
TerrainColumn generateColumn(std::uint32_t seed, ChunkKey key, Dimension dimension=Dimension::overworld);
int sorrowFloor(std::uint32_t seed,int x,int z);
}
