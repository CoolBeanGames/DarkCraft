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
    if(animal.growth>0) {animal.feet.reset();animal.timer=35;return;}
    drops.scatter({animal.sheep?Item::sheepMeat:Item::cowMeat,2},point,0);
    if(!animal.sheep || animal.woolRegrow<=0) drops.scatter(animal.sheep?Stack{Material::wool,1}:Stack{Item::leather,2},point,1);
    animal.feet.reset();
    animal.timer=35;
}
}
void Livestock::tick(const World& world,Vec3 player,float dt,DropField& drops) {
    if(!world.outdoors()) return;
    for(std::size_t i=0;i<animals.size();++i) {
        auto& animal=animals[i];
        animal.hit=std::max(0.f,animal.hit-dt);
        if(!animal.feet) {
            if(i>=wildCount || (animal.timer-=dt)>0) continue;
            animal.timer=5;
            const int x=int(std::floor(player.x))+(animal.chicken?3:animal.sheep?8:-8);
            const int z=int(std::floor(player.z))+(animal.chicken?-7:i>=3?8:5);
            if(!world.loaded(chunkAt(x,z))) continue;
            for(int y=int(player.y)+8;y>=int(player.y)-8;--y) {
                const Vec3 p{x+.5,double(y),z+.5};
                if(world.overlaps(p) || !solid(world.get({x,y-1,z}))) continue;
                animal.feet=p; animal.health=10; animal.impulse={}; animal.motion={};
                animal.growth=animal.love=animal.cooldown=animal.woolRegrow=0;
                animal.managed=false;break;
            }
            continue;
        }
        animal.growth=std::max(0.f,animal.growth-dt);
        animal.love=std::max(0.f,animal.love-dt);
        animal.cooldown=std::max(0.f,animal.cooldown-dt);
        animal.woolRegrow=std::max(0.f,animal.woolRegrow-dt);
        auto& p=*animal.feet;
        if(std::hypot(p.x-player.x,p.z-player.z)>27) {
            if(!animal.managed) {animal.feet.reset();animal.timer=1;}
            continue;
        }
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
            std::optional<float> mateHeading;
            if(animal.love>0) for(const auto& mate:animals) {
                if(&mate==&animal || !mate.feet || mate.sheep!=animal.sheep || mate.love<=0) continue;
                if(std::hypot(mate.feet->x-p.x,mate.feet->z-p.z)>7) continue;
                mateHeading=float(std::atan2(mate.feet->x-p.x,mate.feet->z-p.z));
                break;
            }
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
            if(mateHeading) heading=*mateHeading;
            else if(animal.lightHeading) heading=*animal.lightHeading;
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
    breed(world);
}
Animal* Livestock::target(const World& world,Vec3 origin,Vec3 aim,float reach) {
    Animal* selected=nullptr;
    double nearest=reach+1;
    for(auto& animal:animals) {
        if(!animal.feet) continue;
        const auto p=*animal.feet;
        const Vec3 d{p.x-origin.x,p.y+(animal.chicken?.38:.62*animal.size())-origin.y,p.z-origin.z};
        const double projection=d.x*aim.x+d.y*aim.y+d.z*aim.z;
        const double width=d.x*d.x+d.y*d.y+d.z*d.z-projection*projection;
        const auto score=projection+width*1.5;
        const auto radius=animal.size();
        if(projection<=0||projection>reach||score>=nearest||width>(animal.chicken?.72:.65*radius*radius)||
           world.trace(origin,aim,float(projection),true)) continue;
        nearest=score;
        selected=&animal;
    }
    return selected;
}

Livestock::Use Livestock::use(const World& world,Vec3 origin,Vec3 aim,float reach,Item held,DropField& drops) {
    if(held!=Item::wheat && held!=Item::shears && held!=Item::bucket) return Use::none;
    const auto animal=target(world,origin,aim,reach);
    if(!animal || animal->chicken) return Use::none;
    if(held==Item::wheat) {
        if(animal->growth>0) animal->growth=std::max(0.f,animal->growth-45.f);
        else {
            if(animal->love>0 || animal->cooldown>0) return Use::unavailable;
            animal->love=45;
        }
        animal->managed=true;
        return Use::fed;
    }
    if(animal->growth>0) return Use::unavailable;
    if(held==Item::bucket) return animal->sheep?Use::none:Use::milked;
    if(!animal->sheep) return Use::none;
    if(animal->woolRegrow>0 || !drops.spawn({Material::wool,2},*animal->feet+Vec3{0,.40,0}))
        return Use::unavailable;
    animal->managed=true;
    animal->woolRegrow=60;
    return Use::sheared;
}

void Livestock::breed(const World& world) {
    for(std::size_t i=0;i<animals.size();++i) {
        auto& a=animals[i];
        if(!a.feet || a.chicken || a.love<=0 || a.growth>0) continue;
        for(std::size_t j=i+1;j<animals.size();++j) {
            auto& b=animals[j];
            if(!b.feet || b.chicken || b.sheep!=a.sheep || b.love<=0 || b.growth>0) continue;
            const auto d=*b.feet+*a.feet*-1.f;
            const double distance=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
            if(distance>2.25 || std::abs(d.y)>1.) continue;
            if(distance>.01 && world.trace(*a.feet+Vec3{0,.55,0},d*float(1/distance),float(distance),true)) continue;
            auto free=std::find_if(animals.begin()+wildCount,animals.end(),[](const Animal& animal){return !animal.feet;});
            if(free==animals.end()) return;
            const auto p=(*a.feet+*b.feet)*.5f;
            if(world.overlaps(p) || !world.safeMobStep(p)) continue;
            *free=Animal{a.sheep,false};
            free->feet=p;free->growth=300;free->managed=true;
            a.love=b.love=0;a.cooldown=b.cooldown=60;
            break;
        }
    }
}

bool Livestock::attack(const World& world,Vec3 origin,Vec3 aim,float reach,float damage,DropField& drops) {
    const auto selected=target(world,origin,aim,reach);
    if(!selected) return false;
    selected->health-=damage;
    selected->impulse={aim.x*5,0,aim.z*5};
    selected->hit=.23f;
    if(selected->health<=0) dropAnimal(*selected,drops);
    return true;
}
}
