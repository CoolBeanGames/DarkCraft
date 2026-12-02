#pragma once

#include "inventory.hpp"
#include "world.hpp"

#include <cmath>

namespace darkcraft {
inline float fallDamage(double depth) {
    return float(std::clamp(int(std::floor(depth + .04)) - 3, 0, 10) * 10);
}
inline float miningRate(Material target, Item item) {
    const auto tool = itemTool(item);
    if (target == Material::coalOre && (tool != Tool::pick || toolTier(item) < 2)) return 0;
    const auto& def = block(target);
    if (tool != Tool::hand && tool == def.preferredTool) return toolTier(item) == 2 ? 26.f : 17.f;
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

    bool attack(const World& world, Vec3 eye, Vec3 aim, Item held) {
        if (!enemy) return false;
        const Vec3 target{enemy->x - eye.x, enemy->y + .85 - eye.y, enemy->z - eye.z};
        const double distance = target.x*aim.x + target.y*aim.y + target.z*aim.z;
        const double lateral = target.x*target.x + target.y*target.y + target.z*target.z - distance*distance;
        if (distance <= 0 || distance > 3.25 || lateral > .55 ||
            world.trace(eye, aim, float(distance), true)) return false;
        if (playerCooldown <= 0) {
            playerCooldown = .4f;
            health -= attackDamage(held);
            if (health <= 0) { enemy.reset(); respawn = 25; }
        }
        return true;
    }

    void tick(const World& world, Vec3 feet, bool daytime, float seconds, float& playerHealth) {
        playerCooldown = std::max(0.f, playerCooldown - seconds);
        enemyCooldown = std::max(0.f, enemyCooldown - seconds);
        if (!world.outdoors() || daytime) { enemy.reset(); return; }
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
                    enemy = position; health = 18; break;
                }
            }
            return;
        }
        auto& p = *enemy;
        const double dx = feet.x-p.x, dz = feet.z-p.z;
        const double distance = std::hypot(dx,dz);
        if (distance > 24) { enemy.reset(); respawn = 8; return; }
        if (distance < 1.15 && std::abs(feet.y-p.y) < 1.4 && enemyCooldown == 0 &&
            !world.trace({p.x,p.y+.7,p.z},{dx/std::max(distance,.001),0,dz/std::max(distance,.001)},float(distance),true)) {
            playerHealth = std::max(0.f, playerHealth - 10);
            enemyCooldown = 1.f;
        }
        if (distance > .65) {
            const double speed = seconds * 1.65 / distance;
            for (const Vec3 delta : {Vec3{dx*speed,0,0}, Vec3{0,0,dz*speed}}) {
                if (!world.overlaps(p+delta)) p = p+delta;
                else if (!world.overlaps(p+delta+Vec3{0,1.01,0})) p = p+delta+Vec3{0,1.01,0};
            }
        }
        if (world.loaded(chunkAt(int(std::floor(p.x)), int(std::floor(p.z)))) &&
            !world.overlaps(p+Vec3{0,-seconds*3.,0})) p.y -= seconds*3.;
    }
};
}
