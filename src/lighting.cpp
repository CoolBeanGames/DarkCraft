#include "lighting.hpp"

#include <algorithm>
#include <cmath>

namespace darkcraft {
namespace {
constexpr Cell corners[6][4]{
    {{1,0,0},{1,1,0},{1,1,1},{1,0,1}}, {{0,0,1},{0,1,1},{0,1,0},{0,0,0}},
    {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}, {{0,0,1},{0,0,0},{1,0,0},{1,0,1}},
    {{1,0,1},{1,1,1},{0,1,1},{0,0,1}}, {{0,0,0},{0,1,0},{1,1,0},{1,0,0}}
};
Cell add(Cell a, Cell b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 center(Cell c, Cell n = {}) {
    return {c.x + .5 + n.x * .501, c.y + .5 + n.y * .501, c.z + .5 + n.z * .501};
}
Vec3 difference(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double dot(Vec3 a, Cell b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

constexpr double radius = bounceStepRange;
constexpr std::size_t firstBudget = 48, secondBudget = 64;

bool useful(const World& world, Vec3 point, double margin, int ox, int oz) {
    return !world.outdoors() || (point.x >= ox - margin && point.x <= ox + chunkSize + margin &&
                                point.z >= oz - margin && point.z <= oz + chunkSize + margin);
}

std::optional<BouncePatch> reflect(const World& world, Vec3 source, Vec3 direction, float reach,
                                   const std::array<float, 3>& input, float weight) {
    const auto hit = world.trace(source, direction, reach, true);
    if (!hit || hit->adjacent == hit->block || block(world.get(hit->block)).emission > 0) return std::nullopt;
    const auto c = hit->block;
    const auto a = hit->adjacent;
    const Cell normal{a.x - c.x, a.y - c.y, a.z - c.z};
    const auto point = center(c, normal);
    const auto path = difference(point, source);
    const double distance = std::sqrt(dot(path, path));
    if (distance >= reach) return std::nullopt;
    const float falloff = weight * float(1 - distance / reach);
    BouncePatch patch{point, normal, {}};
    const auto tint = block(world.get(c)).tint;
    for (int i = 0; i < 3; ++i) patch.energy[i] = input[i] * tint[i] * falloff;
    return patch;
}
}

std::array<float, 4> voxelOcclusion(const World& world, Face face) {
    const auto n = neighbors[face.side];
    const auto air = add(face.cell, n);
    std::array<float, 4> result{};
    constexpr float levels[]{1.f, .81f, .66f, .46f};
    for (int i = 0; i < 4; ++i) {
        const auto c = corners[face.side][i];
        Cell a{}, b{};
        if (n.x) { a.y = 2 * c.y - 1; b.z = 2 * c.z - 1; }
        else if (n.y) { a.x = 2 * c.x - 1; b.z = 2 * c.z - 1; }
        else { a.x = 2 * c.x - 1; b.y = 2 * c.y - 1; }
        const bool sideA = solid(world.get(add(air, a)));
        const bool sideB = solid(world.get(add(air, b)));
        const bool diagonal = solid(world.get(add(add(air, a), b)));
        result[i] = levels[sideA && sideB ? 3 : int(sideA) + int(sideB) + int(diagonal)];
    }
    return result;
}

std::vector<BouncePatch> bakeBounces(const World& world, const std::vector<LightSource>& lights,
                                     int bounceCount, int ox, int oz) {
    std::vector<BouncePatch> patches;
    if (bounceCount == 0 || lights.empty()) return patches;
    patches.reserve(firstBudget + (bounceCount == 2 ? secondBudget : 0));
    int sources = 0;
    for (const auto& light : lights) {
        if (patches.size() >= firstBudget) break;
        if(lava(light.material) && !sourceFluid(light.material)) continue;
        const auto pos = center(light.cell);
        const auto& def = block(light.material);
        if (!useful(world, pos, def.lightRange + 2 * radius, ox, oz)) continue;
        if (sources++ == 16) break;
        auto energy = def.tint;
        for (float& component : energy) component *= def.emission;
        std::size_t used = 0;
        for (const auto direction : {Vec3{0,-1,0}, Vec3{1,0,0}, Vec3{-1,0,0}, Vec3{0,0,1}, Vec3{0,0,-1},
                                    Vec3{0,1,0}, Vec3{1,-1,0}, Vec3{-1,-1,0}, Vec3{0,-1,1}, Vec3{0,-1,-1},
                                    Vec3{1,0,1}, Vec3{-1,0,-1}}) {
            if (used == 8 || patches.size() == firstBudget) break;
            const auto ray = direction * float(1 / std::sqrt(dot(direction, direction)));
            auto patch = reflect(world, pos + ray * .87f, ray, def.lightRange - .87f, energy, .64f);
            if (patch && useful(world, patch->position, 2 * radius, ox, oz)) {
                patches.push_back(*patch);
                ++used;
            }
        }
    }
    if (bounceCount == 1) return patches;

    const auto first = patches.size();
    for (std::size_t i = 0; i < first && patches.size() < first + secondBudget; ++i) {
        const auto source = patches[i];
        const auto n = source.normal;
        for (const auto tangent : neighbors) {
            if (patches.size() >= first + secondBudget) break;
            if (n.x * tangent.x + n.y * tangent.y + n.z * tangent.z) continue;
            const Vec3 ray{(n.x + tangent.x) * .70710678, (n.y + tangent.y) * .70710678,
                           (n.z + tangent.z) * .70710678};
            auto patch = reflect(world, source.position, ray, float(radius), source.energy, .65f);
            if (patch && useful(world, patch->position, radius, ox, oz)) patches.push_back(*patch);
        }
    }
    return patches;
}

std::array<float, 3> bounceAtFace(const World& world, Face face, const std::vector<BouncePatch>& patches) {
    std::array<float, 3> result{};
    if (block(face.material).emission > 0) return result;
    const auto n = neighbors[face.side];
    const auto receiver = center(face.cell, n);
    for (const auto& patch : patches) {
        const auto path = difference(patch.position, receiver);
        const double squared = dot(path, path), incoming = dot(path, n), outgoing = -dot(path, patch.normal);
        if (squared < .01 || squared >= radius * radius || incoming <= 0 || outgoing <= 0) continue;
        const auto distance = std::sqrt(squared);
        const float strength = float((1 - distance / radius) * incoming * outgoing / squared);
        if (strength < .015f || world.trace(receiver, path * float(1 / distance), float(distance), true)) continue;
        for (int i = 0; i < 3; ++i) result[i] += patch.energy[i] * strength;
    }
    return result;
}
}
