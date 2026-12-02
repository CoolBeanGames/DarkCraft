#pragma once

#include "stations.hpp"

namespace darkcraft {
struct ControllerRecipe {
    const char* name;
    int width,height;
    std::array<Item,9> ingredients;
};
inline constexpr auto wood=Item(Material::planks);
inline constexpr auto rock=Item(Material::cobblestone);
inline constexpr std::array<ControllerRecipe,9> controllerRecipes{{
    {"Planks",1,1,{Item(Material::timber)}},
    {"Sticks",1,2,{wood,wood}},
    {"Crafting table",2,2,{wood,wood,wood,wood}},
    {"Torches",1,2,{Item::coal,Item::stick}},
    {"Shears",2,2,{Item::ironIngot,Item::empty,Item::empty,Item::ironIngot}},
    {"Fence",3,2,{wood,Item::stick,wood,wood,Item::stick,wood}},
    {"Fence gate",3,2,{Item::stick,wood,Item::stick,Item::stick,wood,Item::stick}},
    {"Chest",3,3,{wood,wood,wood,wood,Item::empty,wood,wood,wood,wood}},
    {"Furnace",3,3,{rock,rock,rock,rock,Item::empty,rock,rock,rock,rock}}
}};
inline bool supportsRecipes(const StationMenu& menu) {
    return menu.kind==Material::air || menu.kind==Material::craftingTable;
}
inline bool fillControllerRecipe(Inventory& inventory,StationMenu& menu,const ControllerRecipe& preset) {
    if(!supportsRecipes(menu) || inventory.carried.count || preset.width>menu.side() || preset.height>menu.side() ||
       std::ranges::any_of(menu.grid(),[](Stack stack){return stack.count!=0;})) return false;
    Inventory staged=inventory;
    std::array<Stack,9> grid{};
    for(int y=0;y<preset.height;++y) for(int x=0;x<preset.width;++x) {
        const auto item=preset.ingredients[y*preset.width+x];
        if(item==Item::empty) continue;
        bool supplied=false;
        for(int i=0;i<Inventory::equipmentStart;++i) {
            auto stack=staged.at(i);
            if(!stack.count || stack.item!=item) continue;
            grid[y*menu.side()+x]={stack.item,1,stack.wear};
            if(--stack.count==0) stack={};
            staged.restore(i,stack);
            supplied=true;
            break;
        }
        if(!supplied) return false;
    }
    if(!recipe(grid,menu.side()).count) return false;
    inventory=std::move(staged);
    menu.grid()=grid;
    return true;
}
}
