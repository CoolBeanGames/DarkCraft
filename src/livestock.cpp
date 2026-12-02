#include "livestock.hpp"
#include "combat.hpp"

#include <cmath>

namespace darkcraft {
namespace {
void dropAnimal(Animal& animal,DropField& drops) {
    if(drops.entries().size()+2>DropField::limit) {animal.health=1;return;}
    const auto point=*animal.feet+Vec3{0,.36,0};
    if(animal.chicken) {
        drops.scatter({Item::rawChicken,1},point,0);
        animal.feet.reset();animal.timer=35;
        return;
    }
    drops.scatter({animal.sheep?Item::sheepMeat:Item::cowMeat,2},point,0);
    drops.scatter(animal.sheep?Stack{Material::wool,1}:Stack{Item::leather,2},point,1);
    animal.feet.reset();
    animal.timer=35;
}
}
void Livestock::tick(const World& world,Vec3 player,float dt,DropField& drops) {
    if(!world.outdoors()) return;
    for(auto& animal:animals) {
        animal.hit=std::max(0.f,animal.hit-dt);
        if(!animal.feet) {
            if((animal.timer-=dt)>0) continue;
            animal.timer=5;
            const int x=int(std::floor(player.x))+(animal.chicken?3:animal.sheep?8:-8),z=int(std::floor(player.z))+(animal.chicken?-7:5);
            if(!world.loaded(chunkAt(x,z))) continue;
            for(int y=int(player.y)+8;y>=int(player.y)-8;--y) {
                const Vec3 p{x+.5,double(y),z+.5};
                if(world.overlaps(p) || !solid(world.get({x,y-1,z}))) continue;
                animal.feet=p; animal.health=10; animal.impulse={}; animal.motion={}; break;
            }
            continue;
        }
        auto& p=*animal.feet;
        if(std::hypot(p.x-player.x,p.z-player.z)>27) {animal.feet.reset(); animal.timer=1;continue;}
        const auto before=p;
        const auto step=animal.impulse * dt;
        if(!world.overlaps(p+step)) p=p+step;
        animal.impulse=animal.impulse*std::max(0.f,1.f-dt*6);
        animal.phase+=dt;
        if(animal.chicken && (animal.eggTimer-=dt)<=0) {
            if(drops.spawn({Item::egg,1},p+Vec3{0,.18,0})) animal.eggTimer=45+std::fmod(animal.phase,18.f);
        }
        if(animal.motion.grounded(world,p) && std::sin(animal.phase*.73f)>.2f) {
            auto heading=animal.phase*.44f+(animal.sheep?0.f:2.3f);
            if((animal.lightTimer-=dt)<=0) {
                animal.lightTimer=.7f;
                animal.lightHeading.reset();
                double nearest=100;
                for(const auto& light:world.lightsNear(chunkAt(int(std::floor(p.x)),int(std::floor(p.z))))) {
                const double dx=light.cell.x+.5-p.x,dz=light.cell.z+.5-p.z;
                const double distance=dx*dx+dz*dz;
                if(distance<2 || distance>=nearest || std::abs(light.cell.y-p.y)>3) continue;
                    nearest=distance;animal.lightHeading=float(std::atan2(dx,dz));
                }
            }
            if(animal.lightHeading) heading=*animal.lightHeading;
            const Vec3 walk{std::sin(heading)*dt*.78,0,std::cos(heading)*dt*.78};
            const auto next=p+walk;
            const Vec3 ahead=p+Vec3{.46*std::sin(heading),0,.46*std::cos(heading)};
            if(world.safeMobStep(ahead) && !world.overlaps(next)) {p=next;animal.yaw=heading*57.29578f;}
        }
        const auto moved=std::hypot(p.x-before.x,p.z-before.z);
        animal.gait+=float(moved*13);
        animal.stride=std::min(1.f,float(moved/std::max(.001f,dt)));
        animal.health-=animal.motion.tick(world,p,dt)+world.heatAt(p)*dt;
        if(animal.health<=0) dropAnimal(animal,drops);
    }
}
bool Livestock::attack(const World& world,Vec3 origin,Vec3 aim,float reach,float damage,DropField& drops) {
    Animal* selected=nullptr;
    double nearest=reach;
    for(auto& animal:animals) {
        if(!animal.feet) continue;
        const auto p=*animal.feet;
        const Vec3 d{p.x-origin.x,p.y+(animal.chicken?.38:.62)-origin.y,p.z-origin.z};
        const double projection=d.x*aim.x+d.y*aim.y+d.z*aim.z;
        const double width=d.x*d.x+d.y*d.y+d.z*d.z-projection*projection;
        if(projection<=0||projection>=nearest||width>(animal.chicken?.72:.65)||
           world.trace(origin,aim,float(projection),true)) continue;
        nearest=projection;
        selected=&animal;
    }
    if(!selected) return false;
    selected->health-=damage;
    selected->impulse={aim.x*5,0,aim.z*5};
    selected->hit=.23f;
    if(selected->health<=0) dropAnimal(*selected,drops);
    return true;
}
}
