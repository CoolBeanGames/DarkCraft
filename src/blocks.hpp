#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace darkcraft {
enum class Material : std::uint8_t {
    air, slate, limestone, ironstone, timber, books, growth, ember,
    soil, grass, sand, leaves, stone, cobblestone, gravel, coalOre, planks, craftingTable, chest, furnace, furnaceLit,
    door, doorOpen, ladder, woodStairs, stoneStairs, stoneBrick, doorUpper, doorUpperOpen, count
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
}};

constexpr const BlockDefinition& block(Material material) { return catalog[int(material)]; }

constexpr bool isDoor(Material m) {
    return m == Material::door || m == Material::doorOpen ||
           m == Material::doorUpper || m == Material::doorUpperOpen;
}
constexpr bool openDoor(Material m) { return m == Material::doorOpen || m == Material::doorUpperOpen; }
constexpr bool upperDoor(Material m) { return m == Material::doorUpper || m == Material::doorUpperOpen; }
constexpr bool stairs(Material m) { return m == Material::woodStairs || m == Material::stoneStairs; }
constexpr bool solid(Material m) { return m != Material::air && !openDoor(m) && m != Material::ladder; }

constexpr bool falls(Material material) {
    return material == Material::sand || material == Material::gravel;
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
