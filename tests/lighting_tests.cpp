#include "lighting.hpp"

#include <algorithm>
#include <iostream>

using namespace darkcraft;

int main() {
    World world;
    const Face floor{{19, 0, 8}, 2, Material::limestone};
    const auto open = voxelOcclusion(world, floor);
    if (!std::ranges::all_of(open, [](float value) { return value == 1; })) return 1;
    world.set({18, 1, 8}, Material::limestone);
    world.set({19, 1, 7}, Material::limestone);
    const auto crease = voxelOcclusion(world, floor);
    if (!(crease[0] < crease[1] && crease[0] < crease[3] && crease[2] == 1)) return 2;

    for (int x = 16; x <= 24; ++x)
        for (int z = 5; z <= 12; ++z) {
            world.set({x, 0, z}, Material::limestone);
            for (int y = 1; y <= 4; ++y)
                world.set({x, y, z}, x == 16 || x == 24 || z == 5 || z == 12
                    ? Material::limestone : Material::air);
        }
    const Cell torch{18, 2, 8};
    world.set(torch, Material::ember);
    const std::vector<LightSource> lights{{torch, Material::ember}};
    const auto zero = bakeBounces(world, lights, 0, 0, 0);
    const auto one = bakeBounces(world, lights, 1, 0, 0);
    const auto two = bakeBounces(world, lights, 2, 0, 0);
    if (!zero.empty() || one.empty() || two.size() <= one.size() || two.size() > 112) return 3;
    for (std::size_t i = 0; i < one.size(); ++i)
        if (one[i].energy != two[i].energy || one[i].position.x != two[i].position.x ||
            one[i].position.y != two[i].position.y || one[i].position.z != two[i].position.z) return 4;
    bool firstAdds = false, secondAdds = false;
    for (const auto& face : world.exposedFaces()) {
        if (face.cell.x < 16 || face.cell.x > 24 || face.cell.z < 5 || face.cell.z > 12) continue;
        const auto first = bounceAtFace(world, face, one);
        const auto second = bounceAtFace(world, face, two);
        if (second[0] < first[0]) return 5;
        firstAdds |= first[0] > .01f;
        secondAdds |= second[0] > first[0] + .001f;
    }
    if (!firstAdds || !secondAdds) return 6;
    std::cout << "Voxel creases darken and both reflection passes contribute.\n";
}
