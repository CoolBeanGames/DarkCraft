#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace darkcraft {
namespace {
Cell cellAt(Vec3 p) {
    return {int(std::floor(p.x)), int(std::floor(p.y)), int(std::floor(p.z))};
}
bool equivalentDevice(Material a, Material b) {
    return (isDoor(a) && isDoor(b) && upperDoor(a)==upperDoor(b)) ||
           ((a==Material::furnace || a==Material::furnaceLit) &&
            (b==Material::furnace || b==Material::furnaceLit));
}
}

bool World::contains(Cell c) const {
    if (overworld_) {
        constexpr int limit = Overworld::horizontalLimit;
        return c.y >= minY && c.y < maxY && c.x >= -limit && c.x < limit && c.z >= -limit && c.z < limit;
    }
    return c.x >= 0 && c.x < width && c.y >= 0 && c.y < height && c.z >= 0 && c.z < depth;
}

int World::index(Cell c) { return (c.y * depth + c.z) * width + c.x; }

int World::localIndex(Cell c, ChunkKey key) {
    return columnIndex(c.x - key.x * chunkSize, c.y, c.z - key.z * chunkSize);
}

World::World(std::filesystem::path saveRoot, std::uint32_t seed,Dimension dimension)
    : overworld_(std::make_unique<Overworld>(std::move(saveRoot), seed,dimension)) {}

bool World::loaded(ChunkKey key) const { return overworld_ && overworld_->column(key); }
std::size_t World::activeCount() const { return overworld_ ? overworld_->activeCount() : 1; }
void World::stream(Vec3 feet, int size) {
    if (!overworld_) return;
    const auto c = cellAt(feet);
    const auto center = chunkAt(c.x, c.z);
    if (const auto key = overworld_->tick(center, size)) scheduleColumn(*key);
    if (lastSimulationCenter_ != center || lastSimulationSize_ != size) {
        gravity_.prune(*this);
        grass_.prune(*this);
        flow_.prune(*this);
        flora_.prune(*this);
        fire_.prune(*this);
        hydration_.prune(*this);
        std::erase_if(claims_,[&](const auto& entry){return !loaded(chunkAt(entry.first.x,entry.first.z));});
        std::erase_if(fireAge_,[&](const auto& entry){return !loaded(chunkAt(entry.first.x,entry.first.z));});
        std::erase_if(growth_,[&](const auto& entry){return !loaded(chunkAt(entry.first.x,entry.first.z));});
        lastSimulationCenter_ = center;
        lastSimulationSize_ = size;
    }
}
void World::flushOne() { if (overworld_) overworld_->flushOne(); }
void World::flush() { if (overworld_) overworld_->flush(); }
std::unordered_set<ChunkKey, ChunkHash> World::takeMeshChanges() {
    return overworld_ ? overworld_->takeMeshChanges() : std::unordered_set<ChunkKey, ChunkHash>{};
}

Material World::get(Cell c) const {
    if (!contains(c)) return Material::air;
    if (!overworld_) return blocks_[index(c)];
    const auto key = chunkAt(c.x, c.z);
    const auto* column = overworld_->column(key);
    return column ? column->blocks[localIndex(c, key)] : Material::air;
}

bool World::set(Cell c, Material material) {
    if (!contains(c) || material >= Material::count) return false;
    if(material==Material::fire)
        for(const auto d:neighbors)
            if(water(get({c.x+d.x,c.y+d.y,c.z+d.z}))) return false;
    if (!overworld_) {
        auto& current = blocks_[index(c)];
        if (current != material) {
            const auto previous=current;
            if (!equivalentDevice(current,material)) states_.erase(c);
            lights_.erase(c);
            if (block(material).emission > 0) lights_[c] = material;
            current = material;
            scheduleEdit(c);
            scheduleEnvironment(c,previous);
        }
        return true;
    }

    const auto key = chunkAt(c.x, c.z);
    auto* column = overworld_->column(key);
    if (!column) return false;
    const int index = localIndex(c, key);
    auto& current = column->blocks[index];
    if (current != material) {
        const auto previous=current;
        if (!equivalentDevice(current,material)) column->states.erase(index);
        const bool previousLight = column->lights.erase(index) != 0;
        const bool newLight = block(material).emission > 0;
        if (newLight) column->lights.insert(index);
        current = material;
        overworld_->markBlockEdit(key, c.x - key.x * chunkSize, c.z - key.z * chunkSize,
                                 previousLight || newLight);
        scheduleEdit(c);
        scheduleEnvironment(c,previous);
    }
    return true;
}

BlockState World::state(Cell c) const {
    const BlockState fresh{block(get(c)).maxHealth, 0.f};
    if (!overworld_) {
        const auto found = states_.find(c);
        return found == states_.end() ? fresh : found->second;
    }
    if (!contains(c)) return fresh;
    const auto key = chunkAt(c.x, c.z);
    const auto* column = overworld_->column(key);
    if (!column) return fresh;
    const auto found = column->states.find(localIndex(c, key));
    return found == column->states.end() ? fresh : found->second;
}

void World::writeState(Cell c, BlockState state) {
    const bool defaults = state.health == block(get(c)).maxHealth && state.stress == 0;
    if (!overworld_) {
        if (defaults) states_.erase(c);
        else states_[c] = state;
        return;
    }
    const auto key = chunkAt(c.x, c.z);
    auto* column = overworld_->column(key);
    const int index = localIndex(c, key);
    if (defaults) column->states.erase(index);
    else column->states[index] = state;
    overworld_->markDirty(key);
}

bool World::damage(Cell c, float amount) {
    if (get(c) == Material::air || !std::isfinite(amount) || amount <= 0) return false;
    auto local = state(c);
    local.health -= amount;
    if (local.health <= 0) return set(c, Material::air);
    writeState(c, local);
    return false;
}

bool World::setStress(Cell c, float amount) {
    if (get(c) == Material::air || !std::isfinite(amount) || amount < 0) return false;
    auto local = state(c);
    local.stress = amount;
    writeState(c, local);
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

namespace {
constexpr std::array<Cell,4> bedDirections{{{0,0,-1},{0,0,1},{-1,0,0},{1,0,0}}};
}
std::optional<Cell> World::bedMate(Cell cell) const {
    const auto material=get(cell);
    if(!pairedBed(material)) return std::nullopt;
    const auto direction=bedDirections[(int(material)-int(Material::bedNorth))/2];
    const int sign=bedHead(material)?-1:1;
    const Cell mate{cell.x+direction.x*sign,cell.y,cell.z+direction.z*sign};
    return get(mate)==Material(int(material)+sign) ? std::optional{mate} : std::nullopt;
}
void World::setHopperOutlet(Cell cell,Cell direction) {
    hopperOutlets_[cell]=direction;
    if(overworld_ && loaded(chunkAt(cell.x,cell.z)))
        overworld_->markBlockEdit(chunkAt(cell.x,cell.z),((cell.x%chunkSize)+chunkSize)%chunkSize,
            ((cell.z%chunkSize)+chunkSize)%chunkSize,false);
}
Cell World::hopperOutlet(Cell cell) const {
    const auto i=hopperOutlets_.find(cell);
    return i==hopperOutlets_.end()?Cell{0,-1,0}:i->second;
}
bool World::placeBed(Cell foot,int direction,Vec3 player) {
    if(direction<0 || direction>=int(bedDirections.size())) return false;
    const auto d=bedDirections[direction];
    const Cell head{foot.x+d.x,foot.y,foot.z+d.z};
    for (const auto cell : {foot,head}) {
        if (!contains(cell) || (outdoors()&&!loaded(chunkAt(cell.x,cell.z))) ||
            (get(cell)!=Material::air && get(cell)!=Material::wildGrass && !water(get(cell))) || !solid(get({cell.x,cell.y-1,cell.z}))) return false;
        if (player.y+.001<cell.y+.5 && player.y+1.76>=cell.y &&
            player.x+.28>=cell.x && player.x-.28<cell.x+1 &&
            player.z+.28>=cell.z && player.z-.28<cell.z+1) return false;
    }
    const auto first=Material(int(Material::bedNorth)+direction*2);
    const auto original=get(foot);
    if(!set(foot,first)) return false;
    if(set(head,Material(int(first)+1))) return true;
    set(foot,original);
    return false;
}

bool World::overlaps(Vec3 feet) const {
    const Cell low = cellAt(feet + Vec3{-.28f, .001f, -.28f});
    const Cell high = cellAt(feet + Vec3{.28f, 1.76f, .28f});
    if (!contains(low) || !contains(high)) return true;
    for(int z=low.z;z<=high.z;++z) for(int x=low.x;x<=high.x;++x) {
        const auto below=get({x,low.y-1,z});
        if((below==Material::fence || (gate(below)&&!gateOpen(below))) && feet.y<low.y+.55) return true;
    }
    for (int y = low.y; y <= high.y; ++y)
        for (int z = low.z; z <= high.z; ++z)
            for (int x = low.x; x <= high.x; ++x)
                {
                    if (overworld_ && !loaded(chunkAt(x, z))) return true;
                    const auto material = get({x,y,z});
                    if (!solid(material) || (bedPart(material) && feet.y+.001>=y+.5)) continue;
                    if (stairs(material) && feet.y + .001 >= y + .5 && feet.z + .28 <= z + .5) continue;
                    return true;
                }
    return false;
}

namespace {
bool exposeFace(const World& world, Cell cell, Material material, Cell otherCell, Material other,int side) {
    if(liquid(material)) {
        if(liquid(other))
            return side!=2 && side!=3 && world.liquidHeight(cell)>world.liquidHeight(otherCell);
        // The free surface survives when an overhang touches a shallow liquid cell.
        return !blocksLight(other) || (side==2 && world.liquidHeight(cell)<1);
    }
    if(material==Material::leaves && other==Material::leaves) return false;
    return !blocksLight(other) || isDoor(other) || shaped(material) || stairs(material) || isDoor(material) || material==Material::ladder;
}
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
                    const Cell adjacent{x+n.x,y+n.y,z+n.z};
                    if (exposeFace(*this,{x,y,z},material,adjacent,get(adjacent),side))
                        faces.push_back({{x, y, z}, side, material});
                }
            }
    return faces;
}

std::vector<Face> World::exposedFaces(ChunkKey key) const {
    const auto* column = overworld_ ? overworld_->column(key) : nullptr;
    if (!column) return {};
    const int ox = key.x * chunkSize, oz = key.z * chunkSize;
    std::vector<Face> faces;
    faces.reserve(512);
    for (int y = minY; y < maxY; ++y) {
        for (int z = 0; z < chunkSize; ++z) {
            for (int x = 0; x < chunkSize; ++x) {
                const Material material = column->blocks[columnIndex(x, y, z)];
                if (material == Material::air) continue;
                for (int side = 0; side < int(neighbors.size()); ++side) {
                    const auto n = neighbors[side];
                    const int nx = x + n.x, ny = y + n.y, nz = z + n.z;
                    if (ny < minY || ny >= maxY) continue;
                    const bool internal = nx >= 0 && nx < chunkSize && nz >= 0 && nz < chunkSize;
                    const Material other = internal ? column->blocks[columnIndex(nx, ny, nz)] :
                        get({ox + nx, ny, oz + nz});
                    if (exposeFace(*this,{ox+x,y,oz+z},material,{ox+nx,ny,oz+nz},other,side))
                        faces.push_back({{ox+x,y,oz+z},side,material});
                }
            }
        }
    }
    return faces;
}

std::vector<LightSource> World::lightsNear(ChunkKey key) const {
    std::vector<LightSource> result;
    if (!overworld_) {
        for (const auto& [cell, material] : lights_) result.push_back({cell, material});
    } else for (int dz = -lightChunkReach; dz <= lightChunkReach; ++dz) {
        for (int dx = -lightChunkReach; dx <= lightChunkReach; ++dx) {
            const ChunkKey neighbor{key.x + dx, key.z + dz};
            const auto* column = overworld_->column(neighbor);
            if (!column) continue;
            for (const int i : column->lights) {
                const int x = i % chunkSize, z = (i / chunkSize) % chunkSize;
                result.push_back({{neighbor.x * chunkSize + x, minY + i / (chunkSize * chunkSize),
                    neighbor.z * chunkSize + z}, column->blocks[i]});
            }
        }
    }
    std::ranges::sort(result,[](const LightSource& a,const LightSource& b) {
        if(a.cell.y!=b.cell.y) return a.cell.y<b.cell.y;
        if(a.cell.z!=b.cell.z) return a.cell.z<b.cell.z;
        return a.cell.x<b.cell.x;
    });
    return result;
}

std::optional<Hit> World::trace(Vec3 origin, Vec3 direction, float reach, bool lightRay, bool throughLiquids,bool throughPlants) const {
    Cell cell = cellAt(origin);
    Cell adjacent = cell;
    const double positions[]{origin.x, origin.y, origin.z};
    const double components[]{direction.x, direction.y, direction.z};
    int* coordinates[]{&cell.x, &cell.y, &cell.z};
    const double infinity = std::numeric_limits<double>::infinity();
    double crossing[3], stride[3];
    int step[3];
    for (int axis = 0; axis < 3; ++axis) {
        const double d = components[axis];
        step[axis] = d < 0 ? -1 : 1;
        crossing[axis] = d == 0 ? infinity :
            (double(*coordinates[axis] + (d > 0 ? 1 : 0)) - positions[axis]) / d;
        stride[axis] = d == 0 ? infinity : std::abs(1 / d);
    }

    double entry=0;
    for (;;) {
        if (overworld_ && !loaded(chunkAt(cell.x, cell.z))) return std::nullopt;
        const auto material = get(cell);
        int axis = crossing[0] <= crossing[1] ? 0 : 1;
        if (crossing[2] < crossing[axis]) axis = 2;
        if(!lightRay && bedPart(material)) {
            const auto top=cell.y+.5;
            if(origin.y+direction.y*entry<=top) return Hit{cell,adjacent,entry};
            if(direction.y<0) {
                const auto surface=(top-origin.y)/direction.y;
                if(surface<=crossing[axis] && surface<=reach) return Hit{cell,{cell.x,cell.y+1,cell.z},surface};
            }
        } else if (lightRay ? blocksLight(material) :
            material != Material::air && !(throughPlants && plant(material)) && !(throughLiquids && (liquid(material) || material==Material::fire)))
            return Hit{cell,adjacent,entry};
        if (crossing[axis] > reach || !std::isfinite(crossing[axis])) return std::nullopt;
        adjacent = cell;
        *coordinates[axis] += step[axis];
        entry=crossing[axis];
        crossing[axis] += stride[axis];
    }
}
}
