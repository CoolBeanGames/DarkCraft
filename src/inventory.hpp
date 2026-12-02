#pragma once

#include "blocks.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>
#include <vector>
#include <string>

namespace darkcraft {
enum class Item : unsigned {
    empty = 0, pick = 128, helmet, armor, legs, boots, gloves, coal, charcoal, stick,
    woodPick = 144, woodAxe, woodShovel, woodHoe, woodSword,
    stoneAxe, stoneShovel, stoneHoe, stoneSword,
    rawCopper=160,rawIron,rawGold,rawSapphire,rawDiamond,
    copperIngot,ironIngot,goldIngot,sapphire,diamond,
    seeds,sheepMeat,cowMeat,leather,rope,bow,arrow,bucket,waterBucket,lavaBucket,bone,rawChicken,egg,gunpowder,brineStone,boneMeal,wheat,
    flint=187, lighter, crystal, uranium, uraniumIngot,
    metalTools=192, rawEnergenium=217, activatedEnergenium, enrichedEnergenium, energeniumIngot, crystalSword, shears, milkBucket, metalArmor=224, leatherArmor=250
};
static_assert(unsigned(Material::count) <= unsigned(Item::pick));
constexpr Material materialOf(Item item) {
    return unsigned(item) < unsigned(Material::count) ? Material(item) : Material::air;
}
constexpr bool metalTool(Item item) { return unsigned(item)>=192 && unsigned(item)<217; }
constexpr bool craftedArmor(Item item) { return (unsigned(item)>=224 && unsigned(item)<249) ||
                                                   (unsigned(item)>=250 && unsigned(item)<255); }
constexpr bool validItem(Item item) {
    return materialOf(item) != Material::air || (item >= Item::pick && item <= Item::stick) || (item >= Item::woodPick && item <= Item::stoneSword) || (item>=Item::rawCopper && item<=Item::wheat) ||
           (item>=Item::flint && item<=Item::uraniumIngot) || (item>=Item::rawEnergenium && item<=Item::milkBucket) ||
           metalTool(item) || craftedArmor(item);
}
constexpr std::string_view itemName(Item item) {
    constexpr std::string_view names[]{
        "Raw copper","Raw iron","Raw gold","Rough sapphire","Rough diamond","Copper ingot","Iron ingot",
        "Gold ingot","Sapphire","Diamond","Seeds","Mutton","Beef","Leather","Rope","Bow","Arrow",
        "Bucket","Water bucket","Lava bucket","Bone","Raw chicken","Egg","Gunpowder","Brine stone","Bone meal","Wheat"
    };
    constexpr std::string_view tools[5][5]{
        {"Copper pick","Copper axe","Copper shovel","Copper hoe","Copper sword"},
        {"Iron pick","Iron axe","Iron shovel","Iron hoe","Iron sword"},
        {"Gold pick","Gold axe","Gold shovel","Gold hoe","Gold sword"},
        {"Sapphire pick","Sapphire axe","Sapphire shovel","Sapphire hoe","Sapphire sword"},
        {"Diamond pick","Diamond axe","Diamond shovel","Diamond hoe","Diamond sword"}};
    constexpr std::string_view armor[6][5]{
        {"Copper helmet","Copper armor","Copper legs","Copper boots","Copper gloves"},
        {"Iron helmet","Iron armor","Iron legs","Iron boots","Iron gloves"},
        {"Gold helmet","Gold armor","Gold legs","Gold boots","Gold gloves"},
        {"Sapphire helmet","Sapphire armor","Sapphire legs","Sapphire boots","Sapphire gloves"},
        {"Diamond helmet","Diamond armor","Diamond legs","Diamond boots","Diamond gloves"},
        {"Leather helmet","Leather armor","Leather legs","Leather boots","Leather gloves"}};
    if (item>=Item::rawCopper && item<=Item::wheat) return names[unsigned(item)-unsigned(Item::rawCopper)];
    if (metalTool(item)) return tools[(unsigned(item)-192)/5][(unsigned(item)-192)%5];
    if (craftedArmor(item)) return unsigned(item)>=250 ? armor[5][unsigned(item)-250] :
        armor[(unsigned(item)-224)/5][(unsigned(item)-224)%5];
    switch (item) {
    case Item::flint: return "Flint";
    case Item::lighter: return "Lighter";
    case Item::shears: return "Shears";
    case Item::milkBucket: return "Milk bucket";
    case Item::crystal: return "Crystal";
    case Item::uranium: return "Raw uranium";
    case Item::uraniumIngot: return "Uranium ingot";
    case Item::rawEnergenium: return "Energenium";
    case Item::activatedEnergenium: return "Activated energenium";
    case Item::enrichedEnergenium: return "Enriched energenium";
    case Item::energeniumIngot: return "Energenium ingot";
    case Item::crystalSword: return "Crystal sword";
    case Item::charcoal: return "Charcoal";
    case Item::stick: return "Stick";
    case Item::woodPick: return "Wood pick";
    case Item::woodAxe: return "Wood axe";
    case Item::woodShovel: return "Wood shovel";
    case Item::woodHoe: return "Wood hoe";
    case Item::woodSword: return "Wood sword";
    case Item::stoneAxe: return "Stone axe";
    case Item::stoneShovel: return "Stone shovel";
    case Item::stoneHoe: return "Stone hoe";
    case Item::stoneSword: return "Stone sword";
    case Item::coal: return "Coal";
    case Item::pick: return "Stone pick";
    case Item::helmet: return "Helmet";
    case Item::armor: return "Armor";
    case Item::legs: return "Legs";
    case Item::boots: return "Boots";
    case Item::gloves: return "Gloves";
    default: return item == Item::empty ? "Empty" : block(materialOf(item)).name;
    }
}
constexpr Item miningYield(Material material) {
    if (gate(material)) return Item(Material::fenceGate);
    if (acrossDoor(material)) return Item(Material::door);
    if (bedPart(material)) return Item(Material::bed);
    if (material==Material::fire) return Item(Material::air);
    if (torch(material)) return Item(permanentTorch(material) ? Material::eternalTorch : Material::ember);
    if (material>=Material::copperOre && material<=Material::diamondOre)
        return Item(unsigned(Item::rawCopper)+unsigned(material)-unsigned(Material::copperOre));
    switch (material) {
    case Material::crystalOre: return Item::crystal;
    case Material::uraniumOre: return Item::uranium;
    case Material::energeniumOre: return Item::rawEnergenium;
    case Material::sorrowPortal: case Material::sorrowPortalFloor: return Item::empty;
    case Material::burningCoal: return Item(Material::coalBlock);
    case Material::wildGrass: return Item::seeds;
    case Material::stone: return Item(Material::cobblestone);
    case Material::grass: return Item(Material::soil);
    case Material::furnaceLit: return Item(Material::furnace);
    case Material::doorOpen: case Material::doorUpper: case Material::doorUpperOpen: return Item(Material::door);
    case Material::coalOre: return Item::coal;
    default: return Item(material);
    }
}
constexpr Tool itemTool(Item item) {
    constexpr Tool kinds[]{Tool::pick,Tool::axe,Tool::shovel,Tool::hoe,Tool::sword};
    if (metalTool(item)) return kinds[(unsigned(item)-192)%5];
    switch (item) {
    case Item::pick: case Item::woodPick: return Tool::pick;
    case Item::woodAxe: case Item::stoneAxe: return Tool::axe;
    case Item::woodShovel: case Item::stoneShovel: return Tool::shovel;
    case Item::woodHoe: case Item::stoneHoe: return Tool::hoe;
    case Item::woodSword: case Item::stoneSword: case Item::crystalSword: return Tool::sword;
    default: return Tool::hand;
    }
}
constexpr int toolTier(Item item) {
    if(item==Item::crystalSword) return 6;
    if (metalTool(item)) return 3 + int((unsigned(item)-192)/5);
    if (item == Item::pick || (item >= Item::stoneAxe && item <= Item::stoneSword)) return 2;
    return itemTool(item) != Tool::hand ? 1 : 0;
}

struct Stack {
    Item item = Item::empty;
    unsigned count = 0;
    unsigned wear = 0;
    constexpr Stack() = default;
    constexpr Stack(Item id, unsigned quantity, unsigned used = 0) : item(id), count(quantity), wear(used) {}
    constexpr Stack(Material id, unsigned quantity) : Stack(Item(id), quantity) {}
    constexpr Material material() const { return materialOf(item); }
    constexpr bool operator==(const Stack&) const = default;
};
constexpr unsigned stackLimit(Item item) {
    if((item>=Item::flint && item<=Item::uraniumIngot && item!=Item::lighter) ||
       (item>=Item::rawEnergenium && item<=Item::energeniumIngot)) return 64;
    if(item==Item::lighter || item==Item::crystalSword) return 1;
    return materialOf(item) == Material::air && !(item >= Item::coal && item <= Item::stick)
        && !(item>=Item::rawCopper && item<=Item::rope) && item!=Item::arrow && !(item>=Item::bone&&item<=Item::wheat) ? 1u : 64u;
}
constexpr unsigned durability(Item item) {
    if(item==Item::lighter) return 64;
    if(item==Item::shears) return 238;
    return itemTool(item)==Tool::hand ? 0u : toolTier(item)==1 ? 60u : toolTier(item)==2 ? 132u : 240u+60u*toolTier(item);
}
constexpr bool validStack(Stack stack) {
    return stack.count ? validItem(stack.item) && stack.count <= stackLimit(stack.item) &&
                         (stack.wear==0 || stack.wear<durability(stack.item))
                       : stack.item == Item::empty;
}

inline void transfer(Stack& from, Stack& to, unsigned limit) {
    if (!from.count || (to.count && to.item != from.item) || to.count >= limit) return;
    const auto amount = std::min(from.count, limit - to.count);
    if (!to.count) to.wear = from.wear;
    to.item = from.item;
    to.count += amount;
    from.count -= amount;
    if (!from.count) from = {};
}

class Hotbar {
public:
    static constexpr int slots = 10;
    const auto& stacks() const { return stacks_; }
    const Stack& selectedStack() const { return stacks_[selected_]; }
    int selected() const { return selected_; }
    void restore(int index, Stack stack) { stacks_.at(index) = stack; }
    void select(int index) { selected_ = std::clamp(index, 0, slots - 1); }
    void cycle(int direction) { selected_ = (selected_ + direction % slots + slots) % slots; }
    bool add(Material material) {
        if (material == Material::air || material >= Material::count) return false;
        Stack stack{material, 1};
        collect(stack, true);
        collect(stack, false);
        return stack.count == 0;
    }
    bool damageTool() {
        auto& slot=stacks_[selected_];
        const auto limit=durability(slot.item);
        if (!limit || ++slot.wear<limit) return false;
        slot={};
        return true;
    }
    bool consume() {
        auto& slot = stacks_[selected_];
        if (!slot.count) return false;
        if (--slot.count == 0) slot = {};
        return true;
    }

private:
    friend class Inventory;
    void collect(Stack& stack, bool merge) {
        for (auto& slot : stacks_) {
            if (bool(slot.count) == merge) transfer(stack, slot, stackLimit(stack.item));
            if (!stack.count) break;
        }
    }
    std::array<Stack, slots> stacks_{};
    int selected_ = 0;
};

class Inventory {
public:
    static constexpr int columns = 10, rows = 3, storage = columns * rows;
    static constexpr int equipmentStart = Hotbar::slots + storage;
    static constexpr int equipment = 6, slots = equipmentStart + equipment;
    static constexpr std::array<const char*, equipment> equipmentLabels{"Offhand", "Helmet", "Armor", "Legs", "Boots", "Gloves"};

    Hotbar hotbar;
    Stack carried;
    bool infiniteCursor=false;

    const Stack& at(int index) const { return const_cast<Inventory*>(this)->slot(index); }
    static bool accepts(int index, Stack stack) {
        if (!validStack(stack)) return false;
        if (!stack.count || index <= equipmentStart) return true;
        const int part=index-equipmentStart-1;
        return index < slots && (stack.item == Item(unsigned(Item::helmet)+part) ||
            (craftedArmor(stack.item) && int(unsigned(stack.item)>=250 ? unsigned(stack.item)-250 :
                                             (unsigned(stack.item)-224)%5)==part));
    }
    bool restore(int index, Stack stack) {
        if (index < 0 || index >= slots || !accepts(index, stack)) return false;
        slot(index) = stack;
        return true;
    }
    void collect(Stack& stack) {
        for (bool merge : {true, false}) {
            hotbar.collect(stack, merge);
            for (auto& entry : storage_) {
                if (!stack.count) return;
                if (bool(entry.count) == merge) transfer(stack, entry, stackLimit(stack.item));
            }
        }
    }
    void quickCollect(Stack& source, bool intoHotbar, bool intoBag) {
        for (bool merge : {true,false}) {
            if (intoHotbar) hotbar.collect(source,merge);
            if (intoBag) for (auto& slot : storage_) {
                if (!source.count) return;
                if (bool(slot.count)==merge) transfer(source,slot,stackLimit(source.item));
            }
        }
    }
    void lift(int index, bool half) {
        if (carried.count) return;
        auto& source = slot(index);
        if (!source.count) return;
        const auto amount = half ? source.count / 2 + source.count % 2 : source.count;
        carried = {source.item, amount, source.wear};
        source.count -= amount;
        if (!source.count) source = {};
    }
    unsigned distributionRoom(int index) const {
        const auto target=at(index);
        return accepts(index,carried) && (!target.count || target.item==carried.item)
            ? stackLimit(carried.item)-target.count : 0;
    }
    void deposit(int index, bool one) {
        if (!carried.count || !accepts(index, carried)) return;
        auto& target = slot(index);
        if (!target.count || target.item == carried.item) {
            const auto limit = stackLimit(carried.item);
            if (one && target.count >= limit) return;
            transfer(carried, target, one ? target.count + 1 : limit);
        } else if (!one) std::swap(target, carried);
    }

private:
    Stack& slot(int index) {
        if (index < Hotbar::slots) return hotbar.stacks_.at(index);
        if (index < equipmentStart) return storage_.at(index - Hotbar::slots);
        return equipment_.at(index - equipmentStart);
    }
    std::array<Stack, storage> storage_{};
    std::array<Stack, equipment> equipment_{};
};

struct UiRect {
    int x, y, width, height;
    bool hit(int px, int py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};
struct SidePanel {
    const char* title = "";
    int columns = 0;
    std::vector<Stack> items;
    std::vector<bool> enabled;
    float progress = 0;
    bool catalog=false;
    int page=0, pages=0;
    std::string query;
};
struct InventoryLayout {
    UiRect panel, extraPanel{}, previousPage{}, nextPage{}, clearSearch{};
    std::array<UiRect, Inventory::slots + 80> slots{};
    int cell;
    InventoryLayout(int width, int height, int extra = 0, int columns = 0, bool creative = false) {
        if(creative) {
            cell=std::clamp(std::min((width-72)/10,(height-162)/6),18,58);
            panel={(width-10*cell-48)/2,(height-6*cell-146)/2,10*cell+48,6*cell+146};
            const int x=panel.x+24,y=panel.y+85;
            for(int i=0;i<extra;++i)
                slots[Inventory::slots+i]={x+i%10*cell,y+i/10*cell,cell-4,cell-4};
            for(int i=0;i<Hotbar::slots;++i)
                slots[i]={x+i*cell,y+5*cell+31,cell-4,cell-4};
            clearSearch={panel.x+panel.width-89,panel.y+43,65,25};
            previousPage={x,panel.y+panel.height-26,84,20};
            nextPage={panel.x+panel.width-108,panel.y+panel.height-26,84,20};
            return;
        }
        const int rows = columns ? (extra + columns - 1) / columns : 0;
        const int gridWidth = columns > 4 ? 10 + columns : 10;
        cell = std::clamp(std::min((width - (columns > 4 ? 100 : 32)) / gridWidth,
                                  (height - 168) / std::max(5, rows)), 18, 66);
        const int w = cell * 10 + 48, h = cell * 5 + 158;
        panel = {(width - w) / 2, (height - h) / 2, w, h};
        if (extra) {
            const int wExtra = columns * cell + 36;
            if (panel.x + panel.width + wExtra + 20 > width)
                panel.x = (width - panel.width - wExtra - 16) / 2;
            extraPanel = {panel.x + panel.width + 16, panel.y, wExtra, 92 + rows * cell};
            if (extraPanel.y + extraPanel.height > height - 8) extraPanel.y = (height - extraPanel.height) / 2;
            for (int i = 0; i < extra; ++i)
                slots[Inventory::slots + i] = {extraPanel.x + 18 + i % columns * cell,
                    extraPanel.y + 54 + i / columns * cell, cell - 4, cell - 4};
        }
        const int x = panel.x + 24, equipmentY = panel.y + 72;
        for (int i = 0; i < Inventory::equipment; ++i)
            slots[Inventory::equipmentStart + i] = {x + (2 * cell) + i * cell, equipmentY, cell - 4, cell - 4};
        const int storageY = equipmentY + cell + 26;
        for (int i = 0; i < Inventory::storage; ++i)
            slots[Hotbar::slots + i] = {x + i % 10 * cell, storageY + i / 10 * cell, cell - 4, cell - 4};
        for (int i = 0; i < Hotbar::slots; ++i)
            slots[i] = {x + i * cell, storageY + 3 * cell + 26, cell - 4, cell - 4};
    }
    bool contains(int x, int y) const { return panel.hit(x,y) || extraPanel.hit(x,y); }
    int at(int x, int y) const {
        for (int i = 0; i < int(slots.size()); ++i) if (slots[i].hit(x, y)) return i;
        return -1;
    }
};
}
