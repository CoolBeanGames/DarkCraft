#include "stations.hpp"
#include "creative.hpp"

namespace darkcraft {
namespace {
bool moveOne(Stack& source,Stack& target) {
    if (!source.count) return false;
    Stack one{source.item,1,source.wear};
    transfer(one,target,stackLimit(one.item));
    if (one.count) return false;
    if (--source.count==0) source={};
    return true;
}
bool storeOne(Stack& source,StationState& destination,int limit) {
    for (bool merge:{true,false})
        for(int i=0;i<limit;++i) if(bool(destination.chest[i].count)==merge &&
            moveOne(source,destination.chest[i])) return true;
    return false;
}
}
void tickHoppers(const World& world,StationBook& book,DropField& drops) {
    std::vector<Cell> hoppers;
    for(const auto& [cell,entry]:book)
        if(entry.kind==Material::hopper && world.get(cell)==Material::hopper) hoppers.push_back(cell);
    for(const auto cell:hoppers) {
        auto& state=book.at(cell);
        const auto dir=state.direction;
        const Cell out{cell.x+dir.x,cell.y+dir.y,cell.z+dir.z};
        const auto target=world.get(out);
        if(target==Material::chest||target==Material::hopper||target==Material::furnace||target==Material::furnaceLit) {
            auto& destination=stationAt(book,out,target);
            for(int i=0;i<5;++i) {
                auto& item=state.chest[i];
                if(!item.count) continue;
                if(target==Material::chest||target==Material::hopper) {
                    if(storeOne(item,destination,target==Material::hopper?5:chestSize)) break;
                    if(target==Material::chest)
                        if(const auto other=chestPartner(world,out))
                            if(storeOne(item,stationAt(book,*other,Material::chest),chestSize)) break;
                } else if(dir.y==-1 && smelt(item.item).count) {
                    if(moveOne(item,destination.furnace.slots[0])) break;
                } else if(dir.y==0 && dir.z==-1 && fuelUses(item.item)) {
                    if(moveOne(item,destination.furnace.slots[1])) break;
                }
            }
        }
        const Cell above{cell.x,cell.y+1,cell.z};
        const auto sourceType=world.get(above);
        if(sourceType==Material::chest||sourceType==Material::hopper||sourceType==Material::furnace||sourceType==Material::furnaceLit) {
            auto& source=stationAt(book,above,sourceType);
            if(source.kind==Material::furnace) storeOne(source.furnace.slots[2],state,5);
            else {
                bool moved=false;
                for(int i=0;i<(source.kind==Material::hopper?5:chestSize);++i)
                    if(storeOne(source.chest[i],state,5)) {moved=true;break;}
                if(!moved && source.kind==Material::chest)
                    if(const auto other=chestPartner(world,above))
                        for(auto& slot:stationAt(book,*other,Material::chest).chest)
                            if(storeOne(slot,state,5)) break;
            }
        } else drops.collectAt(above,state.chest,5);
    }
}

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
    if (menu.kind==Material::hopper) return stationAt(stations,menu.block,menu.kind).chest[extra];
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
void StationInventory::quickMove(int index) {
    if (index >= Inventory::slots) {
        const int extra = index - Inventory::slots;
        if (!available(extra)) return;
        if (crafting() && isOutput(extra)) {
            const auto unit=recipe(menu.grid(),menu.side());
            if(!unit.count) return;
            auto grid=menu.grid();
            auto candidate=player;
            for(unsigned count=0;count+unit.count<=stackLimit(unit.item);count+=unit.count) {
                if(recipe(grid,menu.side())!=unit) break;
                auto next=candidate;
                auto result=unit;
                next.quickCollect(result,true,true);
                if(result.count) break;
                Stack spent;
                if(!takeRecipe(grid,menu.side(),spent)) break;
                candidate=std::move(next);
                player=candidate;
                menu.grid()=grid;
            }
        } else {
            auto& source=extraSlot(extra);
            auto remainder=source;
            auto candidate=player;
            candidate.quickCollect(remainder,true,true);
            if(!remainder.count) {
                source={};
                player=std::move(candidate);
            }
        }
        return;
    }

    auto source = player.at(index);
    if (!source.count) return;
    if(creative && index<Hotbar::slots) {
        int target=-1;
        if(menu.kind==Material::furnace) target=fuelUses(source.item)?1:0;
        if(menu.kind==Material::chest || menu.kind==Material::hopper)
            for(bool merge:{true,false}) {
                for(int i=0;i<menu.count();++i) {
                    const auto slot=at(i);
                    if((merge && slot.count && slot.item==source.item && slot.count<stackLimit(source.item)) ||
                       (!merge && !slot.count)) {target=i;break;}
                }
                if(target>=0) break;
            }
        if(target>=0) {
            lift(index,false);
            deposit(Inventory::slots+target,false);
            cancelTemplate();
        }
        return;
    }
    if (menu.kind == Material::chest || menu.kind == Material::hopper) {
        std::array<Stack,2*chestSize> destination{};
        for(int j=0;j<menu.count();++j) destination[j]=extraSlot(j);
        for (bool merge : {true,false})
            for (int j=0;j<menu.count() && source.count;++j)
                if (bool(destination[j].count)==merge)
                    transfer(source,destination[j],stackLimit(source.item));
        if(source.count) return;
        for(int j=0;j<menu.count();++j) extraSlot(j)=destination[j];
    } else if (menu.kind == Material::furnace) {
        const int target = fuelUses(source.item) ? 1 : 0;
        if (target == 0 && !smelt(source.item).count) return;
        auto& slot=extraSlot(target);
        auto candidate=slot;
        transfer(source,candidate,stackLimit(source.item));
        if(source.count) return;
        slot=candidate;
    } else {
        auto candidate=player;
        if(index<Inventory::equipmentStart)
            candidate.quickCollect(source,index >= Hotbar::slots,index < Hotbar::slots);
        else candidate.quickCollect(source,true,true);
        if(source.count) return;
        player=std::move(candidate);
    }
    player.restore(index,{});
}

void StationInventory::lift(int index, bool half) {
    if (index < Inventory::slots) {
        if(creative && index<Hotbar::slots && !carried.count && player.at(index).count) {
            carried=creativeStack(player.at(index).item);
            player.infiniteCursor=true;
            return;
        }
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
bool StationInventory::cancelTemplate() {
    if(!player.infiniteCursor) return false;
    carried={};
    player.infiniteCursor=false;
    return true;
}
unsigned StationInventory::distributionRoom(int index) {
    if(player.infiniteCursor) return 0;
    if(index<Inventory::slots) return player.distributionRoom(index);
    const int extra=index-Inventory::slots;
    if(!available(extra) || isOutput(extra)) return 0;
    if(menu.kind==Material::furnace && ((extra==0 && !smelt(carried.item).count) ||
        (extra==1 && !fuelUses(carried.item)))) return 0;
    const auto& target=extraSlot(extra);
    return (!target.count || target.item==carried.item)?stackLimit(carried.item)-target.count:0;
}
void StationInventory::deposit(int index, bool one) {
    if(creative && player.infiniteCursor) {
        if(index<Inventory::slots) {
            if(player.restore(index,creativeStack(carried.item))) cancelTemplate();
            return;
        }
        const int extra=index-Inventory::slots;
        if(!available(extra) || isOutput(extra)) return;
        const auto& target=extraSlot(extra);
        if(target.count && target.item!=carried.item) return;
        const auto templateStack=carried;
        player.infiniteCursor=false;
        deposit(index,false);
        carried=templateStack;
        player.infiniteCursor=true;
        return;
    }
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
