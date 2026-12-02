#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace darkcraft {
namespace {
constexpr std::array<Cell, 4> lateral{{{1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}}};
Cell above(Cell cell) { return {cell.x, cell.y + 1, cell.z}; }
Cell below(Cell cell) { return {cell.x, cell.y - 1, cell.z}; }

bool emptyForGravity(const World& world,Cell cell) {
    return world.contains(cell) && (!world.outdoors()||world.loaded(chunkAt(cell.x,cell.z))) &&
        world.get(cell)==Material::air;
}
std::optional<Cell> gravityTarget(const World& world,Cell source) {
    const auto down=below(source);
    if(emptyForGravity(world,down)) return down;
    const auto start=CellHash{}(source)%lateral.size();
    for(std::size_t i=0;i<lateral.size();++i) {
        const auto d=lateral[(start+i)%lateral.size()];
        const Cell diagonal{down.x+d.x,down.y,down.z+d.z};
        const Cell side{source.x+d.x,source.y,source.z+d.z};
        // A diagonal fall needs a clear side as well as a clear landing cell.
        if(emptyForGravity(world,side) && emptyForGravity(world,diagonal)) return diagonal;
    }
    return std::nullopt;
}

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
    if(falls(get(cell))) gravity_.add(cell);
    if(get(cell)==Material::air) {
        if(falls(get(upper))) gravity_.add(upper);
        if(!movingGranules_) for(const auto offset:lateral) {
            const Cell diagonal{upper.x+offset.x,upper.y,upper.z+offset.z};
            if(falls(get(diagonal))) gravity_.add(diagonal);
            const Cell neighbor{cell.x+offset.x,cell.y,cell.z+offset.z};
            if(falls(get(neighbor))) gravity_.add(neighbor);
        }
    }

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
                if (material==Material::leaves||material==Material::sapling||wheatCrop(material)||torch(material)) flora_.add(cell);
                if(material==Material::tilledSoil) hydration_.add(cell);
                if(sourceFluid(material)) {
                    bool boundary=false;
                    for(const auto d:neighbors) {
                        if(d.y>0) continue;
                        const Cell other{cell.x+d.x,cell.y+d.y,cell.z+d.z};
                        if(!contains(other) || !loaded(chunkAt(other.x,other.z))) continue;
                        const auto neighbor=get(other);
                        if((!solid(neighbor) && neighbor!=material) || (lava(material)&&(flammable(neighbor)||neighbor==Material::snow||neighbor==Material::ice||neighbor==Material::sand||neighbor==Material::wetSand||neighbor==Material::sorrowSand))) {
                            boundary=true;break;
                        }
                    }
                    if(boundary) scheduleEnvironment(cell,material);
                } else if(liquid(material)||material==Material::fire||material==Material::burningCoal)
                    scheduleEnvironment(cell,material);
                // Loading cave walls may expose old gravel veins. Resume vertical
                // falls on load; diagonal slides are awakened by local edits.
                if(falls(material) && emptyForGravity(*this,below(cell))) gravity_.add(cell);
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
    constexpr double interval=.15;
    blockTime_+=elapsed;
    grassTime_+=elapsed;
    if(blockTime_+1e-8>=interval) {
        blockTime_=std::fmod(blockTime_+1e-8,interval);
        // Reserve destinations before editing so each grain moves at most one cell.
        struct Move { Cell from,to; Material material; BlockState state; };
        std::vector<Move> moves;
        std::unordered_set<Cell,CellHash> destinations,moving;
        const auto count=std::min<std::size_t>(384,gravity_.pending.size());
        for(std::size_t i=0;i<count;++i) {
            const auto from=gravity_.pop();
            const auto material=get(from);
            if(!falls(material) || moving.contains(from)) continue;
            const auto to=gravityTarget(*this,from);
            if(!to) continue;
            if(touchesPlayer(*to,feet) || !destinations.insert(*to).second) {
                gravity_.add(from);
                continue;
            }
            if(moves.size()>=384) {gravity_.add(from);continue;}
            moves.push_back({from,*to,material,state(from)});
            moving.insert(from);
            // Move the supported stack with its bottom grain. Otherwise a tall
            // fall repeatedly opens one-cell holes as grains take turns moving.
            for(Cell support=from, next=above(from);moves.size()<384;support=next,next=above(next)) {
                const auto stacked=get(next);
                if(!falls(stacked) || moving.contains(next) || touchesPlayer(support,feet) ||
                   !destinations.insert(support).second) break;
                moves.push_back({next,support,stacked,state(next)});
                moving.insert(next);
            }
        }
        movingGranules_=true;
        for(const auto& move:moves) {
            set(move.from,Material::air);
            set(move.to,move.material);
            writeState(move.to,move.state);
            changed=true;
        }
        movingGranules_=false;
        changed|=simulateFluid();
        changed|=simulateHydration();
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
