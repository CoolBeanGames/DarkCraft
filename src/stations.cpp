#include "stations.hpp"

namespace darkcraft {
std::optional<Cell> chestPartner(const World& world, Cell chest) {
    auto first = [&](Cell c) -> std::optional<Cell> {
        for (const auto d : {Cell{-1,0,0}, Cell{0,0,-1}, Cell{0,0,1}, Cell{1,0,0}}) {
            const Cell candidate{c.x+d.x,c.y,c.z+d.z};
            if (world.get(candidate) == Material::chest) return candidate;
        }
        return std::nullopt;
    };
    const auto adjacent = first(chest);
    return adjacent && first(*adjacent) == chest ? adjacent : std::nullopt;
}
bool StationInventory::isOutput(int extra) const {
    return (menu.kind == Material::furnace && extra == 2) ||
           (crafting() && extra == menu.side());
}
bool StationInventory::available(int extra) const {
    return !crafting() || extra == menu.side() || extra % menu.columns() < menu.side();
}
Stack& StationInventory::extraSlot(int extra) {
    if (menu.kind == Material::chest) {
        const auto c = extra < chestSize ? menu.block : *menu.paired;
        return stationAt(stations, c, Material::chest).chest[extra % chestSize];
    }
    if (menu.kind == Material::furnace) return stationAt(stations, menu.block, Material::furnace).furnace.slots[extra];
    return menu.grid()[extra / menu.columns() * menu.side() + extra % menu.columns()];
}
Stack StationInventory::at(int extra) {
    if (!available(extra)) return {};
    if (crafting() && isOutput(extra)) return recipe(menu.grid(), menu.side());
    return extraSlot(extra);
}
void StationInventory::lift(int index, bool half) {
    if (index < Inventory::slots) {
        player.lift(index, half);
        return;
    }
    const int extra = index - Inventory::slots;
    if (!available(extra)) return;
    if (crafting() && isOutput(extra)) {
        takeRecipe(menu.grid(), menu.side(), carried);
        return;
    }
    if (carried.count) return;
    auto& slot = extraSlot(extra);
    if (!slot.count) return;
    const auto limit = half ? slot.count / 2 + slot.count % 2 : slot.count;
    transfer(slot, carried, limit);
    if (menu.kind == Material::furnace && extra == 0 && !slot.count)
        stationAt(stations,menu.block,menu.kind).furnace.progress = 0;
}
void StationInventory::deposit(int index, bool one) {
    if (index < Inventory::slots) {
        player.deposit(index, one);
        return;
    }
    const int extra = index - Inventory::slots;
    if (!available(extra) || !carried.count) return;
    if (isOutput(extra)) {
        if (crafting()) takeRecipe(menu.grid(), menu.side(), carried);
        return;
    }
    if (menu.kind == Material::furnace &&
        ((extra == 0 && !smelt(carried.item).count) || (extra == 1 && !fuelUses(carried.item)))) return;
    auto& slot = extraSlot(extra);
    const auto original = slot.item;
    const auto limit = stackLimit(carried.item);
    if (!slot.count || slot.item == carried.item) {
        if (!one || slot.count < limit) transfer(carried, slot, one ? slot.count + 1 : limit);
    } else if (!one) std::swap(slot, carried);
    if (menu.kind == Material::furnace && extra == 0 && slot.item != original)
        stationAt(stations,menu.block,menu.kind).furnace.progress = 0;
}
}
