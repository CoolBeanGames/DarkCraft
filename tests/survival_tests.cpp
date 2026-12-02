#include "stations.hpp"
#include "combat.hpp"
#include "options.hpp"

#include <iostream>

using namespace darkcraft;
int main() {
    const auto wood = Stack{Material::planks, 1}, rock = Stack{Material::cobblestone, 1}, stick = Stack{Item::stick, 1};
    std::array<Stack,9> grid{};
    grid[3] = {Material::timber,2};
    Stack cursor;
    if (!takeRecipe(grid,2,cursor) || cursor != Stack{Material::planks,4} || grid[3].count != 1) return 1;
    grid = {Stack{},wood,Stack{},wood};
    if (recipe(grid,2) != Stack{Item::stick,4}) return 2;
    grid = {wood,wood,wood,wood};
    if (recipe(grid,2) != Stack{Material::craftingTable,1}) return 3;
    grid = {Stack{Item::coal,1},Stack{},stick};
    if (recipe(grid,2) != Stack{Material::ember,4}) return 4;
    grid = {rock,rock,rock,rock};
    if (recipe(grid,2) != Stack{Material::stoneBrick,4}) return 5;
    grid = {wood,wood,wood,wood,Stack{},wood,wood,wood,wood};
    if (recipe(grid,3) != Stack{Material::chest,1}) return 6;
    grid = {rock,rock,rock,rock,Stack{},rock,rock,rock,rock};
    if (recipe(grid,3) != Stack{Material::furnace,1}) return 7;
    grid = {Stack{},wood,wood,Stack{},wood,wood,Stack{},wood,wood};
    if (recipe(grid,3) != Stack{Material::door,3}) return 8;
    grid = {stick,Stack{},stick,stick,stick,stick,stick,Stack{},stick};
    if (recipe(grid,3) != Stack{Material::ladder,3}) return 9;
    grid = {wood,Stack{},Stack{},wood,wood,Stack{},wood,wood,wood};
    if (recipe(grid,3) != Stack{Material::woodStairs,4}) return 10;
    grid = {rock,rock,rock,Stack{},stick,Stack{},Stack{},stick,Stack{}};
    if (recipe(grid,3) != Stack{Item::pick,1}) return 11;

    FurnaceState furnace;
    furnace.slots = {Stack{Material::timber,2},stick,Stack{}};
    if (!furnace.tick(4) || furnace.tick(.2f) || furnace.slots[2] != Stack{Item::charcoal,1}) return 12;
    furnace = {};
    furnace.slots = {Stack{Material::cobblestone,10},Stack{Item::coal,1},Stack{}};
    for (int i=0;i<8;++i) if (!furnace.tick(4)) return 13;
    if (furnace.tick(.2f) || furnace.slots[2] != Stack{Material::stone,8}) return 14;

    furnace = {};
    furnace.slots = {Stack{Material::cobblestone,10},Stack{Item::charcoal,1},Stack{}};
    for (int i=0;i<230;++i) furnace.tick(.15f);
    if (furnace.slots[2] != Stack{Material::stone,8} || furnace.slots[0].count != 2) return 22;
    Inventory inv;
    StationBook book;
    StationMenu menu;
    menu.kind = Material::chest;
    menu.block = {18,1,7};
    menu.paired = Cell{19,1,7};
    StationInventory station(inv,menu,book);
    inv.carried = {Material::stone,13};
    station.deposit(Inventory::slots + chestSize + 1,false);
    if (inv.carried.count || book.at(*menu.paired).chest[1].count != 13) return 15;
    station.lift(Inventory::slots + chestSize + 1,true);
    if (inv.carried.count != 7 || book.at(*menu.paired).chest[1].count != 6) return 16;
    World world;
    world.set(menu.block,Material::chest);
    world.set(*menu.paired,Material::chest);
    if (chestPartner(world,menu.block) != menu.paired) return 17;
    const Cell closed{20,2,9};
    world.set(closed,Material::door);
    auto seesDoor = [&](bool light) { return world.trace({20.5,2.5,8.5},{0,0,1},2,light); };
    if (!seesDoor(true) || seesDoor(true)->block != closed) return 18;
    world.set(closed,Material::doorOpen);
    if (seesDoor(true) || !seesDoor(false) || !world.overlaps({18.5,1,7.5})) return 19;
    if (fallDamage(3.9) || fallDamage(4) != 10 || fallDamage(7) != 40) return 20;
    if (miningRate(Material::coalOre,Item::woodPick) || miningRate(Material::coalOre,Item::woodAxe) ||
        miningRate(Material::coalOre,Item::pick) <= 0 ||
        miningRate(Material::timber,Item::stoneAxe) <= miningRate(Material::timber,Item::woodAxe) ||
        miningRate(Material::soil,Item::woodShovel) <= miningRate(Material::soil,Item::pick) ||
        attackDamage(Item::stoneSword) <= attackDamage(Item::woodSword)) return 21;
    Combat duel;
    duel.enemy = Vec3{21.5,1,10};
    if (!duel.attack(world,{21.5,2,8.5},{0,0,1},Item::stoneSword) || duel.health != 10) return 23;
    if (!duel.attack(world,{21.5,2,8.5},{0,0,1},Item::stoneSword) || duel.health != 10) return 24;
    world.set({21,2,9},Material::stone);
    if (duel.attack(world,{21.5,2,8.5},{0,0,1},Item::stoneSword)) return 25;
    if (GraphicsOptions{}.window(false) != 8 || GraphicsOptions{}.window(true) != 12 ||
        GraphicsOptions{3,2}.window(false) != 16) return 26;
    std::cout << "Recipes, paired storage, fuel, door occlusion, fall damage and tool tiers verified.\n";
}
