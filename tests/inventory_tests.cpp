#include "inventory_menu.hpp"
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
        !hotbar.consume() || hotbar.selectedStack().material() != Material::air || hotbar.consume()) return 3;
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
    Inventory bag;
    const auto pack = Hotbar::slots;
    const auto helmet = Inventory::equipmentStart + 1;
    if (!bag.restore(pack, {Material::timber, 9}) || bag.restore(helmet, {Item::pick, 1}) ||
        !bag.restore(helmet, {Item::helmet, 1})) return 9;
    bag.lift(pack, true);
    if (bag.carried != Stack{Material::timber, 5} || bag.at(pack).count != 4) return 10;
    bag.deposit(5, true);
    if (bag.at(5).count != 1 || bag.carried.count != 4) return 11;
    bag.deposit(5, false);
    if (bag.at(5).count != 5 || bag.carried.count) return 12;
    bag.lift(5, false);
    bag.deposit(pack, false);
    if (bag.at(5).count || bag.at(pack).count != 9 || bag.carried.count) return 13;

    const Vec3 feet{20.5, 1, 7.5};
    const InventoryLayout layout(1280, 720);
    InventoryMenu menu;
    DropField drops;
    const auto source = layout.slots[pack];
    menu.action(MenuButton::leftDown, source.x + 1, source.y + 1, layout, bag, drops, feet);
    menu.action(MenuButton::leftUp, 1, 1, layout, bag, drops, feet);
    if (bag.at(pack).count || bag.carried.count || drops.entries().size() != 1 ||
        drops.entries()[0].stack != Stack{Material::timber, 9}) return 14;
    drops.tick(world, feet, bag, 1. / 120.);
    if (drops.entries().size() != 1) return 15;
    drops.tick(world, feet + Vec3{2, 0, 0}, bag, 1. / 120.);
    drops.tick(world, feet, bag, 1. / 120.);
    if (!drops.entries().empty() || bag.at(0) != Stack{Material::timber, 9}) return 16;

    for (int i = 0; i < Inventory::equipmentStart; ++i) bag.restore(i, {Material::slate, 1});
    if (!drops.spawn({Item::pick, 1}, feet)) return 17;
    drops.tick(world, feet, bag, 0);
    if (drops.entries().size() != 1 || drops.entries()[0].stack != Stack{Item::pick, 1}) return 18;
    bag.restore(pack, {});
    drops.tick(world, feet, bag, 0);
    if (!drops.entries().empty() || bag.at(pack) != Stack{Item::pick, 1}) return 19;

    std::cout << "Inventory, equipment validation, drops and block-state checks passed.\n";
}
