#include "terrain.hpp"

#include <algorithm>
#include <cmath>

namespace darkcraft {
namespace {
std::uint32_t hash(std::uint32_t seed, int x, int y, int z) {
    std::uint32_t h = seed ^ (std::uint32_t(x) * 0x9e3779b9u) ^
        (std::uint32_t(y) * 0x85ebca6bu) ^ (std::uint32_t(z) * 0xc2b2ae35u);
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}
float value(std::uint32_t seed, int x, int y, int z) {
    return float(hash(seed, x, y, z) >> 8) / 16777215.f;
}
struct Axis {
    int cell;
    float t;
};
Axis lattice(int i, int scale) {
    const int base = floorDiv(i, scale);
    const float f = float(i - base * scale) / scale;
    return {base, f * f * (3.f - 2.f * f)};
}
float noise(std::uint32_t seed, int x, int z, int scale) {
    const auto a = lattice(x, scale), b = lattice(z, scale);
    return std::lerp(std::lerp(value(seed, a.cell, 0, b.cell), value(seed, a.cell + 1, 0, b.cell), a.t),
                     std::lerp(value(seed, a.cell, 0, b.cell + 1), value(seed, a.cell + 1, 0, b.cell + 1), a.t), b.t);
}
float noise3(std::uint32_t seed, int x, int y, int z, int scale) {
    const auto a = lattice(x, scale), b = lattice(y, scale), c = lattice(z, scale);
    auto layer = [&](int height) {
        return std::lerp(std::lerp(value(seed, a.cell, height, c.cell), value(seed, a.cell + 1, height, c.cell), a.t),
                         std::lerp(value(seed, a.cell, height, c.cell + 1), value(seed, a.cell + 1, height, c.cell + 1), a.t), c.t);
    };
    return std::lerp(layer(b.cell), layer(b.cell + 1), b.t);
}

bool cave(std::uint32_t seed, int x, int y, int z, int surface) {
    if (y <= minY || (std::abs(x) < 12 && std::abs(z) < 12 && y > surface - 6)) return false;
    const float a = noise3(seed + 71, x, y, z, 18) - .5f;
    const float b = noise3(seed + 97, x, y, z, 21) - .5f;
    const float threshold = y > surface - 3 ? .007f : .013f;
    return a * a + b * b < threshold;
}
}

Biome biomeAt(std::uint32_t seed, int x, int z) {
    const float climate = noise(seed + 133, x, z, 104);
    if (climate < .35f) return Biome::desert;
    return climate > .60f ? Biome::forest : Biome::plains;
}

int surfaceAt(std::uint32_t seed, int x, int z) {
    const float rolling = noise(seed + 13, x, z, 50);
    const float detail = noise(seed + 37, x, z, 15);
    const float ridge = std::max(0.f, noise(seed + 61, x, z, 144) - .57f);
    const int normal = 3 + int(rolling * 10 + detail * 3 + ridge * ridge * 240);
    const float spawnBlend = std::clamp((float(std::max(std::abs(x), std::abs(z))) - 8.f) / 18.f, 0.f, 1.f);
    return int(std::lerp(7.f, float(normal), spawnBlend));
}

TerrainColumn generateColumn(std::uint32_t seed, ChunkKey key) {
    TerrainColumn column;
    const int ox = key.x * chunkSize, oz = key.z * chunkSize;
    for (int z = 0; z < chunkSize; ++z) {
        for (int x = 0; x < chunkSize; ++x) {
            const auto biome = biomeAt(seed, ox + x, oz + z);
            const int surface = surfaceAt(seed, ox + x, oz + z);
            for (int y = minY; y <= surface; ++y) {
                if (cave(seed, ox + x, y, oz + z, surface)) continue;
                Material material = Material::slate;
                if (y > surface - 4) {
                    if (biome == Biome::desert) material = Material::sand;
                    else material = y == surface ? Material::grass : Material::soil;
                }
                column.blocks[columnIndex(x, y, z)] = material;
            }
        }
    }

    // Consider roots beyond the column so a canopy is independent of load order.
    auto plant = [&](int x, int y, int z, Material material) {
        if (x < ox || x >= ox + chunkSize || z < oz || z >= oz + chunkSize || y >= maxY) return;
        auto& cell = column.blocks[columnIndex(x - ox, y, z - oz)];
        if (cell == Material::air || (cell == Material::leaves && material == Material::timber))
            cell = material;
    };
    for (int rz = oz - 3; rz < oz + chunkSize + 3; ++rz) {
        for (int rx = ox - 3; rx < ox + chunkSize + 3; ++rx) {
            const int distance = std::max(std::abs(rx), std::abs(rz));
            if (distance < 5) continue;
            const auto biome = biomeAt(seed, rx, rz);
            const auto h = hash(seed + 167, rx, 0, rz);
            const bool landmark = rx == -3 && rz == 6;
            if (!landmark && (biome == Biome::desert || h % (biome == Biome::forest ? 34 : 250) != 0)) continue;
            const int base = surfaceAt(seed, rx, rz);
            if (cave(seed, rx, base, rz, base)) continue;
            const int shape = landmark ? 0 : int((h >> 12) % 3);
            const int trunk = (shape == 1 ? 6 : 4) + int((h >> 19) % 2);
            for (int y = 1; y <= trunk; ++y) plant(rx, base + y, rz, Material::timber);
            for (int dy = -2; dy <= 1; ++dy) {
                const int radius = shape == 1 ? 1 + (1 - dy) / 2 : (dy == 1 ? 1 : (shape == 2 ? 3 : 2));
                for (int dz = -radius; dz <= radius; ++dz)
                    for (int dx = -radius; dx <= radius; ++dx)
                        if (std::abs(dx) + std::abs(dz) <= radius + (dy < 1))
                            plant(rx + dx, base + trunk + dy, rz + dz, Material::leaves);
            }
            if (shape == 2) {
                plant(rx + 1, base + trunk - 2, rz, Material::timber);
                plant(rx - 1, base + trunk - 1, rz, Material::timber);
            }
        }
    }
    return column;
}
}
