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
    using enum Material;
    int flint=0, iron=0, occupied=0;
    for(int i=0;i<side*side;++i) if(grid[i].count) {
        ++occupied;
        flint+=grid[i].item==Item::flint;
        iron+=grid[i].item==Item::ironIngot;
    }
    if(occupied==2 && flint==1 && iron==1) return {Item::lighter,1};
    if(match(grid,side,{"A","A","s"},Item::crystal,Item::stick)) return {Item::crystalSword,1};
    if(match(grid,side,{"A"},Item::bone)) return {Item::boneMeal,3};
    if(match(grid,side,{"AAA","AAA","sss"},Item::gunpowder,Item(gravel))) return {tnt,1};
    if(match(grid,side,{"A "," A"},Item::ironIngot) || match(grid,side,{" A","A "},Item::ironIngot)) return {Item::shears,1};
    if(match(grid,side,{"sAs","sAs"},wood)) return {fenceGate,1};
    if (match(grid,side,{"AsA","AsA"},wood)) return {fence,3};
    if (match(grid,side,{"AAA","AAA"," s "},Item(ember),Item(ironBlock))) return {eternalTorch,1};
    if (match(grid,side,{"A A","AsA"," A "},Item::ironIngot,Item(chest))) return {hopper,1};
    if (match(grid,side,{"A A"," A "},Item::ironIngot)) return {Item::bucket,1};
    if (match(grid,side,{"AAA","sss"},Item(wool),wood)) return {bed,1};
    if (match(grid,side,{"AAA","AAA","AAA"},Item(glass))) return {pane,17};
    if (match(grid,side,{"AAA","AAA","AAA"},Item(leaves))) return {Item::rope,1};
    if (match(grid,side,{" As","A s"," As"},Item::stick,Item::rope) ||
        match(grid,side,{"sA ","s A","sA "},Item::stick,Item::rope)) return {Item::bow,1};
    for (const auto stoneTip : {Item(stone),Item(cobblestone)})
        if (match(grid,side,{"Ass"},stoneTip,Item::stick) || match(grid,side,{"ssA"},stoneTip,Item::stick))
            return {Item::arrow,4};
    if (match(grid,side,{"AAA","AAA","AAA"},Item::coal)) return {coalBlock,1};
    if (match(grid,side,{"A"},Item(coalBlock))) return {Item::coal,9};
    for (unsigned ore=0;ore<5;++ore) {
        const auto metal=Item(unsigned(Item::copperIngot)+ore);
        if (match(grid,side,{"AAA","AAA","AAA"},metal))
            return {Material(unsigned(copperBlock)+ore),1};
        if (match(grid,side,{"A"},Item(unsigned(copperBlock)+ore))) return {metal,9};
    }
    constexpr Pattern shapes[]{
        {"AAA"," s "," s "}, {"AA","As"," s"}, {"AA","sA","s "},
        {"A","s","s"}, {"AA"," s"," s"}, {"AA","s ","s "}, {"A","A","s"}
    };
    constexpr Item wooden[]{Item::woodPick, Item::woodAxe, Item::woodAxe, Item::woodShovel,
                            Item::woodHoe, Item::woodHoe, Item::woodSword};
    constexpr Item stoneTools[]{Item::pick, Item::stoneAxe, Item::stoneAxe, Item::stoneShovel,
                           Item::stoneHoe, Item::stoneHoe, Item::stoneSword};
    for (int i = 0; i < 7; ++i) {
        if (match(grid, side, shapes[i], wood)) return {wooden[i], 1};
        if (match(grid, side, shapes[i], cobble)) return {stoneTools[i], 1};
    }
    constexpr unsigned toolIndex[]{0,1,1,2,3,3,4};
    constexpr Pattern armor[]{ {"AAA","A A"}, {"A A","AAA","AAA"}, {"AAA","A A","A A"}, {"A A","A A"}, {"AA","AA"} };
    for (unsigned ore=0;ore<6;++ore) {
        const auto material=ore<5 ? Item(unsigned(Item::copperIngot)+ore) : Item::leather;
        if (ore<5) for (unsigned i=0;i<7;++i)
            if (match(grid,side,shapes[i],material)) return {Item(192+ore*5+toolIndex[i]),1};
        for (unsigned part=0;part<5;++part)
            if (match(grid,side,armor[part],material)) return {Item(ore<5?224+ore*5+part:250+part),1};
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
    if(item==Item::uranium) return {Item::uraniumIngot,1};
    if(item>=Item::rawEnergenium && item<=Item::enrichedEnergenium) return {Item(unsigned(item)+1),1};
    if (item>=Item::rawCopper && item<=Item::rawDiamond)
        return {Item(unsigned(Item::copperIngot)+unsigned(item)-unsigned(Item::rawCopper)),1};
    if (item==Item(Material::wetSand)) return {Material::sand,1};
    if (item==Item(Material::sand)) return {Material::glass,1};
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
