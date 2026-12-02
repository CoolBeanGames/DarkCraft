#include "stations.hpp"
#include "combat.hpp"
#include <iostream>

using namespace darkcraft;

int main() try {
    World world;
    const Vec3 player{20.5,1,7.5};
    for(int z=3;z<=13;++z) for(int x=14;x<=26;++x)
        for(int y=1;y<=7;++y) world.set({x,y,z},Material::air);
    auto tick=[&](int frames) {for(int i=0;i<frames;++i) world.simulateBlocks(.15,player);};
    const Cell source{17,1,7}, next{18,1,7};
    world.set(source,Material::waterSource);
    tick(8);
    if(world.get(next)!=Material::water7 || world.get({16,1,7})!=Material::water7 ||
       world.get({17,1,6})!=Material::water7 || world.get({17,1,8})!=Material::water7 ||
       world.get({19,1,7})!=Material::water4 || world.get({20,1,7})!=Material::water1 ||
       liquid(world.get({21,1,7})) || !world.waterAt({20.5,1.025,7.5}) ||
       world.waterAt({20.5,1.12,7.5})) return 1;
    world.set(source,Material::air);
    tick(21);
    if(liquid(world.get(next))||liquid(world.get(source))) return 2;
    world.set(source,Material::waterSource);
    world.set(next,Material::lavaSource);
    tick(3);
    if(world.get(next)!=Material::obsidian) return 3;
    const Cell flowing{17,1,8};
    world.set(flowing,Material::lava1);
    tick(3);
    if(world.get(flowing)!=Material::cobblestone) return 4;

    World basin;
    const Cell gap{20,2,7};
    for(int x=18;x<=23;++x) for(int z=5;z<=10;++z)
        for(int y=2;y<=5;++y) basin.set({x,y,z},Material::air);
    for(int x=19;x<=22;++x) for(int z=6;z<=9;++z)
        basin.set({x,2,z},Material::stone);
    for(int x=20;x<=21;++x) for(int z=7;z<=8;++z) {
        basin.set({x,1,z},Material::stone);
        basin.set({x,2,z},Material::waterSource);
    }
    auto tickBasin=[&](int frames) {for(int i=0;i<frames;++i) basin.simulateBlocks(.15,player);};
    tickBasin(8);
    basin.set(gap,Material::air);
    tickBasin(8);
    if(basin.get(gap)!=Material::waterSource || basin.get({21,2,8})!=Material::waterSource) return 13;
    basin.set(gap,Material::soil);
    tickBasin(8);
    if(basin.get(gap)!=Material::soil) return 14;
    basin.set({22,1,7},Material::stone);
    basin.set({22,2,7},Material::sand);
    tickBasin(5);
    if(basin.get({22,2,7})!=Material::wetSand ||
       smelt(Item(Material::wetSand))!=Stack{Material::sand,1} || smelt(Item(Material::sand))!=Stack{Material::glass,1}) return 15;

    World cascade;
    for(int x=18;x<=26;++x) for(int y=1;y<=6;++y) cascade.set({x,y,11},Material::air);
    cascade.set({20,3,11},Material::stone);
    cascade.set({21,3,11},Material::stone);
    cascade.set({20,4,11},Material::waterSource);
    for(int i=0;i<15;++i) cascade.simulateBlocks(.15,player);
    if(cascade.get({22,4,11})!=Material::water4 || cascade.get({22,3,11})!=Material::water10 ||
       cascade.get({22,2,11})!=Material::water10) return 16;

    World fire;
    for(int x=16;x<=26;++x) for(int y=1;y<=6;++y) for(int z=4;z<=12;++z)
        fire.set({x,y,z},Material::air);
    fire.set({20,2,7},Material::lavaSource);
    fire.set({20,2,8},Material::coalBlock);
    fire.set({20,3,9},Material::craftingTable);
    for(int y=1;y<=5;++y) for(int z=5;z<=11;++z) fire.set({22,y,z},Material::stone);
    fire.set({23,2,8},Material::chest);
    for(int i=0;i<40;++i) fire.simulateBlocks(.15,player);
    if(fire.get({20,2,8})!=Material::burningCoal ||
       fire.get({20,3,9})!=Material::fire || fire.get({23,2,8})!=Material::chest) return 19;

    const Cell log{23,2,6},leaf{24,2,6};
    world.set(log,Material::timber);
    world.set(leaf,Material::leaves);
    tick(16);
    if(world.get(leaf)!=Material::leaves) return 5;
    world.set(log,Material::air);
    tick(18);
    if(world.get(leaf)!=Material::air) return 6;

    StationBook book;
    DropField drops;
    const Cell hopper{24,3,7}, furnace{24,2,7}, bottom{24,1,7}, receiver{24,0,7}, rear{24,2,8};
    world.set(hopper,Material::hopper);world.set(furnace,Material::furnace);
    world.set(bottom,Material::hopper);world.set(receiver,Material::chest);world.set(rear,Material::hopper);
    stationAt(book,bottom,Material::hopper);
    stationAt(book,hopper,Material::hopper).chest[0]={Material::sand,2};
    auto& fuel=stationAt(book,rear,Material::hopper);
    fuel.direction={0,0,-1};fuel.chest[0]={Item::coal,2};
    tickHoppers(world,book,drops);
    if(!book.contains(furnace)) { std::cerr<<"no furnace state\n";return 17; }
    auto& oven=book.at(furnace).furnace;
    if(oven.slots[0].item!=Item(Material::sand) || oven.slots[1].item!=Item::coal) return 7;
    oven.tick(4);
    tickHoppers(world,book,drops);
    tickHoppers(world,book,drops);
    if(!book.contains(receiver)) { std::cerr<<"no receiving chest state\n";return 18; }
    if(book.at(receiver).chest[0]!=Stack{Material::glass,1}) return 8;

    Inventory inventory;
    StationMenu menu;
    menu.kind=Material::chest;menu.block=receiver;
    StationInventory slots(inventory,menu,book);
    inventory.restore(11,{Material::stone,4});
    slots.quickMove(11);
    if(inventory.at(11).count || book.at(receiver).chest[1].count!=4) return 9;
    slots.quickMove(Inventory::slots+1);
    if(inventory.at(0)!=Stack{Material::stone,4} || book.at(receiver).chest[1].count) return 10;
    if(miningRate(Material::ironOre,Item::pick)<=0 || miningRate(Material::goldOre,Item::pick)!=0 ||
       miningRate(Material::obsidian,Item(197))<=0) return 11;
    auto worn=Stack{Item::pick,1,131};
    inventory.hotbar.restore(0,worn);
    if(!inventory.hotbar.damageTool()||inventory.at(0).count) return 12;
    std::cout<<"Fluid mixing and recession, leaf decay, hopper ports, quick transfers and tool wear verified.\n";
}
catch(const std::exception& error) { std::cerr<<error.what()<<std::endl; return 20; }
