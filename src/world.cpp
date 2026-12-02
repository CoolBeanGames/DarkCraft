#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace darkcraft {
namespace {
Cell cellAt(Vec3 p) {
    return {int(std::floor(p.x)), int(std::floor(p.y)), int(std::floor(p.z))};
}
}

bool World::contains(Cell c) {
    return c.x >= 0 && c.x < width && c.y >= 0 && c.y < height && c.z >= 0 && c.z < depth;
}

int World::index(Cell c) { return (c.y * depth + c.z) * width + c.x; }

Material World::get(Cell c) const {
    return contains(c) ? blocks_[index(c)] : Material::air;
}

bool World::set(Cell c, Material material) {
    if (!contains(c) || material >= Material::count) return false;
    if (blocks_[index(c)] != material) states_.erase(c);
    blocks_[index(c)] = material;
    return true;
}

BlockState World::state(Cell c) const {
    const auto found = states_.find(c);
    return found == states_.end() ? BlockState{block(get(c)).maxHealth, 0.f} : found->second;
}

bool World::damage(Cell c, float amount) {
    if (get(c) == Material::air || !std::isfinite(amount) || amount <= 0) return false;
    auto local = state(c);
    local.health -= amount;
    if (local.health <= 0) return set(c, Material::air);
    states_[c] = local;
    return false;
}

bool World::setStress(Cell c, float amount) {
    if (get(c) == Material::air || !std::isfinite(amount) || amount < 0) return false;
    auto local = state(c);
    local.stress = amount;
    if (amount == 0 && local.health == block(get(c)).maxHealth) states_.erase(c);
    else states_[c] = local;
    return true;
}

float World::groundDamage(Vec3 feet) const {
    const Cell low = cellAt(feet + Vec3{-.28f, -.06f, -.28f});
    const Cell high = cellAt(feet + Vec3{.28f, -.06f, .28f});
    float damage = 0;
    for (int z = low.z; z <= high.z; ++z)
        for (int x = low.x; x <= high.x; ++x)
            damage = std::max(damage, block(get({x, low.y, z})).contactDamagePerSecond);
    return damage;
}

World::World(std::uint32_t seed) {
    using enum Material;
    auto fill = [this](Cell low, Cell high, Material material) {
        for (int y = low.y; y <= high.y; ++y)
            for (int z = low.z; z <= high.z; ++z)
                for (int x = low.x; x <= high.x; ++x)
                    set({x, y, z}, material);
    };
    fill({0, 0, 0}, {39, 0, 51}, slate);
    fill({0, 1, 0}, {11, 8, 51}, slate);
    fill({29, 1, 0}, {39, 8, 51}, slate);
    fill({12, 1, 0}, {28, 8, 1}, slate);
    fill({12, 1, 49}, {28, 8, 51}, slate);
    fill({12, 8, 12}, {28, 8, 48}, slate);

    // The entry lintel frames a narrow ironstone causeway.
    fill({13, 1, 14}, {26, 6, 15}, limestone);
    fill({18, 1, 14}, {22, 4, 15}, air);
    fill({14, 1, 13}, {15, 6, 15}, limestone);
    fill({24, 1, 13}, {25, 6, 15}, limestone);
    for (int y : {2, 4, 5}) {
        set({15, y, 13}, ironstone);
        set({24, y, 13}, ironstone);
    }
    fill({16, 0, 16}, {24, 0, 30}, ironstone);
    fill({16, 1, 16}, {16, 1, 30}, ironstone);
    fill({24, 1, 16}, {24, 1, 30}, ironstone);
    for (int z = 16; z <= 30; z += 3) {
        set({16, 2, z}, ironstone);
        set({24, 2, z}, ironstone);
    }
    for (int z : {15, 23, 29}) {
        fill({17, 1, z}, {17, 3, z}, ironstone);
        set({17, 4, z}, ember);
    }

    // Shelves line the archive wall, beneath projecting timber joists.
    fill({13, 1, 31}, {14, 6, 46}, slate);
    fill({26, 1, 32}, {27, 7, 46}, slate);
    for (int z = 33; z <= 45; z += 4) {
        fill({25, 1, z}, {25, 5, z + 2}, books);
        fill({25, 6, z}, {25, 6, z + 2}, timber);
        fill({25, 1, z + 3}, {25, 7, z + 3}, timber);
        fill({15, 6, z}, {24, 6, z}, timber);
    }
    set({23, 2, 35}, ember);
    set({23, 1, 35}, ironstone);

    // Recessed mineral outcrop, with a few isolated cyan deposits.
    fill({16, 1, 46}, {23, 1, 48}, slate);
    fill({18, 2, 47}, {22, 2, 48}, slate);
    for (Cell c : {Cell{17, 2, 46}, Cell{19, 3, 47}, Cell{21, 3, 47}, Cell{22, 2, 46}})
        set(c, growth);
    for (int i = 0; i < 30; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const int x = 12 + int((seed >> 16) % 17);
        seed = seed * 1664525u + 1013904223u;
        const int z = 2 + int((seed >> 16) % 10);
        if (x < 17 || x > 23) set({x, 1, z}, slate);
    }
}

bool World::overlaps(Vec3 feet) const {
    const Cell low = cellAt(feet + Vec3{-.28f, .001f, -.28f});
    const Cell high = cellAt(feet + Vec3{.28f, 1.76f, .28f});
    if (!contains(low) || !contains(high)) return true;
    for (int y = low.y; y <= high.y; ++y)
        for (int z = low.z; z <= high.z; ++z)
            for (int x = low.x; x <= high.x; ++x)
                if (get({x, y, z}) != Material::air) return true;
    return false;
}

std::vector<Face> World::exposedFaces() const {
    std::vector<Face> faces;
    for (int y = 0; y < height; ++y)
        for (int z = 0; z < depth; ++z)
            for (int x = 0; x < width; ++x) {
                const auto material = get({x, y, z});
                if (material == Material::air) continue;
                for (int side = 0; side < int(neighbors.size()); ++side) {
                    const auto n = neighbors[side];
                    if (get({x + n.x, y + n.y, z + n.z}) == Material::air)
                        faces.push_back({{x, y, z}, side, material});
                }
            }
    return faces;
}

std::optional<Hit> World::trace(Vec3 origin, Vec3 direction, float reach) const {
    Cell cell = cellAt(origin);
    Cell adjacent = cell;
    const float positions[]{origin.x, origin.y, origin.z};
    const float components[]{direction.x, direction.y, direction.z};
    int* coordinates[]{&cell.x, &cell.y, &cell.z};
    const float infinity = std::numeric_limits<float>::infinity();
    float crossing[3], stride[3];
    int step[3];
    for (int axis = 0; axis < 3; ++axis) {
        const float d = components[axis];
        step[axis] = d < 0 ? -1 : 1;
        crossing[axis] = d == 0 ? infinity :
            (float(*coordinates[axis] + (d > 0 ? 1 : 0)) - positions[axis]) / d;
        stride[axis] = d == 0 ? infinity : std::abs(1 / d);
    }

    for (;;) {
        if (get(cell) != Material::air) return Hit{cell, adjacent};
        int axis = crossing[0] <= crossing[1] ? 0 : 1;
        if (crossing[2] < crossing[axis]) axis = 2;
        if (crossing[axis] > reach || !std::isfinite(crossing[axis])) return std::nullopt;
        adjacent = cell;
        *coordinates[axis] += step[axis];
        crossing[axis] += stride[axis];
    }
}
}
