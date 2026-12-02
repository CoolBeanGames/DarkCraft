#pragma once

#include "inventory.hpp"
#include <cctype>
#include <string>

namespace darkcraft {
inline Stack creativeStack(Item item) {
    return {item,std::min(64u,stackLimit(item)),0};
}

inline const std::vector<Item>& creativeCatalog() {
    static const auto entries=[] {
        std::vector<Item> result;
        for(unsigned id=1;id<256;++id) {
            const auto item=Item(id);
            if(!validItem(item)) continue;
            const auto m=materialOf(item);
            if(portalBlock(m) || wheatCrop(m) || m==Material::fire || m==Material::burningCoal || m==Material::furnaceLit ||
               (gate(m) && m!=Material::fenceGate) || acrossDoor(m) || openDoor(m) || upperDoor(m) || pairedBed(m) ||
               (liquid(m) && !sourceFluid(m)) ||
               (m>=Material::wallTorchXPos && m<=Material::eternalWallZNeg)) continue;
            result.push_back(item);
        }
        return result;
    }();
    return entries;
}

inline constexpr int creativePageSize=50;
inline std::vector<Item> creativeMatches(std::string query) {
    auto lower=[](unsigned char c){return char(std::tolower(c));};
    std::ranges::transform(query,query.begin(),lower);
    std::vector<Item> matches;
    for(const auto item:creativeCatalog()) {
        std::string name(itemName(item));
        std::ranges::transform(name,name.begin(),lower);
        if(name.find(query)!=std::string::npos) matches.push_back(item);
    }
    return matches;
}
inline int creativePageCount(const std::vector<Item>& items) {
    return std::max(1,(int(items.size())+creativePageSize-1)/creativePageSize);
}

struct CreativeInventory {
    Inventory& player;
    Stack& carried;
    int page;
    const std::vector<Item>& items;
    CreativeInventory(Inventory& inventory,int page,const std::vector<Item>& items) : player(inventory),carried(inventory.carried),page(page),items(items) {}
    void lift(int index,bool) {
        const int entry=page*creativePageSize+index-Inventory::slots;
        if(index<Hotbar::slots) {
            if(player.at(index).count) carried=creativeStack(player.at(index).item);
        } else if(index>=Inventory::slots && entry>=0 && entry<int(items.size())) {
            carried=creativeStack(items[entry]);
        }
        player.infiniteCursor=carried.count!=0;
    }
    void deposit(int index,bool) {
        if(index>=0 && index<Hotbar::slots && carried.count)
            player.restore(index,creativeStack(carried.item));
        else if(index<Inventory::slots) return;
        cancelTemplate();
    }
    bool cancelTemplate() {
        if(!player.infiniteCursor) return false;
        carried={};
        player.infiniteCursor=false;
        return true;
    }
};
}
