#pragma once

#include "crafting.hpp"
#include "world.hpp"
#include "drops.hpp"

namespace darkcraft {
constexpr int chestSize = Inventory::storage + Hotbar::slots;
struct StationState {
    Material kind = Material::chest;
    std::array<Stack, chestSize> chest{};
    FurnaceState furnace;
    Cell direction{0,-1,0};
};
using StationBook = std::unordered_map<Cell, StationState, CellHash>;

inline StationState& stationAt(StationBook& stations, Cell cell, Material kind) {
    if (kind == Material::furnaceLit) kind = Material::furnace;
    return stations.try_emplace(cell, StationState{kind}).first->second;
}
void tickHoppers(const World& world,StationBook& book,DropField& drops);
std::optional<Cell> chestPartner(const World& world, Cell chest);

struct StationMenu {
    Material kind = Material::air;
    Cell block{};
    std::optional<Cell> paired;
    std::array<Stack, 9> personal{}, table{};
    int side() const { return kind == Material::craftingTable ? 3 : 2; }
    int columns() const { return kind == Material::hopper ? 5 : kind == Material::chest ? 10 : kind == Material::furnace ? 3 : side() + 1; }
    int count() const {
        if (kind == Material::hopper) return 5;
        if (kind == Material::chest) return chestSize * (paired ? 2 : 1);
        if (kind == Material::furnace) return 3;
        return (side() - 1) * columns() + side() + 1;
    }
    auto& grid() { return side() == 2 ? personal : table; }
    const char* title() const {
        if (kind == Material::hopper) return "HOPPER";
        if (kind == Material::chest) return paired ? "LARGE CHEST" : "CHEST";
        if (kind == Material::furnace) return "FURNACE";
        return side() == 2 ? "CRAFTING   2 X 2" : "CRAFTING TABLE   3 X 3";
    }
};

struct StationInventory {
    Inventory& player;
    StationMenu& menu;
    StationBook& stations;
    Stack& carried;
    bool creative;

    StationInventory(Inventory& inv, StationMenu& station, StationBook& book,bool creativeMode=false)
        : player(inv), menu(station), stations(book), carried(inv.carried),creative(creativeMode) {}
    bool isOutput(int extra) const;
    bool available(int extra) const;
    Stack at(int extra);
    void quickMove(int index);
    void lift(int index, bool half);
    void deposit(int index, bool one);
    bool cancelTemplate();
    unsigned distributionRoom(int index);

private:
    bool crafting() const { return menu.kind != Material::chest && menu.kind != Material::hopper && menu.kind != Material::furnace; }
    Stack& extraSlot(int extra);
};
}
