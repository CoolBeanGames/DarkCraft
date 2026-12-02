#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace darkcraft {
enum class Material : std::uint8_t {
    air, slate, limestone, ironstone, timber, books, growth, ember,
    soil, grass, sand, leaves, stone, cobblestone, gravel, coalOre, planks, craftingTable, chest, furnace, furnaceLit,
    door, doorOpen, ladder, woodStairs, stoneStairs, stoneBrick, doorUpper, doorUpperOpen,
    copperOre, ironOre, goldOre, sapphireOre, diamondOre, copperBlock, ironBlock, goldBlock, sapphireBlock, diamondBlock, fence, eternalTorch, hopper, glass, pane, wool, bed, wildGrass, sapling, obsidian, wallTorchXPos, wallTorchXNeg, wallTorchZPos, wallTorchZNeg, eternalWallXPos, eternalWallXNeg, eternalWallZPos, eternalWallZNeg, waterSource, water1, water2, water3, water4, water5, water6, water7, water8, water9, water10, lavaSource, lava1, lava2, lava3, lava4, lava5, lava6, lava7, lava8, lava9, lava10, wetSand, coalBlock, burningCoal, fire, bedNorth, bedNorthEnd, bedSouth, bedSouthEnd, bedWest, bedWestEnd, bedEast, bedEastEnd, tilledSoil, wetTilledSoil, wheatSeedling, wheatYoung, wheatRipe, tnt, snow, ice, sorrowStone, sorrowDirt, sorrowSand, sorrowTimber, sorrowLeaves, crystalOre, uraniumOre, energeniumOre, sorrowPortal, doorAcross, doorAcrossOpen, doorAcrossUpper, doorAcrossUpperOpen, waterMelt75, sorrowPortalFloor, fenceGate, fenceGateOpen, fenceGateAcross, fenceGateAcrossOpen, count
};
enum class Tool : std::uint8_t { hand, pick, axe, shovel, hoe, sword };

struct BlockDefinition {
    std::string_view name;
    float mass;
    float maxHealth;
    float resistance;
    float contactDamagePerSecond;
    Tool preferredTool;
    Material effectiveBlock;
    std::array<float, 3> tint;
    float emission;
    float lightRange;
};

// IDs are stable and used in saves. Append new materials before count.
inline constexpr std::array<BlockDefinition, int(Material::count)> catalog{{
    {"Air",        0,  0, 0,   0, Tool::hand,   Material::air,       {},                 0, 0},
    {"Slate",     22, 12, 2,   0, Tool::pick,   Material::ironstone, {.42f,.42f,.45f},  0, 0},
    {"Limestone", 18,  9, 1,   0, Tool::pick,   Material::ironstone, {.69f,.60f,.46f},  0, 0},
    {"Ironstone", 31, 16, 3,   0, Tool::pick,   Material::slate,     {.46f,.27f,.23f},  0, 0},
    {"Timber",     7,  8, 1,   0, Tool::axe,    Material::air,       {.36f,.24f,.14f},  0, 0},
    {"Books",      5,  4, 0,   0, Tool::axe,    Material::air,       {.40f,.28f,.20f},  0, 0},
    {"Growth",     4,  5, 0,   0, Tool::hand,   Material::air,       {.16f,.49f,.57f},  .8f, 8},
    {"Torch",      2,  4, 0,   6, Tool::hand,   Material::air,       {1.f,.63f,.24f},   1, 9},
    {"Dirt",      11,  6, 0,   0, Tool::shovel, Material::air,       {.34f,.24f,.16f},  0, 0},
    {"Grass",     11,  6, 0,   0, Tool::shovel, Material::air,       {.30f,.40f,.20f},  0, 0},
    {"Sand",      14,  4, 0,   0, Tool::shovel, Material::air,       {.69f,.58f,.39f},  0, 0},
    {"Leaves",     2,  3, 0,   0, Tool::axe,    Material::air,       {.19f,.33f,.15f},  0, 0},
    {"Stone",     24, 12, 2,   0, Tool::pick,   Material::ironstone, {.47f,.49f,.48f},  0, 0},
    {"Cobblestone",22,10, 2,   0, Tool::pick,   Material::ironstone, {.40f,.42f,.41f},  0, 0},
    {"Gravel",    15,  5, 0,   0, Tool::shovel, Material::air,       {.46f,.43f,.39f},  0, 0},
    {"Coal ore",  21, 11, 2,   0, Tool::pick,   Material::air,       {.47f,.49f,.48f},  0, 0},
    {"Wood planks", 6,8,1,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
    {"Crafting table",8,10,1,0,Tool::axe,Material::air,{.58f,.35f,.18f},0,0},
    {"Chest",8,10,1,0,Tool::axe,Material::air,{.62f,.38f,.15f},0,0},
    {"Furnace",24,14,2,0,Tool::pick,Material::air,{.36f,.35f,.34f},0,0},
    {"Furnace cooking",24,14,2,0,Tool::pick,Material::air,{.95f,.53f,.23f},.76f,8},
    {"Door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Open door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Ladder",2,4,0,0,Tool::axe,Material::air,{.56f,.40f,.24f},0,0},
    {"Wood stairs",6,8,1,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
    {"Stone stairs",20,12,2,0,Tool::pick,Material::air,{.49f,.50f,.47f},0,0},
    {"Stone brick",25,14,2,0,Tool::pick,Material::air,{.52f,.51f,.48f},0,0},
    {"Door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Open door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Copper ore", 8, 12, 0, 0, Tool::pick, Material::air, { .61f,.40f,.30f}, 0, 0},
    {"Iron ore", 8, 12, 0, 0, Tool::pick, Material::air, {.53f,.49f,.43f}, 0, 0},
    {"Gold ore", 8, 12, 0, 0, Tool::pick, Material::air, {.67f,.54f,.29f}, 0, 0},
    {"Sapphire ore", 8, 12, 0, 0, Tool::pick, Material::air, {.33f,.44f,.67f}, 0, 0},
    {"Diamond ore", 8, 12, 0, 0, Tool::pick, Material::air, {.37f,.62f,.62f}, 0, 0},
    {"Copper block", 8, 12, 0, 0, Tool::pick, Material::air, {.77f,.41f,.24f}, 0, 0},
    {"Iron block", 8, 12, 0, 0, Tool::pick, Material::air, {.65f,.65f,.62f}, 0, 0},
    {"Gold block", 8, 12, 0, 0, Tool::pick, Material::air, {.83f,.69f,.23f}, 0, 0},
    {"Sapphire block", 8, 12, 0, 0, Tool::pick, Material::air, {.23f,.35f,.79f}, 0, 0},
    {"Diamond block", 8, 12, 0, 0, Tool::pick, Material::air, {.35f,.75f,.71f}, 0, 0},
    {"Wood fence", 8, 6, 0, 0, Tool::axe, Material::air, {.53f,.37f,.21f}, 0, 0},
    {"Permanent torch", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.78f,.40f}, 1.2, 13},
    {"Hopper", 8, 12, 0, 0, Tool::pick, Material::air, {.31f,.33f,.35f}, 0, 0},
    {"Glass", 8, 6, 0, 0, Tool::hand, Material::air, {.62f,.82f,.83f}, 0, 0},
    {"Glass pane", 8, 6, 0, 0, Tool::hand, Material::air, {.63f,.82f,.84f}, 0, 0},
    {"Wool", 8, 6, 0, 0, Tool::hand, Material::air, {.78f,.75f,.68f}, 0, 0},
    {"Bed", 8, 6, 0, 0, Tool::axe, Material::air, {.61f,.20f,.19f}, 0, 0},
    {"Tall grass", 8, 6, 0, 0, Tool::hand, Material::air, {.34f,.51f,.24f}, 0, 0},
    {"Sapling", 8, 6, 0, 0, Tool::hand, Material::air, {.28f,.49f,.24f}, 0, 0},
    {"Obsidian", 8, 32, 0, 0, Tool::pick, Material::air, {.19f,.14f,.26f}, 0, 0},
    {"Wall torch east", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.63f,.24f}, 1, 9},
    {"Wall torch west", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.63f,.24f}, 1, 9},
    {"Wall torch south", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.63f,.24f}, 1, 9},
    {"Wall torch north", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.63f,.24f}, 1, 9},
    {"Permanent wall torch east", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.78f,.40f}, 1.2, 13},
    {"Permanent wall torch west", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.78f,.40f}, 1.2, 13},
    {"Permanent wall torch south", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.78f,.40f}, 1.2, 13},
    {"Permanent wall torch north", 8, 6, 0, 0, Tool::hand, Material::air, {1.f,.78f,.40f}, 1.2, 13},
    {"Water source", 8, 6, 0, 0, Tool::hand, Material::air, {.19f,.35f,.59f}, 0, 0},
    {"Flowing water 10%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 20%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 30%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 40%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 50%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 60%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 70%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 80%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 90%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Flowing water 100%", 8, 6, 0, 0, Tool::hand, Material::air, {.20f,.42f,.63f}, 0, 0},
    {"Lava source", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.37f,.08f}, 0.8, 7},
    {"Flowing lava 10%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, 0.65, 6},
    {"Flowing lava 20%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, 0.65, 6},
    {"Flowing lava 30%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, 0.65, 6},
    {"Flowing lava 40%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 50%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 60%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 70%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 80%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 90%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Flowing lava 100%", 8, 6, 0, 38, Tool::hand, Material::air, {1.f,.31f,.06f}, .65, 6},
    {"Wet sand",17,5,0,0,Tool::shovel,Material::air,{.47f,.39f,.26f},0,0},
    {"Coal block",18,12,1,0,Tool::pick,Material::air,{.24f,.22f,.20f},0,0},
    {"Burning coal",18,12,1,17,Tool::pick,Material::air,{.78f,.39f,.14f},1,10},
    {"Fire",0,1,0,24,Tool::hand,Material::air,{1.f,.43f,.08f},.85f,9},
    {"Bed north foot",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed north head",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed south foot",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed south head",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed west foot",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed west head",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed east foot",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Bed east head",7,6,0,0,Tool::axe,Material::air,{.68f,.21f,.18f},0,0},
    {"Tilled dirt",12,4,0,0,Tool::shovel,Material::air,{.40f,.25f,.14f},0,0},
    {"Wet tilled dirt",12,4,0,0,Tool::shovel,Material::air,{.24f,.15f,.09f},0,0},
    {"Wheat seedlings",1,1,0,0,Tool::hand,Material::air,{.36f,.57f,.14f},0,0},
    {"Young wheat",1,1,0,0,Tool::hand,Material::air,{.57f,.67f,.19f},0,0},
    {"Ripe wheat",1,1,0,0,Tool::hand,Material::air,{.82f,.68f,.28f},0,0},
    {"TNT",9,4,0,0,Tool::hand,Material::air,{.71f,.19f,.14f},0,0},
    {"Snow",4,3,0,0,Tool::shovel,Material::air,{.81f,.90f,.96f},0,0},
    {"Ice",12,7,0,0,Tool::pick,Material::air,{.43f,.68f,.82f},0,0},
    {"Sorrow stone",27,13,1,0,Tool::pick,Material::air,{.32f,.20f,.23f},0,0},
    {"Sorrow dirt",14,5,0,0,Tool::shovel,Material::air,{.40f,.25f,.18f},0,0},
    {"Sorrow sand",16,5,0,0,Tool::shovel,Material::air,{.51f,.30f,.24f},0,0},
    {"Sorrow timber",10,8,1,0,Tool::axe,Material::air,{.37f,.16f,.23f},0,0},
    {"Sorrow leaves",2,3,0,0,Tool::axe,Material::air,{.31f,.13f,.36f},0,0},
    {"Crystal ore",24,18,2,0,Tool::pick,Material::air,{.60f,.38f,.91f},.07f,3},
    {"Uranium ore",28,20,3,0,Tool::pick,Material::air,{.42f,.67f,.29f},0,0},
    {"Energenium ore",30,24,4,0,Tool::pick,Material::air,{.31f,.76f,.89f},.09f,3},
    {"Sorrow portal",0,1,0,0,Tool::hand,Material::air,{.47f,.21f,.77f},.48f,6},
    {"Door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Open door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Door upper",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Open door",6,8,1,0,Tool::axe,Material::air,{.55f,.34f,.18f},0,0},
    {"Meltwater",8,6,0,0,Tool::hand,Material::air,{.19f,.35f,.59f},0,0},
    {"Sorrow portal",0,1,0,0,Tool::hand,Material::air,{.47f,.21f,.77f},.48f,6},
    {"Fence gate",8,6,0,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
    {"Fence gate",8,6,0,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
    {"Fence gate",8,6,0,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
    {"Fence gate",8,6,0,0,Tool::axe,Material::air,{.53f,.37f,.21f},0,0},
}};

constexpr const BlockDefinition& block(Material material) { return catalog[int(material)]; }

constexpr bool acrossDoor(Material m) { return m>=Material::doorAcross && m<=Material::doorAcrossUpperOpen; }
constexpr Material doorPart(bool across,bool upper,bool open) {
    if(across) return Material(int(Material::doorAcross)+2*int(upper)+int(open));
    return upper?(open?Material::doorUpperOpen:Material::doorUpper):(open?Material::doorOpen:Material::door);
}
constexpr bool isDoor(Material m) {
    return m == Material::door || m == Material::doorOpen ||
           m == Material::doorUpper || m == Material::doorUpperOpen || acrossDoor(m);
}
constexpr bool openDoor(Material m) { return m == Material::doorOpen || m == Material::doorUpperOpen || m==Material::doorAcrossOpen || m==Material::doorAcrossUpperOpen; }
constexpr bool upperDoor(Material m) { return m == Material::doorUpper || m == Material::doorUpperOpen || m==Material::doorAcrossUpper || m==Material::doorAcrossUpperOpen; }
constexpr bool bedPart(Material m) { return m==Material::bed || (m>=Material::bedNorth && m<=Material::bedEastEnd); }
constexpr bool pairedBed(Material m) { return m>=Material::bedNorth && m<=Material::bedEastEnd; }
constexpr bool bedHead(Material m) { return pairedBed(m) && (int(m)-int(Material::bedNorth))%2==1; }
constexpr bool stairs(Material m) { return m == Material::woodStairs || m == Material::stoneStairs; }
constexpr bool liquid(Material m) { return (m>=Material::waterSource && m<=Material::lava10) || m==Material::waterMelt75; }
constexpr bool sourceFluid(Material m) { return m==Material::waterSource || m==Material::lavaSource; }
constexpr bool lava(Material m) { return m>=Material::lavaSource && m<=Material::lava10; }
constexpr bool water(Material m) { return liquid(m)&&!lava(m); }
constexpr int fluidStrength(Material m) {
    return m==Material::waterMelt75 ? 8 : sourceFluid(m) ? 10 : int(m)-int(lava(m)?Material::lavaSource:Material::waterSource);
}
constexpr bool flammable(Material m) {
    return block(m).preferredTool==Tool::axe || m==Material::chest || m==Material::craftingTable ||
           m==Material::wool || m==Material::wildGrass || m==Material::sapling;
}
constexpr bool torch(Material m) {
    return m==Material::ember || m==Material::eternalTorch ||
           (m>=Material::wallTorchXPos && m<=Material::eternalWallZNeg);
}
constexpr bool permanentTorch(Material m) {
    return m==Material::eternalTorch || (m>=Material::eternalWallXPos && m<=Material::eternalWallZNeg);
}
constexpr bool wheatCrop(Material m) { return m>=Material::wheatSeedling && m<=Material::wheatRipe; }
constexpr bool farmSoil(Material m) { return m==Material::tilledSoil || m==Material::wetTilledSoil; }
constexpr bool plant(Material m) { return m==Material::wildGrass || m==Material::sapling || wheatCrop(m); }
constexpr bool gate(Material m) { return m>=Material::fenceGate && m<=Material::fenceGateAcrossOpen; }
constexpr bool gateOpen(Material m) { return m==Material::fenceGateOpen || m==Material::fenceGateAcrossOpen; }
constexpr bool portalBlock(Material m) { return m==Material::sorrowPortal || m==Material::sorrowPortalFloor; }
constexpr bool solid(Material m) {
    return m != Material::air && !openDoor(m) && !gateOpen(m) && m!=Material::ladder && !torch(m) && !plant(m) && !liquid(m) && m!=Material::fire && !portalBlock(m);
}
constexpr bool blocksLight(Material m) { return solid(m) && m!=Material::fence && !gate(m) && m!=Material::glass && m!=Material::ice && m!=Material::pane && m!=Material::hopper && m!=Material::leaves && !bedPart(m); }
constexpr bool shaped(Material m) { return torch(m) || plant(m) || liquid(m) || m==Material::fire || m==Material::pane ||
    m==Material::fence || gate(m) || bedPart(m) || m==Material::hopper || portalBlock(m); }

constexpr bool falls(Material material) {
    return material == Material::sand || material == Material::wetSand || material == Material::gravel;
}

struct BlockState {
    float health = 0;
    float stress = 0;
};

constexpr float miningDamage(Material target, Tool tool, Material held) {
    const auto& def = block(target);
    const bool faster = (tool != Tool::hand && tool == def.preferredTool) ||
                        (held != Material::air && held == def.effectiveBlock);
    const float damage = (faster ? 12.f : 6.f) - def.resistance;
    return damage > 0 ? damage : 0;
}
}
