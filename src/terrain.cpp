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
    if (y <= minY + 4 || (std::abs(x) < 12 && std::abs(z) < 12 && y > surface - 6)) return false;
    const float a = noise3(seed + 71, x, y, z, 18) - .5f;
    const float b = noise3(seed + 97, x, y, z, 21) - .5f;
    const float threshold = y > surface - 3 ? .007f : .013f;
    return a * a + b * b < threshold;
}
// Grow small connected clusters within the column until its seeded quota is met.
void depositCoal(TerrainColumn& column, std::uint32_t seed, ChunkKey key) {
    std::uint32_t roll = hash(seed + 503, key.x, 0, key.z);
    int remaining = 4 + int(roll % 13);
    auto next = [&] { roll = roll * 1664525u + 1013904223u; return roll; };
    auto vein = [&](int index) {
        std::array<int, 16> cells{};
        int size = 0;
        auto add = [&](int i) {
            if (!remaining || column.blocks[i] != Material::stone) return;
            cells[size++] = i;
            column.blocks[i] = Material::coalOre;
            --remaining;
        };
        add(index);
        for (int i = 0; i < size && remaining > 0; ++i) {
            const int at = cells[i], layer = chunkSize * chunkSize;
            const int x = at % chunkSize, z = at / chunkSize % chunkSize, y = at / layer + minY;
            const std::array<int, 6> steps{
                x > 0 ? at - 1 : at, x < chunkSize - 1 ? at + 1 : at,
                z > 0 ? at - chunkSize : at, z < chunkSize - 1 ? at + chunkSize : at,
                y > minY + 1 ? at - layer : at, y < maxY - 1 ? at + layer : at
            };
            const int offset = int(next() % steps.size());
            for (int j = 0; j < int(steps.size()); ++j) add(steps[(offset + j) % steps.size()]);
        }
    };
    for (int attempt = 0; remaining && attempt < 24; ++attempt) {
        const auto sample = next();
        const int x = int((sample >> 20) % chunkSize), z = int((sample >> 16) % chunkSize);
        const int ceiling = std::min(surfaceAt(seed, key.x * chunkSize + x, key.z * chunkSize + z) - 3, 48);
        const int y = minY + 7 + int((sample >> 1) % (ceiling - (minY + 7) + 1));
        vein(columnIndex(x, y, z));
    }
    for (int i = chunkSize * chunkSize; remaining && i < columnCells; ++i) vein(i);
}
}

Biome biomeAt(std::uint32_t seed, int x, int z) {
    const float climate = noise(seed + 133, x, z, 104);
    if (climate < .35f) return Biome::desert;
    return climate > .60f ? Biome::forest : Biome::plains;
}

int surfaceAt(std::uint32_t seed, int x, int z) {
    const float rolling = noise(seed + 13, x, z, 48);
    const float detail = noise(seed + 37, x, z, 15) - .5f;
    const float grain = noise(seed + 43, x, z, 6) - .5f;
    const float ridge = std::max(0.f, noise(seed + 61, x, z, 144) - .52f);
    const float hills = biomeAt(seed, x, z) == Biome::plains ? .72f : 1.f;
    const float normal = 4.f + rolling * 12.f + (detail * 11.f + grain * 4.f) * hills
        + ridge * ridge * (235.f + detail * 120.f);
    const float spawnBlend = std::clamp((float(std::max(std::abs(x), std::abs(z))) - 1.f) / 12.f, 0.f, 1.f);
    return std::clamp(int(std::round(std::lerp(7.f, normal, spawnBlend))), 1, 108);
}

TerrainColumn generateColumn(std::uint32_t seed, ChunkKey key) {
    TerrainColumn column;
    const int ox = key.x * chunkSize, oz = key.z * chunkSize;
    for (int z = 0; z < chunkSize; ++z) {
        for (int x = 0; x < chunkSize; ++x) {
            const int wx = ox + x, wz = oz + z;
            const auto biome = biomeAt(seed, wx, wz);
            const int surface = surfaceAt(seed, wx, wz);
            const int topsoil = 2 + int(noise(seed + 271, wx, wz, 13) * 4);
            const float gravelCover = noise(seed + 277, wx, wz, 9);
            for (int y = minY; y <= surface; ++y) {
                // Thin surface layers can settle once support is removed.
                if (cave(seed, wx, y, wz, surface)) continue;
                Material material = Material::stone;
                if (y > surface - topsoil) {
                    if (biome == Biome::desert) material = Material::sand;
                    else if (gravelCover > .84f && y >= surface - 1) material = Material::gravel;
                    else material = y == surface ? Material::grass : Material::soil;
                } else if (y > minY + 4) {
                    const float patch = noise3(seed + 307, wx, y, wz, 12);
                    if (patch > .79f) material = Material::gravel;
                    else if (patch < .17f) material = Material::soil;
                    else if (noise3(seed + 311, wx, y, wz, 20) > .78f) material = Material::limestone;
                }
                column.blocks[columnIndex(x, y, z)] = material;
            }
        }
    }

    depositCoal(column, seed, key);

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
