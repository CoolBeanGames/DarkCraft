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
};
struct Livestock {
    std::array<Animal,3> animals{{{true,false},{false,false},{false,true}}};
    void tick(const World& world,Vec3 player,float dt,DropField& drops);
    bool attack(const World& world,Vec3 origin,Vec3 aim,float reach,float damage,DropField& drops);
};
}
