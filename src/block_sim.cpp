#include "world.hpp"

#include <algorithm>

namespace darkcraft {
namespace {
constexpr std::array<Cell, 4> lateral{{{1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}}};
Cell above(Cell cell) { return {cell.x, cell.y + 1, cell.z}; }
Cell below(Cell cell) { return {cell.x, cell.y - 1, cell.z}; }

bool touchesPlayer(Cell c, Vec3 feet) {
    return feet.x + .28 >= c.x && feet.x - .28 < c.x + 1 &&
           feet.z + .28 >= c.z && feet.z - .28 < c.z + 1 &&
           feet.y + 1.76 >= c.y && feet.y + .001 < c.y + 1;
}
}

void World::BlockQueue::add(Cell cell) {
    if (queued.insert(cell).second) pending.push_back(cell);
}
Cell World::BlockQueue::pop() {
    const auto cell = pending.front();
    pending.pop_front();
    queued.erase(cell);
    return cell;
}

void World::BlockQueue::prune(const World& world) {
    std::erase_if(pending, [&](Cell cell) {
        if (world.loaded(chunkAt(cell.x, cell.z))) return false;
        queued.erase(cell);
        return true;
    });
}

bool World::canGrassSpread(Cell cell) const {
    if (get(cell) != Material::soil || get(above(cell)) != Material::air) return false;
    for (const auto offset : lateral)
        for (int dy = -1; dy <= 1; ++dy) {
            const Cell source{cell.x + offset.x, cell.y + dy, cell.z + offset.z};
            if (get(source) == Material::grass && get(above(source)) == Material::air) return true;
        }
    return false;
}

void World::scheduleEdit(Cell cell) {
    const auto upper = above(cell);
    if (falls(get(cell)) && contains(below(cell)) && get(below(cell)) == Material::air) gravity_.add(cell);
    if (falls(get(upper)) && get(cell) == Material::air) gravity_.add(upper);

    if (canGrassSpread(cell)) grass_.add(cell);
    if (canGrassSpread(below(cell))) grass_.add(below(cell));
    for (const auto position : {cell, below(cell)}) {
        if (get(position) != Material::grass) continue;
        for (const auto offset : lateral)
            for (int dy = -1; dy <= 1; ++dy) {
                const Cell neighbor{position.x + offset.x, position.y + dy, position.z + offset.z};
                if (canGrassSpread(neighbor)) grass_.add(neighbor);
            }
    }
}

void World::scheduleColumn(ChunkKey key) {
    const auto* column = overworld_->column(key);
    const int ox = key.x * chunkSize, oz = key.z * chunkSize;
    for (int z = 0; z < chunkSize; ++z) {
        for (int x = 0; x < chunkSize; ++x) {
            for (int y = minY + 1; y < maxY; ++y) {
                const auto material = column->blocks[columnIndex(x, y, z)];
                const Cell cell{ox + x, y, oz + z};
                if (material==Material::leaves||material==Material::sapling||torch(material)) flora_.add(cell);
                if (liquid(material)||material==Material::fire||material==Material::burningCoal)
                    scheduleEnvironment(cell,material);
                if (falls(material) && column->blocks[columnIndex(x, y - 1, z)] == Material::air)
                    gravity_.add(cell);
                if (material == Material::soil && canGrassSpread(cell)) grass_.add(cell);
                if (material == Material::grass &&
                    (x == 0 || z == 0 || x == chunkSize - 1 || z == chunkSize - 1))
                    scheduleEdit(cell);
            }
        }
    }
}

bool World::simulateBlocks(double elapsed, Vec3 feet) {
    bool changed = false;
    gravityTime_ += elapsed;
    grassTime_ += elapsed;
    if (gravityTime_ >= .08) {
        gravityTime_ = 0;
        const auto count = std::min<std::size_t>(96, gravity_.pending.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto from = gravity_.pop();
            const auto material = get(from);
            const auto to = below(from);
            if (!falls(material) || !contains(to) || get(to) != Material::air) continue;
            if (touchesPlayer(to, feet)) {
                gravity_.add(from);
                continue;
            }
            const auto local = state(from);
            set(from, Material::air);
            set(to, material);
            writeState(to, local);
            changed = true;
        }
    }
    if (grassTime_ >= 2.5) {
        grassTime_ = 0;
        const auto count = std::min<std::size_t>(64, grass_.pending.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto cell = grass_.pop();
            if (!canGrassSpread(cell)) continue;
            const auto local = state(cell);
            set(cell, Material::grass);
            writeState(cell, local);
            changed = true;
        }
    }
    return simulateEnvironment(elapsed,feet) || changed;
}
}
