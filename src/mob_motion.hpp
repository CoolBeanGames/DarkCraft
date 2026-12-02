#pragma once
#include "world.hpp"
#include <cmath>

namespace darkcraft {
inline float fallDamage(double depth) {
    return float(std::clamp(int(std::floor(depth + .04)) - 3, 0, 10) * 10);
}

struct MobMotion {
    float vertical=0;
    double apex=0;
    bool airborne=false;
    bool grounded(const World& world,Vec3 p) const {
        return world.overlaps(p+Vec3{0,-.045,0});
    }
    float tick(const World& world,Vec3& position,float dt) {
        vertical=std::max(-18.f,vertical-17.f*dt);
        const auto next=position+Vec3{0,vertical*dt,0};
        if(!world.overlaps(next)) {
            apex=airborne?std::max(apex,next.y):std::max(position.y,next.y);
            airborne=true;
            position=next;
            if(world.waterAt(position+Vec3{0,.025,0})) {apex=position.y;vertical=std::max(-2.f,vertical);}
            return 0;
        }
        if(vertical>0) {vertical=0;return 0;}
        double clear=position.y, blocked=next.y;
        for(int i=0;i<7;++i) {
            const auto candidate=(clear+blocked)*.5;
            if(world.overlaps({position.x,candidate,position.z})) blocked=candidate;
            else clear=candidate;
        }
        position.y=clear;
        const auto damage=airborne && !world.waterAt(position+Vec3{0,.025,0}) ? fallDamage(apex-clear) : 0.f;
        vertical=0;
        airborne=false;
        return damage;
    }
};
}
