#pragma once

#include "inventory.hpp"

namespace darkcraft {
Stack recipe(const std::array<Stack, 9>& grid, int side);
bool takeRecipe(std::array<Stack, 9>& grid, int side, Stack& cursor);

struct FurnaceState {
    std::array<Stack, 3> slots{};
    float progress = 0;
    float burn = 0;
    bool tick(float seconds);
};
int fuelUses(Item item);
Stack smelt(Item item);
}
