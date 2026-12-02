#pragma once

#include "overworld.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <memory>
#include <deque>
#include <utility>
#include <vector>
#include <unordered_map>

namespace darkcraft {
struct Vec3 {
    double x, y, z;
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
struct LightSource { Cell cell; Material material; };
struct Hit { Cell block; Cell adjacent; double distance=0; };
inline constexpr std::array<Cell, 6> neighbors{{
    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
}};

class World {
public:
    static constexpr int width = 40, height = 16, depth = 52;
    static constexpr std::uint32_t defaultSeed = 7241;
    explicit World(std::uint32_t seed = defaultSeed);
    World(std::filesystem::path saveRoot, std::uint32_t seed = defaultSeed,Dimension dimension=Dimension::overworld);
    bool outdoors() const { return bool(overworld_); }
    bool loaded(ChunkKey key) const;
    bool contains(Cell cell) const;
    std::size_t activeCount() const;
    void stream(Vec3 feet, int size = Overworld::windowSize);
    bool simulateBlocks(double elapsed, Vec3 feet);
    auto takeIgnitions() { return std::exchange(ignitions_,{}); }
    auto takePlantDrops() { return std::exchange(plantDrops_,{}); }
    void flushOne();
    void flush();
    std::unordered_set<ChunkKey, ChunkHash> takeMeshChanges();
    std::vector<Face> exposedFaces(ChunkKey key) const;
    std::vector<LightSource> lightsNear(ChunkKey key) const;
    Material get(Cell cell) const;
    bool set(Cell cell, Material material);
    bool overlaps(Vec3 feet) const;
    BlockState state(Cell cell) const;
    bool damage(Cell cell, float amount);
    bool fertilize(Cell cell,Vec3 feet);
    void setHopperOutlet(Cell cell,Cell direction);
    Cell hopperOutlet(Cell cell) const;
    bool placeBed(Cell foot, int direction, Vec3 player);
    std::optional<Cell> bedMate(Cell cell) const;
    bool setStress(Cell cell, float amount);
    float groundDamage(Vec3 feet) const;
    bool waterAt(Vec3 point) const;
    float liquidHeight(Cell cell) const;
    bool igniteFire(Cell cell);
    bool safeMobStep(Vec3 feet) const;
    std::optional<Vec3> mobDetour(Vec3 from,Vec3 goal) const;
    float heatAt(Vec3 feet) const;
    std::vector<Face> exposedFaces() const;
    std::optional<Hit> trace(Vec3 origin, Vec3 direction, float reach, bool lightRay = false, bool throughLiquids = false, bool throughPlants = false) const;

private:
    std::array<Material, width * height * depth> blocks_{};
    std::unordered_map<Cell, BlockState, CellHash> states_;
    std::unique_ptr<Overworld> overworld_;
    std::unordered_map<Cell, Material, CellHash> lights_;
    static int localIndex(Cell cell, ChunkKey key);
    void writeState(Cell cell, BlockState state);
    static int index(Cell cell);
    struct BlockQueue {
        std::deque<Cell> pending;
        std::unordered_set<Cell, CellHash> queued;
        void add(Cell cell);
        Cell pop();
        void prune(const World& world);
    };
    struct FluidClaim { Cell source{}; std::uint8_t strength=0; bool operator==(const FluidClaim&) const=default; };
    using FlowClaims=std::array<FluidClaim,4>;
    BlockQueue gravity_, grass_, flow_, flora_, fire_, hydration_;
    std::unordered_map<Cell,FlowClaims,CellHash> claims_;
    std::unordered_map<Cell,unsigned,CellHash> fireAge_;
    double fireTime_=0;
    std::unordered_map<Cell,unsigned,CellHash> growth_;
    std::vector<std::pair<Cell,Material>> plantDrops_, ignitions_;
    double floraTime_=0;
    std::unordered_map<Cell,Cell,CellHash> hopperOutlets_;
    std::uint32_t farmRandom_=0xc4b1753u;
    bool simulateEnvironment(double elapsed,Vec3 feet);
    bool simulateFluid();
    bool simulateHydration();
    bool simulateFire();
    bool leafSupported(Cell cell) const;
    bool growTree(Cell cell,Vec3 feet);
    void scheduleEnvironment(Cell cell,Material previous);
    std::optional<ChunkKey> lastSimulationCenter_;
    int lastSimulationSize_ = 0;
    bool movingGranules_ = false;
    double blockTime_ = 0, grassTime_ = 0;
    bool canGrassSpread(Cell cell) const;
    void scheduleEdit(Cell cell);
    void scheduleColumn(ChunkKey key);
};
}
