#include "crafting.hpp"

namespace darkcraft {
namespace {
using Pattern = std::array<std::string_view, 3>;

bool match(const std::array<Stack, 9>& grid, int side, Pattern rows, Item material, Item secondary = Item::stick) {
    int left = side, top = side, right = -1, bottom = -1;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            if (grid[y * side + x].count) {
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
            }
    const int w = int(rows[0].size()), h = rows[2].empty() ? (rows[1].empty() ? 1 : 2) : 3;
    if (right - left + 1 != w || bottom - top + 1 != h) return false;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const auto slot = grid[(top + y) * side + left + x];
            const char token = rows[y][x];
            const Item required = token == 'A' ? material : token == 's' ? secondary : Item::empty;
            if (slot.item != required) return false;
        }
    return true;
}

struct Recipe {
    Pattern pattern;
    Item ingredient;
    Stack output;
};
}

Stack recipe(const std::array<Stack, 9>& grid, int side) {
    constexpr Item wood = Item(Material::planks), cobble = Item(Material::cobblestone);
    constexpr std::array<Recipe, 18> recipes{{
        {{"A"}, Item(Material::timber), {Material::planks, 4}},
        {{"A","A"}, wood, {Item::stick, 4}},
        {{"AA","AA"}, wood, {Material::craftingTable, 1}},
        {{"A","s"}, Item::coal, {Material::ember, 4}},
        {{"A","s"}, Item::charcoal, {Material::ember, 4}},
        {{"AA","AA"}, cobble, {Material::stoneBrick, 4}},
        {{"AAA","A A","AAA"}, wood, {Material::chest, 1}},
        {{"AAA","A A","AAA"}, cobble, {Material::furnace, 1}},
        {{"AA","AA","AA"}, wood, {Material::door, 3}},
        {{"A A","AAA","A A"}, Item::stick, {Material::ladder, 3}},
        {{"A  ","AA ","AAA"}, wood, {Material::woodStairs, 4}},
        {{"  A"," AA","AAA"}, wood, {Material::woodStairs, 4}},
        {{"A  ","AA ","AAA"}, cobble, {Material::stoneStairs, 4}},
        {{"  A"," AA","AAA"}, cobble, {Material::stoneStairs, 4}},
        {{"A  ","AA ","AAA"}, Item(Material::stoneBrick), {Material::stoneStairs, 4}},
        {{"  A"," AA","AAA"}, Item(Material::stoneBrick), {Material::stoneStairs, 4}},
        {{"A  ","AA ","AAA"}, Item(Material::stone), {Material::stoneStairs, 4}},
        {{"  A"," AA","AAA"}, Item(Material::stone), {Material::stoneStairs, 4}}
    }};
    if (side != 2 && side != 3) return {};
    for (const auto& rule : recipes)
        if (match(grid, side, rule.pattern, rule.ingredient)) return rule.output;
    constexpr Pattern shapes[]{
        {"AAA"," s "," s "}, {"AA","As"," s"}, {"AA","sA","s "},
        {"A","s","s"}, {"AA"," s"," s"}, {"AA","s ","s "}, {"A","A","s"}
    };
    constexpr Item wooden[]{Item::woodPick, Item::woodAxe, Item::woodAxe, Item::woodShovel,
                            Item::woodHoe, Item::woodHoe, Item::woodSword};
    constexpr Item stone[]{Item::pick, Item::stoneAxe, Item::stoneAxe, Item::stoneShovel,
                           Item::stoneHoe, Item::stoneHoe, Item::stoneSword};
    for (int i = 0; i < 7; ++i) {
        if (match(grid, side, shapes[i], wood)) return {wooden[i], 1};
        if (match(grid, side, shapes[i], cobble)) return {stone[i], 1};
    }
    return {};
}

bool takeRecipe(std::array<Stack, 9>& grid, int side, Stack& cursor) {
    auto output = recipe(grid, side);
    if (!output.count || (cursor.count && cursor.item != output.item) ||
        output.count > stackLimit(output.item) - cursor.count) return false;
    transfer(output, cursor, stackLimit(output.item));
    for (int i = 0; i < side * side; ++i)
        if (grid[i].count && --grid[i].count == 0) grid[i] = {};
    return true;
}

int fuelUses(Item item) {
    if (item == Item::coal || item == Item::charcoal) return 8;
    if (item == Item::stick || item == Item(Material::timber) || item == Item(Material::leaves) ||
        item == Item(Material::planks)) return 1;
    return 0;
}
Stack smelt(Item item) {
    if (item == Item(Material::timber)) return {Item::charcoal, 1};
    if (item == Item(Material::cobblestone)) return {Material::stone, 1};
    return {};
}
bool FurnaceState::tick(float seconds) {
    constexpr float cookTime = 4.f, epsilon = .0001f;
    auto& [input, fuel, output] = slots;
    bool cooking = false;
    while (seconds > epsilon) {
        auto result = smelt(input.item);
        const bool ready = result.count && (!output.count || output.item == result.item) &&
                           output.count < stackLimit(result.item);
        if (!ready) {
            burn = std::max(0.f, burn - seconds);
            progress = 0;
            return false;
        }
        if (burn <= epsilon) {
            const int uses = fuelUses(fuel.item);
            if (!uses || !fuel.count) return false;
            if (--fuel.count == 0) fuel = {};
            burn = uses * cookTime;
        }
        const float work = std::min({seconds,burn,cookTime-progress});
        burn = std::max(0.f, burn-work);
        progress += work;
        seconds -= work;
        cooking = true;
        if (cookTime-progress <= epsilon) {
            transfer(result,output,stackLimit(result.item));
            if (--input.count == 0) input = {};
            progress = 0;
        }
    }
    return cooking && input.count != 0;
}
}
