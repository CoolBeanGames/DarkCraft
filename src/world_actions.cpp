#include "world_actions.hpp"
#include "portals.hpp"

#include <cstdio>

namespace darkcraft {
namespace {
Sound hitSound(Material material) {
    if (material==Material::gravel) return Sound::gravel;
    if (block(material).preferredTool==Tool::axe) return Sound::wood;
    if (block(material).preferredTool==Tool::shovel) return Sound::dirt;
    return Sound::stone;
}
}

Stack plantLoot(Player& player,Material m,bool decay) {
    if(m==Material::gravel) { player.lootRoll=1664525u*player.lootRoll+1013904223u; if((player.lootRoll>>16)%10==0) return {Item::flint,1}; }
    if(wheatCrop(m)) return m==Material::wheatRipe?Stack{Item::wheat,1}:Stack{Item::seeds,1};
    if (m!=Material::leaves) return {miningYield(m),1};
    player.lootRoll=1664525u*player.lootRoll+1013904223u;
    const auto roll=(player.lootRoll>>12)%100;
    return roll<10 ? Stack{Material::sapling,1} : roll<20 ? Stack{Item::stick,1} : decay ? Stack{} : Stack{Material::leaves,1};
}

bool interactBlock(World& world,Player& player,Dimension dimension,const WorldActionHooks& hooks) {
    const auto wear=[&] { if(player.wearTool() && hooks.sound) hooks.sound(Sound::toolBreak); };
    const auto heldItem=player.inventory.hotbar.selectedStack().item;
    if(world.outdoors() && dimension==Dimension::overworld) {
        using Use=Livestock::Use;
        switch(player.livestock.use(world,player.eye(),player.direction(),placementReach,heldItem,player.drops)) {
        case Use::fed: if(!player.creative) player.inventory.hotbar.consume();return true;
        case Use::sheared: wear();return true;
        case Use::milked:
            if(player.creative) {
                auto milk=Stack{Item::milkBucket,1};
                player.inventory.collect(milk);
            } else player.inventory.hotbar.restore(player.inventory.hotbar.selected(),{Item::milkBucket,1});
            return true;
        case Use::unavailable: return true;
        case Use::none: break;
        }
    }
    const auto hit = world.trace(player.eye(), player.direction(), placementReach);
    if (!hit) return false;
    const auto cell = hit->block;
    const auto kind = world.get(cell);
    if(bedPart(kind)) {
        Vec3 respawn{cell.x+.5,cell.y+1.,cell.z+.5};
        player.bedSpawn=respawn;
        player.sleeping=!player.sleeping;
        if(player.sleeping && hooks.sleepStarted) hooks.sleepStarted();
        return true;
    }
    const auto held=player.inventory.hotbar.selectedStack().item;
    const int selected=player.inventory.hotbar.selected();
    const auto consume=[&] { if(!player.creative) player.inventory.hotbar.consume(); };
    const auto rebuild=[&] { if(hooks.changed) hooks.changed(); };
    if(held==Item::lighter) {
        if(ignitePortal(world,cell) || ignitePortal(world,hit->adjacent)) {wear();rebuild();return true;}
        if(kind!=Material::tnt && world.igniteFire(hit->adjacent)) {
            wear();rebuild();return true;
        }
    }
    if(kind==Material::tnt && (held==Item::lighter || torch(materialOf(held)))) {
        if(player.litTnt.size()<128 && std::ranges::none_of(player.litTnt,[&](const auto& entry){return entry.first==cell;}))
            {player.litTnt.emplace_back(cell,1.75f);if(held==Item::lighter) wear();}
        return true;
    }
    if(itemTool(held)==Tool::hoe && (kind==Material::soil || kind==Material::grass) &&
       (world.get({cell.x,cell.y+1,cell.z})==Material::air || world.get({cell.x,cell.y+1,cell.z})==Material::wildGrass)) {
        if(world.get({cell.x,cell.y+1,cell.z})==Material::wildGrass) world.set({cell.x,cell.y+1,cell.z},Material::air);
        world.set(cell,Material::tilledSoil);wear();rebuild();return true;
    }
    if(held==Item::seeds && (farmSoil(kind) || kind==Material::soil || kind==Material::grass) &&
       hit->adjacent==Cell{cell.x,cell.y+1,cell.z} && world.get(hit->adjacent)==Material::air) {
        if(world.set(hit->adjacent,Material::wheatSeedling)) {consume();rebuild();}
        return true;
    }
    if(held==Item::boneMeal && (kind==Material::sapling || (wheatCrop(kind)&&kind!=Material::wheatRipe))) {
        player.lootRoll=1664525u*player.lootRoll+1013904223u;
        if((player.lootRoll>>23)%2==0 && world.fertilize(cell,player.feet)) rebuild();
        consume();return true;
    }
    if (held==Item::bucket && (kind==Material::waterSource || kind==Material::lavaSource)) {
        if (world.set(cell,Material::air)) {
            if(!player.creative)
                player.inventory.hotbar.restore(selected,{lava(kind)?Item::lavaBucket:Item::waterBucket,1});
            if(hooks.changed) hooks.changed();
        }
        return true;
    }
    if (held==Item::waterBucket || held==Item::lavaBucket) {
        if(held==Item::waterBucket && water(kind) && hit->adjacent.y>cell.y) return true;
        if (world.get(hit->adjacent)==Material::air &&
            world.set(hit->adjacent,held==Item::waterBucket ? Material::waterSource : Material::lavaSource)) {
            if(!player.creative) player.inventory.hotbar.restore(selected,{Item::bucket,1});
            if(hooks.changed) hooks.changed();
        }
        return true;
    }
    if(gate(kind)) {
        const auto next=Material(int(Material::fenceGate)+((int(kind)-int(Material::fenceGate))^1));
        if(world.set(cell,next) && !gateOpen(next) && world.overlaps(player.feet)) world.set(cell,kind);
        rebuild();
        return true;
    }
    if (isDoor(kind)) {
        const bool opening = !openDoor(kind);
        const Cell bottom{cell.x,cell.y-int(upperDoor(kind)),cell.z};
        const Cell top{bottom.x,bottom.y+1,bottom.z};
        const auto oldLower = world.get(bottom), oldUpper = world.get(top);
        if (isDoor(oldLower) && !upperDoor(oldLower)) world.set(bottom,doorPart(acrossDoor(oldLower),false,opening));
        if (upperDoor(oldUpper)) world.set(top,doorPart(acrossDoor(oldUpper),true,opening));
        if (!opening && world.overlaps(player.feet)) {
            world.set(bottom,oldLower);
            world.set(top,oldUpper);
        }
        if(hooks.changed) hooks.changed();
        return true;
    }
    if (kind != Material::craftingTable && kind != Material::chest && kind!=Material::hopper &&
        kind != Material::furnace && kind != Material::furnaceLit) return false;
    player.station.kind = kind == Material::furnaceLit ? Material::furnace : kind;
    player.station.block = cell;
    player.station.paired = kind == Material::chest ? chestPartner(world, cell) : std::nullopt;
    if (player.station.paired) {
        const auto other = *player.station.paired;
        if (std::tie(other.x,other.z) < std::tie(cell.x,cell.z)) {
            player.station.block = other;
            player.station.paired = cell;
        }
    }
    if (kind==Material::chest) if(hooks.sound) hooks.sound(Sound::chestOpen);
    if(hooks.openStation) hooks.openStation();
    return true;
}

void editBlock(World& world,Player& player,bool dig,std::string& notice,const WorldActionHooks& hooks,float seconds) {
    auto hit=world.trace(player.eye(),player.direction(),dig?miningReach:placementReach,false,dig);
    if(!dig && hit && plant(world.get(hit->block))) {
        hit=world.trace(player.eye(),player.direction(),placementReach,false,false,true);
    }
    if (!hit) { if(dig) player.mining.reset(); return; }
    const auto held = player.inventory.hotbar.selectedStack();
    if (dig) {
        const auto target = world.get(hit->block);
        if (liquid(target) || target==Material::fire || portalBlock(target)) {player.mining.reset(); return;}
        const float rate = (player.creative || target==Material::wildGrass ? 10000.f : .75f * miningRate(target, held.item)) * (world.waterAt(player.eye()) ? .5f : 1.f);
        if (rate <= 0) { player.mining.reset(); notice = target==Material::coalOre || target==Material::copperOre || target==Material::ironOre ?
            "Requires a stone pick" : "Requires an iron pick"; return; }
        const auto station = player.stations.find(hit->block);
        std::size_t dropCount = target==Material::wheatRipe?2:1;
        if (station != player.stations.end()) {
            if ((station->second.kind == Material::chest || station->second.kind==Material::hopper))
                dropCount += std::ranges::count_if(station->second.chest, [](Stack item) { return item.count != 0; });
            else dropCount += std::ranges::count_if(station->second.furnace.slots, [](Stack item) { return item.count != 0; });
        }
        if (player.drops.entries().size() + dropCount > DropField::limit) {
            notice = "Too many loose items";
            return;
        }
        if (!player.mining || player.mining->target!=hit->block ||
            player.mining->material!=target || player.mining->item!=held.item)
            player.mining=MiningProgress{hit->block,target,held.item};
        if(hooks.sound) hooks.sound(hitSound(target));
        player.mining->damage+=rate*seconds;
        const float required=world.state(hit->block).health;
        const auto mate=world.bedMate(hit->block);
        if (player.mining->damage>=required && world.set(hit->block,Material::air)) {
            player.mining.reset();
            if(target==Material::obsidian) collapsePortal(world,hit->block);
            if(player.wearTool() && hooks.sound) hooks.sound(Sound::toolBreak);
            const auto c = hit->block;
            if (mate) world.set(*mate,Material::air);
            if (bedPart(target) && player.bedSpawn) {
                const auto p=*player.bedSpawn;
                const Cell base{int(std::floor(p.x)),int(p.y)-1,int(std::floor(p.z))};
                if(base==c || (mate && base==*mate)) player.bedSpawn.reset();
            }
            if (isDoor(target)) {
                const Cell other{c.x,c.y+(upperDoor(target) ? -1 : 1),c.z};
                const auto part = world.get(other);
                if (isDoor(part) && upperDoor(part) != upperDoor(target)) world.set(other,Material::air);
            }
            const Vec3 position{c.x + .5, c.y + .18, c.z + .5};
            unsigned dropOrder = 0;
            if(const auto loot=plantLoot(player,target);loot.count) player.drops.scatter(loot,position,dropOrder++);
            if(target==Material::wheatRipe) player.drops.scatter({Item::seeds,2},position,dropOrder++);
            if (station != player.stations.end()) {
                if ((station->second.kind == Material::chest || station->second.kind==Material::hopper)) {
                    for (const auto stack : station->second.chest) if (stack.count) player.drops.scatter(stack, position, dropOrder++);
                } else {
                    for (const auto stack : station->second.furnace.slots) if (stack.count) player.drops.scatter(stack, position, dropOrder++);
                }
                player.stations.erase(station);
            }
            notice.clear();
            if(hooks.changed) hooks.changed();
        } else {
            const auto name = block(target).name;
            char progress[120];
            std::snprintf(progress,sizeof(progress),"Mining %.*s   %.0f%%",int(name.size()),name.data(),
                std::min(100.f,100.f*player.mining->damage/required));
            notice = progress;
        }
        return;
    }

    auto material = held.material();
    const bool plug=water(world.get(hit->block)) && solid(material) ||
                    (lava(world.get(hit->block)) && (material==Material::soil || material==Material::stone || material==Material::cobblestone));
    const auto cell = plug ? hit->block : hit->adjacent;
    if(water(material) && water(world.get(hit->block)) && cell.y>hit->block.y) return;
    const auto previous = world.get(cell);
    if (torch(material) && hit->block.y==cell.y && solid(world.get(hit->block))) {
        const int direction=cell.x>hit->block.x?0:cell.x<hit->block.x?1:cell.z>hit->block.z?2:3;
        material=Material(int(permanentTorch(material)?Material::eternalWallXPos:Material::wallTorchXPos)+direction);
    } else if (torch(material) && !solid(world.get({cell.x,cell.y-1,cell.z}))) return;
    if(material==Material::sapling && world.get({cell.x,cell.y-1,cell.z})!=Material::soil &&
       world.get({cell.x,cell.y-1,cell.z})!=Material::grass) return;
    if (material==Material::bed) {
        const auto look=player.direction();
        const int direction=std::abs(look.x)>std::abs(look.z) ? (look.x>0?3:2) : (look.z>0?1:0);
        constexpr int opposite[]{1,0,3,2};
        const int across=direction<2?2:0;
        bool placed=false;
        for(const int face:{direction,opposite[direction],across,across+1})
            if(world.placeBed(cell,face,player.feet)) {placed=true;break;}
        if(!placed) { notice="Bed needs two clear, supported blocks"; return; }
        if(!player.creative) player.inventory.hotbar.consume();
        notice.clear();
        if(hooks.changed) hooks.changed();
        return;
    }
    const Cell upper{cell.x,cell.y+1,cell.z};
    if (material == Material::air || material==Material::fire || portalBlock(material) || (!plug && previous != Material::air && !water(previous) && previous!=Material::wildGrass)) return;
    if (material == Material::door && (world.get(upper) != Material::air ||
        !solid(world.get({cell.x,cell.y-1,cell.z})))) return;
    const auto wall=[&](int dx,int dz) { return int(solid(world.get({cell.x+dx,cell.y,cell.z+dz})))+
        int(solid(world.get({upper.x+dx,upper.y,upper.z+dz}))); };
    const int alongX=(material==Material::door || gate(material)) ? wall(1,0)+wall(-1,0) : 0;
    const int alongZ=(material==Material::door || gate(material)) ? wall(0,1)+wall(0,-1) : 0;
    const bool across=alongZ>alongX || (alongZ==alongX && std::abs(player.direction().x)>std::abs(player.direction().z));
    if (!world.set(cell,material==Material::door?doorPart(across,false,false):gate(material)&&across?Material::fenceGateAcross:material)) return;
    const bool addedUpper = material == Material::door && world.set(upper,doorPart(across,true,false));
    if (world.overlaps(player.feet) || (material == Material::door && !addedUpper)) {
        world.set(cell, previous);
        if (addedUpper) world.set(upper,Material::air);
        return;
    }
    if (material==Material::hopper) {
        auto& direction=stationAt(player.stations,cell,material).direction;
        direction={hit->block.x-cell.x,hit->block.y-cell.y,hit->block.z-cell.z};
        world.setHopperOutlet(cell,direction);
    }
    if(!player.creative) player.inventory.hotbar.consume();
    notice.clear();
    if(hooks.changed) hooks.changed();
}
}
