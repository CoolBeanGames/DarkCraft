#pragma once

#include "drops.hpp"
#include "mob_motion.hpp"

namespace darkcraft {
struct Animal {
    bool sheep=true;
    std::optional<Vec3> feet;
    float health=10, hit=0, timer=5;
    Vec3 impulse{};
    MobMotion motion;
    float phase=0;
};
struct Livestock {
    std::array<Animal,2> animals{{{true},{false}}};
    void tick(const World& world,Vec3 player,float dt,DropField& drops);
    bool attack(const World& world,Vec3 origin,Vec3 aim,float reach,float damage,DropField& drops);
};
}
