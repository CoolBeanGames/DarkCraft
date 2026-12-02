#pragma once

#include "inventory.hpp"
#include "world.hpp"

namespace darkcraft {
struct Drop {
    Stack stack;
    Vec3 position;
    double speed = 0;
    bool pickupReady = true;
};
class DropField {
public:
    static constexpr std::size_t limit = 4096;
    bool hasRoom() const { return drops_.size() < limit; }
    bool spawn(Stack stack, Vec3 position, bool discarded = false);
    void tick(const World& world, Vec3 feet, Inventory& inventory, double step);
    const auto& entries() const { return drops_; }

private:
    std::vector<Drop> drops_;
};
}
