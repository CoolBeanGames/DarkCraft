#include "drops.hpp"

#include <cmath>

namespace darkcraft {
bool DropField::spawn(Stack stack, Vec3 position, bool discarded) {
    if (!hasRoom() || !stack.count || !validStack(stack)) return false;
    drops_.push_back({stack, position, 0, !discarded});
    return true;
}

void DropField::tick(const World& world, Vec3 feet, Inventory& inventory, double step) {
    for (auto& drop : drops_) {
        auto& p = drop.position;
        const double dx = p.x - feet.x, dz = p.z - feet.z;
        if (std::abs(dx) > 22 || std::abs(dz) > 22) {
            drop.pickupReady = true;
            continue;
        }
        const int x = int(std::floor(p.x)), z = int(std::floor(p.z));
        if (world.outdoors() && !world.loaded(chunkAt(x, z))) continue;
        if (step > 0) {
            drop.speed = std::max(-10., drop.speed - 14 * step);
            const double next = p.y + drop.speed * step;
            const int floorY = world.outdoors() ? minY : 0;
            const int testY = int(std::floor(next - .01));
            if (next <= floorY || world.get({x, testY, z}) != Material::air) {
                p.y = std::max(double(floorY), testY + 1.);
                drop.speed = 0;
            } else {
                p.y = next;
            }
        }
        const bool nearby = dx * dx + dz * dz <= 1.0 && p.y >= feet.y - .45 && p.y <= feet.y + 1.8;
        if (!nearby) drop.pickupReady = true;
        else if (drop.pickupReady) inventory.collect(drop.stack);
    }
    std::erase_if(drops_, [](const Drop& drop) { return drop.stack.count == 0; });
}
}
