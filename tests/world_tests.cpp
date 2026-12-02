#include "world.hpp"

#include <iostream>

using namespace darkcraft;

int main() {
    World world;
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        if (!ok) {
            std::cerr << message << '\n';
            ++failures;
        }
    };

    check(!world.overlaps({20.5f, 1.f, 7.5f}), "Spawn must be clear");
    check(world.overlaps({20.5f, .8f, 7.5f}), "Floor must stop the player");
    check(world.overlaps({16.5f, 1.f, 14.5f}), "Entry wall must stop the player");
    check(!world.set({-1, 0, 0}, Material::slate), "Out-of-bounds write must fail");
    const auto hit = world.trace({20.5f, 2.5f, 7.5f}, {0, -1, 0}, 4);
    check(hit && hit->block == Cell{20, 0, 7} && hit->adjacent == Cell{20, 1, 7}, "Ray must hit floor");
    check(!world.trace({20.5f, 2.5f, 7.5f}, {0, -1, 0}, .5f), "Ray must stop at reach");
    check(!world.trace({20.5f, 2.5f, 7.5f}, {0, 0, 0}, 5), "Zero ray must terminate");

    World same;
    World different(World::defaultSeed + 1);
    bool matches = true;
    bool varies = false;
    for (const Face& face : world.exposedFaces()) {
        const auto [x, y, z] = face.cell;
        const auto n = neighbors[face.side];
        matches &= same.get(face.cell) == face.material;
        varies |= different.get(face.cell) != face.material;
        check(!blocksLight(world.get({x + n.x, y + n.y, z + n.z})) ||
              shaped(face.material) || stairs(face.material) || isDoor(face.material) || face.material==Material::ladder,
              "Hidden full-block face emitted");
    }
    check(matches && varies, "Scene must repeat for a seed and vary across seeds");
    world.set({20, 1, 7}, Material::limestone);
    check(world.overlaps({20.5f, 1.f, 7.5f}), "Placed block must participate in collision");
    return failures == 0 ? 0 : 1;
}
