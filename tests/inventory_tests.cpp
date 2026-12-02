#include "inventory.hpp"
#include "world.hpp"

#include <iostream>

using namespace darkcraft;

int main() {
    Hotbar hotbar;
    World world;
    const Cell a{20, 1, 8}, b{21, 1, 8};
    world.set(a, Material::slate);
    world.set(b, Material::slate);
    if (!world.setStress(a, 4.f) || world.damage(a, 3.f) ||
        world.state(a).health != 9.f || world.state(a).stress != 4.f ||
        world.state(b).health != 12.f || world.state(b).stress != 0.f) return 1;
    for (const Cell cell : {a, b}) {
        const auto material = world.get(cell);
        if (!world.damage(cell, 12.f) || !hotbar.add(material)) return 2;
    }
    if (hotbar.selectedStack().count != 2 || !hotbar.consume() || hotbar.selectedStack().count != 1 ||
        !hotbar.consume() || hotbar.selectedStack().material != Material::air || hotbar.consume()) return 3;
    if (!world.set(a, Material::slate) || world.state(a).health != block(Material::slate).maxHealth ||
        world.state(a).stress != 0.f) return 4;
    if (miningDamage(Material::slate, Tool::pick, Material::air) <=
        miningDamage(Material::slate, Tool::hand, Material::air)) return 5;
    world.set(a, Material::ember);
    if (world.groundDamage({20.5f, 2.f, 8.5f}) <= 0 || block(Material::ember).emission <= 0) return 6;
    hotbar.select(9);
    hotbar.cycle(1);
    if (hotbar.selected() != 0) return 7;
    hotbar.cycle(-1);
    if (hotbar.selected() != 9) return 8;
    std::cout << "Block state, mining, contact damage and hotbar checks passed.\n";
}
