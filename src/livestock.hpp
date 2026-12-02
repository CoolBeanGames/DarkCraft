#pragma once

#include "drops.hpp"
#include "mob_motion.hpp"

namespace darkcraft {
struct Animal {
    bool sheep=true, chicken=false;
    std::optional<Vec3> feet;
    float health=10, hit=0, timer=5;
    Vec3 impulse{};
    MobMotion motion;
    float phase=0, yaw=0, gait=0, stride=0, eggTimer=45, lightTimer=0;
    std::optional<float> lightHeading;
    float growth=0, love=0, cooldown=0, woolRegrow=0;
    bool managed=false;
    float size() const { return growth>0 ? 1.f-.48f*std::clamp(growth/300.f,0.f,1.f) : 1.f; }
};
struct Livestock {
    static constexpr std::size_t capacity=24, wildCount=5;
    std::array<Animal,capacity> animals{{{true,false},{false,false},{false,true},{true,false},{false,false}}};
    enum class Use { none, fed, sheared, milked, unavailable };
    Use use(const World& world,Vec3 origin,Vec3 aim,float reach,Item held,DropField& drops);
    Animal* target(const World& world,Vec3 origin,Vec3 aim,float reach);
    void breed(const World& world);
    void tick(const World& world,Vec3 player,float dt,DropField& drops);
    bool attack(const World& world,Vec3 origin,Vec3 aim,float reach,float damage,DropField& drops);
};
}
