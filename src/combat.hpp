#pragma once

#include "inventory.hpp"
#include "mob_motion.hpp"

#include <cmath>

namespace darkcraft {
inline float miningRate(Material target, Item item) {
    if(target>=Material::sorrowSand && target<=Material::energeniumOre) {
        if(toolTier(item)<4 || itemTool(item)!=block(target).preferredTool) return 0;
    }
    const auto tool = itemTool(item);
    const int tier=toolTier(item);
    if (target==Material::obsidian && (tool!=Tool::pick || tier<4)) return 0;
    if (target>=Material::copperOre && target<=Material::diamondOre &&
        (tool!=Tool::pick || tier<(target<=Material::ironOre ? 2 : 4))) return 0;
    if (target==Material::obsidian) return 3.f + tier*.35f;
    if (target == Material::coalOre && (tool != Tool::pick || toolTier(item) < 2)) return 0;
    const auto& def = block(target);
    if (tool != Tool::hand && tool == def.preferredTool) return tier==1 ? 17.f : 18.f + 4.f*tier;
    if (target == Material::leaves) return 10.f;
    return def.preferredTool == Tool::pick ? 5.f : 8.f;
}
inline float attackDamage(Item held) {
    return itemTool(held) == Tool::sword ? 4.f + 2.f * toolTier(held) :
           (itemTool(held) == Tool::axe ? 3.f + toolTier(held) : 2.f);
}

enum class Hostile { brine, skeleton, griefer, wraith };
inline bool directSun(const World& world,Vec3 p) {
    for(int y=int(std::floor(p.y+1.3));y<maxY;++y)
        if(blocksLight(world.get({int(std::floor(p.x)),y,int(std::floor(p.z))}))) return false;
    return true;
}
inline bool artificialLight(const World& world,Vec3 p) {
    for(const auto& lamp:world.lightsNear(chunkAt(int(std::floor(p.x)),int(std::floor(p.z))))) {
        const Vec3 delta{lamp.cell.x+.5-p.x,lamp.cell.y+.5-p.y,lamp.cell.z+.5-p.z};
        const auto distance=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
        if(distance>=block(lamp.material).lightRange*.9f || distance<.001) continue;
        const auto hit=world.trace(p,delta*float(1/distance),float(distance),true);
        if(!hit || hit->block==lamp.cell) return true;
    }
    return false;
}
struct Combat {
    Hostile kind=Hostile::brine;
    bool fired=false, exploded=false, lootReady=false;
    std::optional<Vec3> enemy;
    float health = 18, playerCooldown = 0, enemyCooldown = 0, respawn = 14;
    int spawnSide = 0;
    Vec3 enemyImpulse{}, playerImpulse{};
    float hitFlash = 0, deathAge=0, charge=0, gait=0, stride=0;
    MobMotion motion;

    explicit Combat(Hostile archetype=Hostile::brine) : kind(archetype) {
        if(kind==Hostile::skeleton) {respawn=6;spawnSide=2;}
        if(kind==Hostile::griefer) {respawn=26;spawnSide=1;}
    }

    std::optional<Vec3> detour;
    float detourCooldown=0;

    void die() {
        lootReady=kind!=Hostile::griefer || exploded;
        charge=0;
        health=0;
        deathAge=.001f;
        enemyImpulse={};
    }

    void hurt(float damage,Vec3 aim) {
        if(!enemy || deathAge>0) return;
        health-=damage;
        enemyImpulse={aim.x*15,0,aim.z*15};
        motion.vertical=4.f;
        hitFlash=.22f;
        if(health<=0) die();
    }

    bool attack(const World& world, Vec3 eye, Vec3 aim, Item held, bool arrow = false) {
        if (!enemy || deathAge>0) return false;
        const Vec3 target{enemy->x - eye.x, enemy->y + .85 - eye.y, enemy->z - eye.z};
        const double distance = target.x*aim.x + target.y*aim.y + target.z*aim.z;
        const double lateral = target.x*target.x + target.y*target.y + target.z*target.z - distance*distance;
        if (distance <= 0 || distance > (arrow ? 24 : 3.25) || lateral > .55 ||
            world.trace(eye, aim, float(distance), true)) return false;
        if (playerCooldown <= 0) {
            playerCooldown = .4f;
            hurt(arrow ? 7.f : attackDamage(held),aim);
        }
        return true;
    }

    void tick(const World& world, Vec3 feet, bool daytime, float seconds, float& playerHealth,bool immune=false) {
        playerCooldown = std::max(0.f, playerCooldown - seconds);
        enemyCooldown = std::max(0.f, enemyCooldown - seconds);
        hitFlash = std::max(0.f,hitFlash-seconds);
        detourCooldown=std::max(0.f,detourCooldown-seconds);
        fired=false;exploded=false;
        if (!world.outdoors()) { enemy.reset(); deathAge=0; return; }
        if(enemy && deathAge>0) {
            deathAge+=seconds;
            if(deathAge<1.f) motion.tick(world,*enemy,seconds);
            if(deathAge>=1.55f) {enemy.reset();respawn=kind==Hostile::skeleton?9:45;deathAge=0;}
            return;
        }
        if (!enemy) {
            respawn -= seconds;
            if (respawn > 0) return;
            constexpr Cell offsets[]{{9,0,0},{0,0,9},{-9,0,0},{0,0,-9}};
            const auto offset = offsets[spawnSide++ % 4];
            const int x = int(std::floor(feet.x)) + offset.x, z = int(std::floor(feet.z)) + offset.z;
            respawn = kind==Hostile::skeleton?4:12;
            if (!world.loaded(chunkAt(x,z))) return;
            for (int y = int(feet.y)+3; y >= int(feet.y)-4; --y) {
                const Vec3 position{x+.5,double(y),z+.5};
                if (!world.overlaps(position) && solid(world.get({x,y-1,z})) &&
                    !artificialLight(world,position+Vec3{0,.75,0}) &&
                    (kind==Hostile::griefer || !daytime || !directSun(world,position))) {
                    enemy = position; health = 18; enemyImpulse={}; motion={}; break;
                }
            }
            return;
        }
        auto& p = *enemy;
        const double dx = feet.x-p.x, dz = feet.z-p.z;
        const double distance = std::hypot(dx,dz);
        if (distance > 24) { enemy.reset(); respawn = 8; return; }
        const auto before=p;
        const auto displaced = p + enemyImpulse * seconds;
        if (!world.overlaps(displaced)) p = displaced;
        enemyImpulse = enemyImpulse * std::max(0.f,1.f-seconds*9.f);
        const auto origin=p+Vec3{0,1.15,0};
        const auto visible=[&](double height) {
            const auto delta=(feet+Vec3{0,height,0})+origin*-1.f;
            const auto length=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
            return length>.001 && !world.trace(origin,delta*float(1/length),float(length),true);
        };
        if(kind==Hostile::griefer) {
            if(distance<2.7 && std::abs(feet.y-p.y)<2.5 && (visible(.2)||visible(.9)||visible(1.6))) {
                stride=0;
                enemyImpulse={};
                charge+=seconds;
                health-=motion.tick(world,p,seconds)+world.heatAt(p)*seconds;
                if(health<=0) die();
                else if(charge>=1.15f) {exploded=true;die();}
                return;
            }
            charge=0;
        }
        if(enemyCooldown<=0) {
            if(kind==Hostile::skeleton && distance<15 && visible(1)) {
                fired=true;enemyCooldown=2.4f;

            } else if((kind==Hostile::brine || kind==Hostile::wraith) && !immune && distance<1.15 && visible(.8)) {
                playerHealth=std::max(0.f,playerHealth-(kind==Hostile::wraith?15:10));
                const auto length=std::max(distance,.001);
                playerImpulse={dx/length*6,0,dz/length*6};
                enemyCooldown=1.f;
            }
        }
        if (distance > (kind==Hostile::skeleton?6.:.65)) {
            const Vec3 probe=p+Vec3{dx/distance*.8,0,dz/distance*.8};
            const bool blocked=!world.safeMobStep(probe);
            if(detour && std::hypot(detour->x-p.x,detour->z-p.z)<.13) {
                detour.reset(); detourCooldown=0;
            }
            if(blocked && !detour && detourCooldown==0) {
                detour=world.mobDetour(p,feet);
                detourCooldown=.3f;
            }
            const Vec3 route=detour ? Vec3{detour->x-p.x,0,detour->z-p.z} :
                                     blocked ? Vec3{} : Vec3{dx,0,dz};
            const double speed=seconds*1.65/std::max(.001,std::hypot(route.x,route.z));
            for (const Vec3 delta : {Vec3{route.x*speed,0,0}, Vec3{0,0,route.z*speed}}) {
                const auto length=std::hypot(delta.x,delta.z);
                if(length<.00001) continue;
                const auto ahead=p+delta*float(.46/length);
                if (!world.safeMobStep(ahead)) {detour.reset();continue;}
                if (!world.overlaps(p+delta)) p = p+delta;
                else if (motion.grounded(world,p) && !world.overlaps(p+delta+Vec3{0,1.01,0})) motion.vertical=6.5f;
            }
        }
        const auto moved=std::hypot(p.x-before.x,p.z-before.z);
        gait+=float(moved*8);
        stride=std::min(1.f,float(moved/std::max(.001f,seconds)));
        health-=motion.tick(world,p,seconds)+world.heatAt(p)*seconds;
        if(daytime && kind!=Hostile::griefer && directSun(world,p)) health-=9*seconds;
        if(health<=0) die();
    }
};
}
