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

    if (miningYield(Material::stone) != Item(Material::cobblestone) ||
        miningYield(Material::grass) != Item(Material::soil) ||
        miningYield(Material::coalOre) != Item::coal ||
        materialOf(Item::coal) != Material::air || !validStack({Item::coal, 16})) return 20;

    const Vec3 away{22.5, 1, 10.5};
    const Cell support{24, 2, 7}, sand{24, 3, 7}, gravel{24, 4, 7};
    world.set(support, Material::stone);
    for(int y=1;y<=3;++y) for(const auto d:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1}})
        world.set({sand.x+d.x,y,sand.z+d.z},Material::stone);
    world.set(sand, Material::sand);
    world.set(gravel, Material::gravel);
    world.setStress(gravel, 3);
    world.simulateBlocks(.15, away);
    if (world.get(sand) != Material::sand || world.get(gravel) != Material::gravel) return 21;
    world.set(support, Material::air);
    for (int i = 0; i < 8; ++i) world.simulateBlocks(.15, away);
    if (world.get({24, 1, 7}) != Material::sand || world.get({24, 2, 7}) != Material::gravel ||
        world.get(gravel) != Material::air || world.state({24, 2, 7}).stress != 3) return 22;

    const Cell grass{20, 3, 6}, up{21, 4, 6}, farUp{19, 5, 6}, covered{20, 3, 7};
    world.set(up, Material::soil);
    world.set(farUp, Material::soil);
    world.set({20, 4, 7}, Material::stone);
    world.set(covered, Material::soil);
    world.set(grass, Material::grass);
    world.simulateBlocks(.15, away);
    if (world.get(up) != Material::soil) return 23;
    world.simulateBlocks(2.5, away);
    if (world.get(up) != Material::grass || world.get(farUp) != Material::soil ||
        world.get(covered) != Material::soil) return 24;
    world.set({20, 4, 7}, Material::air);
    world.simulateBlocks(2.5, away);
    if (world.get(covered) != Material::grass) return 25;

    Inventory painting;
    painting.carried = {Material::stone, 6};
    painting.restore(pack + 1, {Material::gravel, 1});
    const auto firstSlot = layout.slots[pack], lastSlot = layout.slots[pack + 4];
    auto gesture = [&](MenuButton button, UiRect slot) {
        return menu.action(button, slot.x + 2, slot.y + 2, layout, painting, drops, feet);
    };
    gesture(MenuButton::rightDown, firstSlot);
    gesture(MenuButton::rightMove, lastSlot);
    gesture(MenuButton::rightMove, firstSlot);
    gesture(MenuButton::rightUp, lastSlot);
    if (painting.carried.count != 2 || painting.at(pack).count != 1 ||
        painting.at(pack + 1) != Stack{Material::gravel, 1} ||
        painting.at(pack + 2).count != 1 || painting.at(pack + 3).count != 1 ||
        painting.at(pack + 4).count != 1) return 26;

    Inventory split;
    split.carried={Material::stone,64};
    InventoryMenu splitMenu;
    const auto left=layout.slots[0], middle=layout.slots[1], right=layout.slots[2];
    splitMenu.action(MenuButton::leftDown,left.x+2,left.y+2,layout,split,drops,feet);
    splitMenu.action(MenuButton::leftMove,middle.x+2,middle.y+2,layout,split,drops,feet);
    if(split.at(0).count || split.carried.count!=64) return 31;
    splitMenu.action(MenuButton::leftUp,right.x+2,right.y+2,layout,split,drops,feet);
    if(split.at(0).count!=21 || split.at(1).count!=21 || split.at(2).count!=21 || split.carried.count!=1)
        return 32;
    std::cout << "Inventory, equipment validation, drops and block-state checks passed.\n";
}
