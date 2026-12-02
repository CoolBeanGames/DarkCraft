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
    require(a.blocks[columnIndex(5, 8, 6)] == Material::timber, "Spawn landmark trunk is missing");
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
    std::array<bool, 3> biomes{};
    int highest = 0;
    for (int z = -1024; z <= 1024; z += 8) {
        for (int x = -1024; x <= 1024; x += 8) {
            biomes[int(biomeAt(seed, x, z))] = true;
            highest = std::max(highest, surfaceAt(seed, x, z));
        }
    }
    require(biomes == std::array{true, true, true} && highest >= 35, "Biome range or mountain relief is missing");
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
        require(world.set(placed, Material::ember) && !world.damage(placed, 1) && world.setStress(placed, 13),
                "Unable to edit a loaded block");
        require(world.lightsNear({1, 1}).size() == 1, "Emitter is missing across the chunk boundary");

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
