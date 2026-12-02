#pragma once

#include "inventory.hpp"
#include "mob_motion.hpp"

#include <cmath>

namespace darkcraft {
inline float miningRate(Material target, Item item) {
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

struct Combat {
    std::optional<Vec3> enemy;
    float health = 18, playerCooldown = 0, enemyCooldown = 0, respawn = 14;
    int spawnSide = 0;
    Vec3 enemyImpulse{}, playerImpulse{};
    float hitFlash = 0, deathAge=0;
    MobMotion motion;

    void die() {
        health=0;
        deathAge=.001f;
        enemyImpulse={};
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
            health -= arrow ? 7.f : attackDamage(held);
            enemyImpulse = {aim.x*15.0,0,aim.z*15.0};
            motion.vertical=4.f;
            hitFlash = .22f;
            if (health <= 0) die();
        }
        return true;
    }

    void tick(const World& world, Vec3 feet, bool daytime, float seconds, float& playerHealth,bool immune=false) {
        playerCooldown = std::max(0.f, playerCooldown - seconds);
        enemyCooldown = std::max(0.f, enemyCooldown - seconds);
        hitFlash = std::max(0.f,hitFlash-seconds);
        if (!world.outdoors() || daytime) { enemy.reset(); deathAge=0; return; }
        if(enemy && deathAge>0) {
            deathAge+=seconds;
            if(deathAge<1.f) motion.tick(world,*enemy,seconds);
            if(deathAge>=1.55f) {enemy.reset();respawn=25;deathAge=0;}
            return;
        }
        if (!enemy) {
            respawn -= seconds;
            if (respawn > 0) return;
            constexpr Cell offsets[]{{9,0,0},{0,0,9},{-9,0,0},{0,0,-9}};
            const auto offset = offsets[spawnSide++ % 4];
            const int x = int(std::floor(feet.x)) + offset.x, z = int(std::floor(feet.z)) + offset.z;
            respawn = 3;
            if (!world.loaded(chunkAt(x,z))) return;
            for (int y = int(feet.y)+3; y >= int(feet.y)-4; --y) {
                const Vec3 position{x+.5,double(y),z+.5};
                if (!world.overlaps(position) && solid(world.get({x,y-1,z}))) {
                    enemy = position; health = 18; enemyImpulse={}; motion={}; break;
                }
            }
            return;
        }
        auto& p = *enemy;
        const double dx = feet.x-p.x, dz = feet.z-p.z;
        const double distance = std::hypot(dx,dz);
        if (distance > 24) { enemy.reset(); respawn = 8; return; }
        const auto displaced = p + enemyImpulse * seconds;
        if (!world.overlaps(displaced)) p = displaced;
        enemyImpulse = enemyImpulse * std::max(0.f,1.f-seconds*9.f);
        if (!immune && distance < 1.15 && std::abs(feet.y-p.y) < 1.4 && enemyCooldown == 0 &&
            !world.trace({p.x,p.y+.7,p.z},{dx/std::max(distance,.001),0,dz/std::max(distance,.001)},float(distance),true)) {
            playerHealth = std::max(0.f, playerHealth - 10);
            const double length = std::max(distance,.001);
            playerImpulse = {dx/length*6.,0,dz/length*6.};
            enemyCooldown = 1.f;
        }
        if (distance > .65) {
            const double speed = seconds * 1.65 / distance;
            for (const Vec3 delta : {Vec3{dx*speed,0,0}, Vec3{0,0,dz*speed}}) {
                if (!world.overlaps(p+delta)) p = p+delta;
                else if (motion.grounded(world,p) && !world.overlaps(p+delta+Vec3{0,1.01,0})) motion.vertical=6.5f;
            }
        }
        health-=motion.tick(world,p,seconds)+world.heatAt(p)*seconds;
        if(health<=0) die();
    }
};
}
