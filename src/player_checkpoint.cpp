#include "player.hpp"

#include <fstream>
#include <locale>
#include <stdexcept>

namespace darkcraft {
namespace {
Stack readStack(std::istream& in, int version,std::unordered_map<Item,std::uint64_t>* overflow=nullptr) {
    unsigned id = 0;
    std::uint64_t count = 0;
    if (!(in >> id >> count) || count > std::numeric_limits<unsigned>::max())
        throw std::runtime_error("Invalid item record.");
    unsigned wear=0;
    if (version>=4 && !(in >> wear)) throw std::runtime_error("Invalid tool wear.");
    Stack stack{Item(id),unsigned(count),wear};
    const auto limit=stackLimit(stack.item);
    if(version<5 && overflow && stack.count>limit && limit>1 && validItem(stack.item)) {
        (*overflow)[stack.item]+=stack.count-limit;
        stack.count=limit;
    }
    if (!validStack(stack)) throw std::runtime_error("Invalid item stack.");
    return stack;
}

}

bool loadPlayerCheckpoint(const std::filesystem::path& root,Player& player,bool& flashlightEnabled) {
    const auto path = root / "player.txt";
    if (!std::filesystem::exists(path)) return false;
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    int version = 0, selected = 0, flashlight = 0;
    Player saved;
    if (!(in >> version >> saved.feet.x >> saved.feet.y >> saved.feet.z >>
          saved.yaw >> saved.pitch >> saved.health >> selected >> flashlight) || (version < 1 || version > 6) ||
        !std::isfinite(saved.feet.x) || !std::isfinite(saved.feet.y) || !std::isfinite(saved.feet.z) ||
        !std::isfinite(saved.yaw) || !std::isfinite(saved.pitch) || !std::isfinite(saved.health) ||
        std::abs(saved.feet.x) >= Overworld::horizontalLimit || std::abs(saved.feet.z) >= Overworld::horizontalLimit ||
        saved.feet.y < minY || saved.feet.y >= maxY || std::abs(saved.pitch) > 89 ||
        saved.health < 0 || saved.health > 100 || selected < 0 || selected >= Hotbar::slots ||
        (flashlight != 0 && flashlight != 1))
        throw std::runtime_error("Invalid player save.");
    const int slots = version == 1 ? Hotbar::slots : Inventory::slots;
    for (int i = 0; i < slots; ++i) {
        if (!saved.inventory.restore(i, readStack(in, version,&saved.overflow))) throw std::runtime_error("Invalid equipment slot.");
    }
    if (version >= 2) {
        saved.inventory.carried = readStack(in, version,&saved.overflow);
        std::size_t count = 0;
        if (!(in >> count) || count > DropField::limit) throw std::runtime_error("Invalid pickup count.");
        for (std::size_t i = 0; i < count; ++i) {
            const auto stack = readStack(in, version,&saved.overflow);
            Vec3 position{};
            int armed = 0;
            if (!(in >> position.x >> position.y >> position.z >> armed) ||
                !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
                std::abs(position.x) >= Overworld::horizontalLimit || std::abs(position.z) >= Overworld::horizontalLimit ||
                position.y < minY || position.y >= maxY || (armed != 0 && armed != 1) ||
                (stack.material()!=Material::fire && !saved.drops.spawn(stack, position, armed == 0)))
                throw std::runtime_error("Invalid world pickup.");
        }
    }
    if (version >= 3) {
        for (auto& stack : saved.station.personal) stack = readStack(in, version,&saved.overflow);
        for (auto& stack : saved.station.table) stack = readStack(in, version,&saved.overflow);
        unsigned count = 0;
        if (!(in >> count) || count > 100000) throw std::runtime_error("Invalid station count.");
        for (unsigned i = 0; i < count; ++i) {
            Cell cell{};
            int material = 0;
            if (!(in >> cell.x >> cell.y >> cell.z >> material) ||
                (material != int(Material::chest) && material != int(Material::furnace) && material!=int(Material::hopper)) ||
                cell.y < minY || cell.y >= maxY || !saved.stations.try_emplace(cell, StationState{Material(material)}).second)
                throw std::runtime_error("Invalid station position.");
            auto& entry = saved.stations.at(cell);
            if (entry.kind==Material::hopper) {
                auto& d=entry.direction;
                if (!(in>>d.x>>d.y>>d.z) || std::abs(d.x)+std::abs(d.y)+std::abs(d.z)>1 )
                    throw std::runtime_error("Invalid hopper direction.");
            }
            if (entry.kind != Material::furnace) {
                for (auto& stack : entry.chest) stack = readStack(in, version,&saved.overflow);
            } else {
                if (!(in >> entry.furnace.progress >> entry.furnace.burn) ||
                    !std::isfinite(entry.furnace.progress) || !std::isfinite(entry.furnace.burn) ||
                    entry.furnace.progress < 0 || entry.furnace.progress >= 4 ||
                    entry.furnace.burn < 0 || entry.furnace.burn > 32)
                    throw std::runtime_error("Invalid furnace time.");
                for (auto& stack : entry.furnace.slots) stack = readStack(in, version,&saved.overflow);
            }
        }
    }
    if (version>=4) {
        int hasBed=0;
        if (!(in >> hasBed) || (hasBed!=0 && hasBed!=1)) throw std::runtime_error("Invalid respawn data.");
        if (hasBed) {
            Vec3 bed{};
            if (!(in>>bed.x>>bed.y>>bed.z) || !std::isfinite(bed.x) || !std::isfinite(bed.y) || !std::isfinite(bed.z) ||
                std::abs(bed.x)>=Overworld::horizontalLimit || std::abs(bed.z)>=Overworld::horizontalLimit ||
                bed.y<minY || bed.y>maxY) throw std::runtime_error("Invalid bed location.");
            saved.bedSpawn=bed;
        }
    }
    if(version>=5) {
        unsigned types=0;
        if(!(in>>types) || types>255) throw std::runtime_error("Invalid recovered inventory.");
        for(unsigned i=0;i<types;++i) {
            unsigned id=0;
            std::uint64_t amount=0;
            if(!(in>>id>>amount) || id>255 || !validItem(Item(id)) || !amount ||
                !saved.overflow.emplace(Item(id),amount).second)
                throw std::runtime_error("Invalid recovered stack.");
        }
    }
    if(version>=6) {
        unsigned count=0;
        if(!(in>>count) || count>Livestock::capacity) throw std::runtime_error("Invalid livestock count.");
        std::array<bool,Livestock::capacity> seen{};
        for(unsigned n=0;n<count;++n) {
            unsigned index=0;
            Animal animal;
            Vec3 position;
            if(!(in>>index>>animal.sheep>>animal.chicken>>position.x>>position.y>>position.z
                   >>animal.health>>animal.growth>>animal.love>>animal.cooldown>>animal.woolRegrow) ||
               index>=Livestock::capacity || seen[index] || !std::isfinite(position.x) || !std::isfinite(position.y) ||
               !std::isfinite(position.z) || std::abs(position.x)>=Overworld::horizontalLimit ||
               std::abs(position.z)>=Overworld::horizontalLimit || position.y<minY || position.y>=maxY ||
               !(animal.health>0 && animal.health<=10 && animal.growth>=0 && animal.growth<=300 &&
                 animal.love>=0 && animal.love<=45 && animal.cooldown>=0 && animal.cooldown<=60 &&
                 animal.woolRegrow>=0 && animal.woolRegrow<=60))
                throw std::runtime_error("Invalid saved livestock.");
            animal.feet=position;animal.managed=true;
            seen[index]=true;saved.livestock.animals[index]=animal;
        }
    }
    saved.inventory.hotbar.select(selected);
    player = std::move(saved);
    flashlightEnabled=flashlight!=0;
    return true;
}

void savePlayerCheckpoint(const std::filesystem::path& root,const Player& player,bool flashlightEnabled) {
    const auto temporary = root / "player.tmp";
    std::ofstream out(temporary);
    out.imbue(std::locale::classic());
    out.precision(17);
    out << 6 << ' ' << player.feet.x << ' ' << player.feet.y << ' ' << player.feet.z << ' '
        << player.yaw << ' ' << player.pitch << ' ' << player.health << ' ' << player.inventory.hotbar.selected()
        << ' ' << int(flashlightEnabled) << '\n';
    auto writeStack = [&](Stack stack) { out << unsigned(stack.item) << ' ' << stack.count << ' ' << stack.wear << '\n'; };
    for (int i=0;i<Inventory::slots;++i) {
        const auto stack=player.inventory.at(i);
        writeStack(player.creative && i<Hotbar::slots && stack.count ? creativeStack(stack.item) : stack);
    }
    writeStack(player.inventory.infiniteCursor ? Stack{} : player.inventory.carried);
    out << player.drops.entries().size() << '\n';
    for (const auto& drop : player.drops.entries()) {
        writeStack(drop.stack);
        out << drop.position.x << ' ' << drop.position.y << ' ' << drop.position.z << ' '
            << int(drop.pickupReady) << '\n';
    }
    for (const auto stack : player.station.personal) writeStack(stack);
    for (const auto stack : player.station.table) writeStack(stack);
    out << player.stations.size() << '\n';
    for (const auto& [cell, station] : player.stations) {
        out << cell.x << ' ' << cell.y << ' ' << cell.z << ' ' << int(station.kind) << '\n';
        if (station.kind==Material::hopper)
            out << station.direction.x << ' ' << station.direction.y << ' ' << station.direction.z << '\n';
        if (station.kind != Material::furnace) {
            for (const auto stack : station.chest) writeStack(stack);
        } else {
            out << station.furnace.progress << ' ' << station.furnace.burn << '\n';
            for (const auto stack : station.furnace.slots) writeStack(stack);
        }
    }
    out << int(player.bedSpawn.has_value());
    if (player.bedSpawn) out << ' ' << player.bedSpawn->x << ' ' << player.bedSpawn->y << ' ' << player.bedSpawn->z;
    out << '\n';
    out << player.overflow.size() << '\n';
    for(const auto& [item,amount]:player.overflow) out << unsigned(item) << ' ' << amount << '\n';
    out << std::ranges::count_if(player.livestock.animals,[](const Animal& a){return a.managed && a.feet.has_value();}) << '\n';
    for(std::size_t i=0;i<player.livestock.animals.size();++i) {
        const auto& a=player.livestock.animals[i];
        if(!a.managed || !a.feet) continue;
        out<<i<<' '<<a.sheep<<' '<<a.chicken<<' '<<a.feet->x<<' '<<a.feet->y<<' '<<a.feet->z<<' '
           <<a.health<<' '<<a.growth<<' '<<a.love<<' '<<a.cooldown<<' '<<a.woolRegrow<<'\n';
    }
    out.close();
    if (!out) throw std::runtime_error("Could not write the player save.");
    std::filesystem::rename(temporary, root / "player.txt");
}
}
