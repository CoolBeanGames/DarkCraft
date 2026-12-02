#include "drops.hpp"

#include <cmath>

namespace darkcraft {
bool DropField::spawn(Stack stack, Vec3 position, bool discarded) {
    if (!hasRoom() || !stack.count || !validStack(stack) || stack.material()==Material::fire) return false;
    drops_.push_back({stack, position, 0, {}, !discarded});
    return true;
}

bool DropField::scatter(Stack stack, Vec3 position, unsigned order, bool discarded) {
    if (!spawn(stack,position,discarded)) return false;
    const double angle = order * 2.3999632297;
    drops_.back().drift = {std::cos(angle)*1.8,0,std::sin(angle)*1.8};
    drops_.back().speed = 2.4;
    return true;
}

bool DropField::collectAt(Cell cell,std::array<Stack,40>& store,int maxSlots) {
    for (auto it=drops_.begin();it!=drops_.end();++it) {
        const auto p=it->position;
        if (p.x<cell.x||p.x>=cell.x+1||p.z<cell.z||p.z>=cell.z+1||p.y<cell.y||p.y>=cell.y+1.5) continue;
        for (bool merge:{true,false}) for(int i=0;i<maxSlots;++i) {
            auto& slot=store[i];
            if (bool(slot.count)!=merge || (slot.count&&(slot.item!=it->stack.item||slot.count>=stackLimit(slot.item)))) continue;
            Stack one{it->stack.item,1,it->stack.wear};
            transfer(one,slot,stackLimit(it->stack.item));
            if (!one.count) {
                if (--it->stack.count==0) drops_.erase(it);
                return true;
            }
        }
    }
    return false;
}

void DropField::tick(const World& world, Vec3 feet, Inventory& inventory, double step) {
    for (auto& drop : drops_) {
        auto& p = drop.position;
        const double dx = p.x - feet.x, dz = p.z - feet.z;
        if (std::abs(dx) > 22 || std::abs(dz) > 22) {
            drop.pickupReady = true;
            continue;
        }
        const int x = int(std::floor(p.x)), z = int(std::floor(p.z));
        if (world.outdoors() && !world.loaded(chunkAt(x, z))) continue;
        if (step > 0) {
            const int y=int(std::floor(p.y+.015));
            if(solid(world.get({x,y,z}))) {
                const auto free=[&](Cell c) {
                    return world.contains(c) && (!world.outdoors()||world.loaded(chunkAt(c.x,c.z))) &&
                        !solid(world.get(c));
                };
                for(const auto d:{Cell{1,0,0},Cell{-1,0,0},Cell{0,0,1},Cell{0,0,-1},Cell{0,1,0}}) {
                    const Cell candidate{x+d.x,y+d.y,z+d.z};
                    if(!free(candidate)) continue;
                    p={candidate.x+.5,candidate.y+.10,candidate.z+.5};
                    drop.drift={d.x*.65,0,d.z*.65};
                    drop.speed=.6;
                    break;
                }
            }
            const auto moved = p + drop.drift * float(step);
            const Cell ahead{int(std::floor(moved.x)),int(std::floor(moved.y)),int(std::floor(moved.z))};
            if ((!world.outdoors() || world.loaded(chunkAt(ahead.x,ahead.z))) && !solid(world.get(ahead))) {
                p.x = moved.x; p.z = moved.z;
            }
            drop.drift = drop.drift * float(std::max(0.,1.-step*2.8));
            drop.speed = std::max(-10., drop.speed - 14 * step);
            const double next = p.y + drop.speed * step;
            const int floorY = world.outdoors() ? minY : 0;
            const int testY = int(std::floor(next - .01));
            if (next <= floorY || solid(world.get({int(std::floor(p.x)), testY, int(std::floor(p.z))}))) {
                p.y = std::max(double(floorY), testY + 1.);
                drop.speed = 0;
            } else {
                p.y = next;
            }
        }
        const bool nearby = dx * dx + dz * dz <= 1.0 && p.y >= feet.y - .45 && p.y <= feet.y + 1.8;
        if (!nearby) drop.pickupReady = true;
        else if (drop.pickupReady && (drop.speed <= 0 || step == 0)) inventory.collect(drop.stack);
    }
    std::erase_if(drops_, [](const Drop& drop) { return drop.stack.count == 0; });
}
}
