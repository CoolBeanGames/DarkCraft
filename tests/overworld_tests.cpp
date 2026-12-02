#include "world.hpp"

#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace darkcraft;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {
void require(bool result, const char* message) {
    if (!result) throw std::runtime_error(message);
}

void waitForWindow(World& world, Vec3 position) {
    const auto deadline = Clock::now() + std::chrono::seconds(20);
    const auto center = chunkAt(int(position.x), int(position.z));
    for (;;) {
        world.stream(position);
        require(world.activeCount() <= 64, "Resident window exceeded 64 columns");
        if (world.activeCount() == 64 && world.loaded(center)) return;
        require(Clock::now() < deadline, "Timed out waiting for streamed columns");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void validateTerrain() {
    constexpr auto seed = World::defaultSeed;
    require(chunkAt(-1, -8) == ChunkKey{-1, -1} && chunkAt(-9, 8) == ChunkKey{-2, 1},
            "Negative chunk coordinates are not floor-divided");
    const auto a = generateColumn(seed, {-1, 0});
    const auto b = generateColumn(seed, {-1, 1});
    require(a.blocks == generateColumn(seed, {-1, 0}).blocks, "Terrain was not deterministic");
    require(a.blocks != generateColumn(seed + 1, {-1, 0}).blocks, "Different seeds yielded the same column");
    require(a.blocks[columnIndex(5, surfaceAt(seed, -3, 6) + 1, 6)] == Material::timber, "Spawn landmark trunk is missing");
    bool canopyB = false, caveFound = false;
    for (int z = 0; z < chunkSize; ++z) {
        for (int x = 0; x < chunkSize; ++x) {
            require(a.blocks[columnIndex(x, minY, z)] != Material::air, "World bottom is missing");
            for (int y = minY + 1; y < 3; ++y)
                caveFound |= a.blocks[columnIndex(x, y, z)] == Material::air;
            for (int y = 8; y < 18; ++y) canopyB |= b.blocks[columnIndex(x, y, z)] == Material::leaves;
        }
    }
    require(canopyB && caveFound, "Cross-border canopy or underground cave is missing");
    bool gravel = false, limestone = false, variedQuota = false;
    int firstCoal = -1;
    for (int z = -5; z <= 5; ++z) {
        for (int x = -5; x <= 5; ++x) {
            const auto chunk = generateColumn(seed, {x, z});
            const int coal = int(std::ranges::count(chunk.blocks, Material::coalOre));
            require(coal >= 4 && coal <= 16, "Generated coal quota was outside 4�16");
            if (firstCoal < 0) firstCoal = coal;
            variedQuota |= coal != firstCoal;
            gravel |= std::ranges::find(chunk.blocks, Material::gravel) != chunk.blocks.end();
            limestone |= std::ranges::find(chunk.blocks, Material::limestone) != chunk.blocks.end();
        }
    }
    require(gravel && limestone && variedQuota, "Resources did not vary across chunks");
    int low = 128, high = -64;
    for (int x = -10; x <= 10; ++x)
        for (int z = -10; z <= 10; ++z) {
            const int y = surfaceAt(seed, x, z);
            low = std::min(low, y);
            high = std::max(high, y);
        }
    require(high - low <= 7, "Spawn terrain is too steep for the flatter overworld profile");
    std::vector<Cell> route{{0, 0, 0}};
    std::unordered_set<Cell, CellHash> seen{{0, 0, 0}};
    bool escaped = false;
    for (std::size_t i = 0; i < route.size() && !escaped; ++i) {
        const auto cell = route[i];
        for (const auto dir : neighbors) {
            if (dir.y) continue;
            const Cell next{cell.x + dir.x, 0, cell.z + dir.z};
            if (std::abs(surfaceAt(seed, cell.x, cell.z) - surfaceAt(seed, next.x, next.z)) > 1 ||
                !seen.insert(next).second) continue;
            escaped |= std::max(std::abs(next.x), std::abs(next.z)) >= 16;
            route.push_back(next);
        }
    }
    require(escaped, "The rough terrain surrounded spawn with unclimbable slopes");
    std::array<bool, 7> biomes{};
    int highest = 0;
    for (int z = -1024; z <= 1024; z += 8) {
        for (int x = -1024; x <= 1024; x += 8) {
            biomes[int(biomeAt(seed, x, z))] = true;
            highest = std::max(highest, surfaceAt(seed, x, z));
        }
    }
    require(biomes == std::array{true, true, true, true, true, true, true} && highest >= 35, "Biome range or mountain relief is missing");
}

void validatePersistence(const fs::path& root) {
    constexpr Cell placed{0, 10, 0};
    constexpr Vec3 origin{.5, 8, .5};
    const auto path = root / "0_0.dchunk";
    {
        World world(root);
        require(world.overlaps(origin), "Collision should prevent entry into unloaded data");
        waitForWindow(world, origin);
        require(!world.overlaps(origin) && fs::exists(path), "Spawn or generated save is missing");
        require(world.overlaps({.5, 127, .5}) && world.overlaps({.5, -65, .5}) &&
                !world.set({0, 128, 0}, Material::slate), "Height barriers failed");
        require(world.set({0,9,0}, Material::stone), "Missing torch support fixture");
        require(world.set(placed, Material::ember) && !world.damage(placed, 1) && world.setStress(placed, 13),
                "Unable to edit a loaded block");
        const Cell borderGrass{7, 27, 0}, borderDirt{8, 28, 0};
        require(world.set(borderGrass, Material::grass) && world.set(borderDirt, Material::soil),
                "Unable to set grass boundary fixture");
        for (int tick = 0; tick < 16; ++tick) world.simulateBlocks(2.5, origin);
        require(world.get(borderDirt) == Material::grass, "Grass failed to spread over a chunk seam");
        require(std::ranges::any_of(world.lightsNear({1,1}),[&](const LightSource& light) { return light.cell==placed; }),
                "Emitter is missing across the chunk boundary");

        for (int x : {8, 16, 24, 32, 40, 48, 56, 64}) {
            waitForWindow(world, {x + .5, 8, .5});
            require(world.loaded({x / chunkSize + 4, 0}), "Forward four-chunk lead was not loaded");
        }
        require(!world.loaded({0, 0}) && fs::exists(path), "Old chunk did not unload safely");
        waitForWindow(world, origin);
        require(world.get(placed) == Material::ember && world.state(placed).health == 3 &&
                world.state(placed).stress == 13, "Edited chunk did not round-trip through eviction");
        world.flush();
    }
    {
        World world(root);
        waitForWindow(world, origin);
        require(world.get(placed) == Material::ember && world.state(placed).stress == 13,
                "Placed block did not survive world restart");
        require(world.set(placed, Material::air), "Unable to clear the placed block");
        world.flush();
    }
    {
        World world(root);
        waitForWindow(world, origin);
        require(world.get(placed) == Material::air && world.state(placed).health == 0,
                "Removal or local state reset did not persist");
    }
    {
        std::ofstream corrupt(path, std::ios::binary | std::ios::trunc);
        corrupt << "truncated";
    }
    {
        bool rejected = false;
        try {
            World world(root);
            waitForWindow(world, origin);
        } catch (const std::runtime_error& error) {
            rejected = std::string_view(error.what()).starts_with("Cannot load chunk");
        }
        require(rejected && fs::file_size(path) == 9, "Corrupt chunk was accepted or silently overwritten");
    }
}
}

int main() {
    const auto root = fs::temp_directory_path() / ("darkcraft-ctest-" +
        std::to_string(Clock::now().time_since_epoch().count()));
    try {
        validateTerrain();
        validatePersistence(root);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    fs::remove_all(root);
    std::cout << "Terrain, streaming, signed borders, persistence and corruption checks passed.\n";
}
