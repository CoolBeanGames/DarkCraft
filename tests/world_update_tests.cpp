#include "portals.hpp"
#include "livestock.hpp"
#include "controller_crafting.hpp"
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
    for(const auto below:{Cell{22,1,7},Cell{23,1,7},Cell{21,1,7},Cell{22,1,6},Cell{22,1,8}})
        basin.set(below,Material::stone);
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
    tick(92);
    if(world.get(leaf)!=Material::air) return 6;

    World placement;
    const Cell bed{20,3,9}, head{20,3,10};
    for(int z=9;z<=10;++z) {
        placement.set({20,2,z},Material::stone);
        placement.set({20,4,z},Material::air);
    }
    placement.set(bed,Material::air);
    placement.set(head,Material::stone);
    if(placement.placeBed(bed,1,player) || placement.get(head)!=Material::stone ||
       placement.get(bed)!=Material::air) return 21;
    placement.set(head,Material::air);
    if(!placement.placeBed(bed,1,player) || placement.bedMate(bed)!=head ||
       placement.bedMate(head)!=bed || placement.overlaps({20.5,3.5,9.5}) ||
       !placement.overlaps({20.5,3.25,9.5})) return 22;

    const Cell grain{20,5,9}, diagonal{21,4,9};
    placement.set({20,4,9},Material::stone);
    placement.set({19,4,9},Material::stone);
    placement.set({20,4,8},Material::stone);
    placement.set({20,4,10},Material::stone);
    placement.set(diagonal,Material::air);
    const Cell corner{21,5,9};
    placement.set(corner,Material::stone);
    placement.set(grain,Material::sand);
    placement.simulateBlocks(.15,player);
    if(placement.get(grain)!=Material::sand || placement.get(diagonal)!=Material::air) return 54;
    placement.set(corner,Material::air);
    placement.simulateBlocks(.15,player);
    if(placement.get(grain)!=Material::air || placement.get(diagonal)!=Material::sand) return 23;

    const Cell lowerGrain{24,6,9}, upperGrain{24,7,9}, landing{24,5,9};
    placement.set(landing,Material::air);
    placement.set(lowerGrain,Material::gravel);
    placement.set(upperGrain,Material::gravel);
    placement.simulateBlocks(.15,player);
    if(placement.get(landing)!=Material::gravel || placement.get(lowerGrain)!=Material::gravel ||
       placement.get(upperGrain)!=Material::air) return 55;

    World mesh;
    const Cell tall{20,4,9},low{21,4,9};
    mesh.set(tall,Material::lava10);
    mesh.set(low,Material::lava4);
    if(mesh.liquidHeight(tall)!=1.f || mesh.liquidHeight(low)>.401f ||
       !std::ranges::any_of(mesh.exposedFaces(),[&](const Face& face){return face.cell==tall&&face.side==0;}))
        return 24;
    if(mesh.heatAt({20.5,4,9.5})<=0 || miningYield(Material::fire)!=Item(Material::air)) return 25;

    DropField loose;
    Inventory pickup;
    placement.set({21,6,9},Material::sand);
    if(!loose.spawn({Material::stone,1},{21.5,6.12,9.5})) return 28;
    loose.tick(placement,player,pickup,.01);
    if(loose.entries().empty() || std::floor(loose.entries()[0].position.x)==21 &&
       std::floor(loose.entries()[0].position.y)==6 && std::floor(loose.entries()[0].position.z)==9) return 29;

    World fallWorld;
    for(int y=2;y<=13;++y) fallWorld.set({20,y,7},Material::air);
    fallWorld.set({20,1,7},Material::stone);
    Vec3 body{20.5,11,7.5};
    MobMotion motion;
    float fall=0;
    for(int i=0;i<120;++i) fall+=motion.tick(fallWorld,body,.016f);
    if(fall<50 || std::abs(body.y-2.)>.02) return 30;

    std::array<int,3> spawnHeights{};
    for(int i=0;i<3;++i) {
        const auto seed=std::array<std::uint32_t,3>{7241,9031,50912}[i];
        const auto at=spawnSite(seed);
        spawnHeights[i]=surfaceAt(seed,at.x,at.z);
        const auto key=chunkAt(at.x,at.z);
        const auto column=generateColumn(seed,key);
        if(std::ranges::any_of(column.blocks,[](Material m){return sourceFluid(m);}) ||
           !solid(column.blocks[columnIndex(at.x-key.x*chunkSize,spawnHeights[i],at.z-key.z*chunkSize)])) return 31;
    }
    if(spawnHeights[0]==spawnHeights[1] && spawnHeights[1]==spawnHeights[2]) return 32;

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
    for(int i=0;i<chestSize;++i) book.at(receiver).chest[i]={Material::stone,64};
    const auto capacity=stackLimit(Item(Material::planks));
    book.at(receiver).chest[0]={Material::planks,capacity-1};
    inventory.restore(11,{Material::planks,5});
    slots.quickMove(11);
    if(inventory.at(11)!=Stack{Material::planks,5} || book.at(receiver).chest[0].count!=capacity-1) return 26;
    book.at(receiver).chest[1]={};
    slots.quickMove(11);
    if(inventory.at(11).count || book.at(receiver).chest[0].count!=capacity ||
       book.at(receiver).chest[1]!=Stack{Material::planks,4}) return 27;
    if(miningRate(Material::ironOre,Item::pick)<=0 || miningRate(Material::goldOre,Item::pick)!=0 ||
       miningRate(Material::obsidian,Item(197))<=0) return 11;
    StationMenu ovenMenu;
    ovenMenu.kind=Material::furnace;
    ovenMenu.block=furnace;
    StationInventory infinite(inventory,ovenMenu,book,true);
    inventory.hotbar.restore(2,{Material::sand,1});
    oven.slots[0]={};
    infinite.lift(2,false);
    infinite.deposit(Inventory::slots,false);
    if(oven.slots[0]!=Stack{Material::sand,64} || inventory.carried!=Stack{Material::sand,64} ||
       inventory.at(2)!=Stack{Material::sand,1} || !inventory.infiniteCursor) return 33;
    infinite.cancelTemplate();
    infinite.quickMove(2);
    if(oven.slots[0]!=Stack{Material::sand,64} || inventory.infiniteCursor ||
       inventory.at(2)!=Stack{Material::sand,1}) return 34;
    inventory=Inventory{};
    StationMenu craftMenu;
    craftMenu.personal[0]={Material::timber,17};
    StationInventory batch(inventory,craftMenu,book);
    batch.quickMove(Inventory::slots+craftMenu.side());
    if(inventory.at(0)!=Stack{Material::planks,64} || craftMenu.personal[0]!=Stack{Material::timber,1}) return 35;
    batch.quickMove(Inventory::slots+craftMenu.side());
    if(inventory.at(1)!=Stack{Material::planks,4} || craftMenu.personal[0].count) return 36;
    const Cell flame{21,4,6}, rain{21,5,6};
    world.set(flame,Material::fire);
    world.set(rain,Material::waterSource);
    if(world.get(flame)==Material::fire) return 37;
    std::array<Stack,9> ingredients{};
    for(int i=0;i<6;++i) ingredients[i]={Item::gunpowder,1};
    for(int i=6;i<9;++i) ingredients[i]={Material::gravel,1};
    if(recipe(ingredients,3)!=Stack{Material::tnt,1}) return 38;
    ingredients={};ingredients[0]={Item::bone,1};
    if(recipe(ingredients,2)!=Stack{Item::boneMeal,3}) return 39;
    const Cell farm{21,4,6},sprout{21,5,6};
    world.set(farm,Material::tilledSoil);
    world.set(sprout,Material::wheatSeedling);
    if(!world.fertilize(sprout,player) || world.get(sprout)!=Material::wheatRipe) return 40;
    world.set({22,4,6},Material::waterSource);
    tick(120);
    if(world.get(farm)!=Material::wetTilledSoil) return 41;
    World portals;
    const Portal frame{{20,5,9},true};
    buildSisterPortal(portals,frame);
    if(!portalFrame(portals,frame,true) || !findPortal(portals,frame.cell(1,2),true)) return 42;
    portals.set(frame.cell(0,2),Material::air);
    collapsePortal(portals,frame.cell(0,2));
    if(portals.get(frame.cell(1,2))!=Material::air) return 43;
    portals.set(frame.cell(0,2),Material::obsidian);
    if(!ignitePortal(portals,frame.cell(1,0)) || !portalFrame(portals,frame,true)) return 44;
    const Portal wideFrame{{26,2,6},false,5,6};
    buildSisterPortal(portals,wideFrame);
    for(int h=1;h<wideFrame.height-1;++h) for(int w=1;w<wideFrame.width-1;++w)
        portals.set(wideFrame.cell(w,h),h==1?Material::fire:Material::air);
    if(!ignitePortal(portals,wideFrame.cell(2,0)) ||
       findPortal(portals,wideFrame.cell(3,4),true)!=wideFrame) return 50;
    const Portal floorFrame{{11,7,19},true,15,4,true};
    buildSisterPortal(portals,floorFrame);
    for(int h=1;h<floorFrame.height-1;++h) for(int w=1;w<floorFrame.width-1;++w)
        portals.set(floorFrame.cell(w,h),Material::air);
    if(!ignitePortal(portals,floorFrame.cell(1,0)) ||
       findPortal(portals,floorFrame.cell(11,2),true)!=floorFrame) return 51;
    portals.set(floorFrame.cell(14,1),Material::air);
    collapsePortal(portals,floorFrame.cell(14,1));
    if(portalBlock(portals.get(floorFrame.cell(1,1)))) return 52;
    std::array<Stack,9> sword{};
    sword[0]={Item::crystal,1};sword[3]={Item::crystal,1};sword[6]={Item::stick,1};
    if(recipe(sword,3)!=Stack{Item::crystalSword,1} ||
       smelt(Item::rawEnergenium)!=Stack{Item::activatedEnergenium,1} ||
       smelt(Item::activatedEnergenium)!=Stack{Item::enrichedEnergenium,1} ||
       smelt(Item::enrichedEnergenium)!=Stack{Item::energeniumIngot,1}) return 45;
    const auto cavern=generateColumn(7241,{0,0},Dimension::sorrow);
    for(int z=0;z<chunkSize;++z) for(int x=0;x<chunkSize;++x)
        if(cavern.blocks[columnIndex(x,minY,z)]!=Material::sorrowStone ||
           cavern.blocks[columnIndex(x,maxY-1,z)]!=Material::sorrowStone ||
           cavern.blocks[columnIndex(x,45,z)]!=Material::air) return 46;
    World reactions;
    const Cell pool{20,4,6}, beach{21,4,6}, ice{20,4,7}, snow{19,4,6};
    for(int z=4;z<=8;++z) for(int x=17;x<=24;++x) {
        reactions.set({x,3,z},Material::stone);
        reactions.set({x,4,z},Material::air);
        reactions.set({x,5,z},Material::air);
    }
    reactions.set(beach,Material::sand);
    reactions.set(ice,Material::ice);
    reactions.set(snow,Material::snow);
    reactions.set(pool,Material::lavaSource);
    for(int i=0;i<18;++i) reactions.simulateBlocks(.01f,player);
    if(reactions.get(beach)!=Material::glass || reactions.get(ice)!=Material::waterMelt75 ||
       reactions.get(snow)!=Material::water1 || reactions.safeMobStep({20.5,4,6.5})) {
        std::cerr<<"Lava reaction materials "<<int(reactions.get(beach))<<' '<<int(reactions.get(ice))<<' '
                 <<int(reactions.get(snow))<<' '<<int(reactions.get(pool))<<'\n';
        return 47;
    }
    const Cell lighterFlame{23,4,6};
    reactions.set({23,3,6},Material::stone);
    reactions.set(lighterFlame,Material::air);
    if(!reactions.igniteFire(lighterFlame) || reactions.igniteFire({23,5,6})) return 48;
    if(!acrossDoor(doorPart(true,true,false)) || !openDoor(doorPart(true,true,true)) ||
       miningYield(doorPart(true,false,false))!=Item(Material::door)) return 49;
    const auto route=reactions.mobDetour({20.5,4,5.5},{20.5,4,8.5});
    if(!route || !reactions.safeMobStep(*route)) return 53;
    World paddock;
    for(int z=10;z<=16;++z) for(int x=10;x<=16;++x)
        for(int y=3;y<=7;++y) paddock.set({x,y,z},y==3?Material::stone:Material::air);
    const Cell barrier{11,4,11}, under{11,3,11}, beside{12,4,11};
    paddock.set(barrier,Material::fence);
    paddock.set(beside,Material::stone);
    const auto faces=paddock.exposedFaces();
    if(!paddock.overlaps({11.5,5.40,11.5}) || paddock.overlaps({11.5,5.56,11.5}) ||
       !std::ranges::any_of(faces,[&](Face f){return f.cell==under && f.side==2;}) ||
       !std::ranges::any_of(faces,[&](Face f){return f.cell==beside && f.side==1;})) return 56;
    paddock.set(barrier,Material::fenceGate);
    if(!paddock.overlaps({11.5,5.40,11.5})) return 57;
    paddock.set(barrier,Material::fenceGateOpen);
    if(paddock.overlaps({11.5,4,11.5})) return 58;
    Livestock herd;
    auto& ewe=herd.animals[0];
    auto& partner=herd.animals[3];
    auto& cow=herd.animals[1];
    ewe.feet=Vec3{13.5,4,14.5};partner.feet=Vec3{14.5,4,14.5};cow.feet=Vec3{15.5,4,11.5};
    DropField wool;
    if(herd.use(paddock,{13.5,4.62,13.3},{0,0,1},3,Item::wheat,wool)!=Livestock::Use::fed ||
       herd.use(paddock,{14.5,4.62,13.3},{0,0,1},3,Item::wheat,wool)!=Livestock::Use::fed) return 59;
    herd.breed(paddock);
    auto& lamb=herd.animals[Livestock::wildCount];
    if(!lamb.feet || lamb.growth!=300 || ewe.love || partner.love) return 60;
    if(herd.use(paddock,{14.,4.3,13.3},{0,0,1},3,Item::wheat,wool)!=Livestock::Use::fed ||
       lamb.growth!=255 || lamb.love>0) return 61;
    if(herd.use(paddock,{13.5,4.62,13.3},{0,0,1},3,Item::shears,wool)!=Livestock::Use::sheared ||
       wool.entries().size()!=1 || ewe.woolRegrow!=60) return 62;
    if(herd.use(paddock,{15.5,4.62,10.3},{0,0,1},3,Item::bucket,wool)!=Livestock::Use::milked) return 63;
    Inventory supplies;
    StationMenu recipeMenu;
    supplies.hotbar.restore(0,{Item::ironIngot,2});
    if(!fillControllerRecipe(supplies,recipeMenu,controllerRecipes[4]) || supplies.at(0).count ||
       recipe(recipeMenu.personal,2)!=Stack{Item::shears,1}) return 64;
    auto worn=Stack{Item::pick,1,131};
    inventory.hotbar.restore(0,worn);
    if(!inventory.hotbar.damageTool()||inventory.at(0).count) return 12;
    std::cout<<"Fluid mixing and recession, leaf decay, hopper ports, quick transfers and tool wear verified.\n";
}
catch(const std::exception& error) { std::cerr<<error.what()<<std::endl; return 20; }
