#pragma once

#include "combat.hpp"
#include "creative.hpp"
#include "livestock.hpp"
#include "stations.hpp"

#include <numbers>

namespace darkcraft {
inline constexpr float playerStep=1.f/120.f;
inline constexpr float playerRadians=std::numbers::pi_v<float>/180.f;

struct MiningProgress {
    Cell target;
    Material material;
    Item item;
    float damage=0;
};

struct Projectile {
    Vec3 position, velocity, direction;
    float life=0;
    bool hostile=false,embedded=false;
};
struct Player {
    Vec3 feet{20.5f, 1.f, 7.5f};
    float yaw = 0, pitch = 0, verticalSpeed = 0;
    float health = 100;
    Inventory inventory;
    std::unordered_map<Item,std::uint64_t> overflow;
    std::optional<MiningProgress> mining;
    DropField drops;
    StationBook stations;
    StationMenu station;
    float swing = 0;
    double fallPeak = 0;
    bool airborne = false;
    Combat combat;
    Combat skeleton{Hostile::skeleton},griefer{Hostile::griefer};
    std::vector<Projectile> arrows;
    Livestock livestock;
    std::uint32_t lootRoll=347195u;
    bool sleeping=false;
    float bowCharge=0, swingCooldown=0;
    std::vector<std::pair<Cell,float>> litTnt;

    Vec3 knockback{};
    bool flying = false, creative=false, deathSpilled = false;
    std::optional<Vec3> bedSpawn;

    void setCreative(bool active) {
        if(inventory.infiniteCursor) {
            inventory.carried={};
            inventory.infiniteCursor=false;
        }
        creative=active;
        flying=false;
        airborne=false;
        verticalSpeed=0;
        knockback={};
        if(active) health=100;
        else for(int i=0;i<Hotbar::slots;++i)
            if(inventory.at(i).count) inventory.restore(i,creativeStack(inventory.at(i).item));
    }
    bool wearTool() { return !creative && inventory.hotbar.damageTool(); }

    Vec3 direction() const {
        return {std::sin(yaw * playerRadians) * std::cos(pitch * playerRadians), std::sin(pitch * playerRadians),
                std::cos(yaw * playerRadians) * std::cos(pitch * playerRadians)};
    }
    Vec3 eye() const { return feet + Vec3{0, sleeping ? .75 : 1.62, 0}; }

    void move(const World& world, float forward, float sideways, bool jump, bool sprint = false, bool autoJump = false, bool descend = false) {
        const float length = std::max(1.f, std::hypot(forward, sideways));
        const float speed = (sprint ? 7.2f : 4.7f) * playerStep / length;
        const float s = std::sin(yaw * playerRadians);
        const float c = std::cos(yaw * playerRadians);
        for (Vec3 delta : {Vec3{(s * forward - c * sideways) * speed + knockback.x*playerStep, 0, 0},
                           Vec3{0, 0, (c * forward + s * sideways) * speed + knockback.z*playerStep}}) {
            if (!world.overlaps(feet + delta)) feet = feet + delta;
            else if (world.overlaps(feet + Vec3{0,-.06,0})) {
                const auto target = feet + delta;
                const auto material = world.get({int(std::floor(target.x + 9*delta.x)),int(std::floor(target.y+.1)),
                                                 int(std::floor(target.z + 9*delta.z))});
                if (stairs(material) && !world.overlaps(target+Vec3{0,.51,0})) feet = target+Vec3{0,.51,0};
                else if (autoJump && (forward || sideways) &&
                    !world.overlaps(feet + delta * 10.f + Vec3{0,1.02,0})) jump = true;
            }
        }
        knockback = knockback * .92f;
        if (creative && flying) {
            const auto next = feet + Vec3{0,(int(jump)-int(descend))*5.1*playerStep,0};
            if (!world.overlaps(next)) feet = next;
            airborne = false;
            verticalSpeed = 0;
            return;
        }
        const Cell occupied{int(std::floor(feet.x)),int(std::floor(feet.y+.12)),int(std::floor(feet.z))};
        const bool climbing = world.get(occupied) == Material::ladder;
        const bool swimming = world.waterAt(feet + Vec3{0,.025,0});
        if (swimming) {
            const float speed = jump ? 3.4f : -1.1f;
            verticalSpeed = std::clamp(verticalSpeed, -1.1f, 3.4f);
            verticalSpeed += std::clamp(speed - verticalSpeed, -8.f * playerStep, 8.f * playerStep);
            airborne = false;
        } else if (climbing) {
            verticalSpeed = (jump || forward > 0) ? 3.6f : (forward < 0 ? -2.f : 0.f);
            airborne = false;
        } else {
            if (jump && world.overlaps(feet + Vec3{0, -.06f, 0})) verticalSpeed = 7.f;
            verticalSpeed = std::max(-18.f, verticalSpeed - 17.f * playerStep);
        }
        const auto next = feet + Vec3{0, verticalSpeed * playerStep, 0};
        if (world.overlaps(next)) {
            if (verticalSpeed < 0 && airborne) {
                double freeY = feet.y, blockedY = next.y;
                for (int i=0;i<7;++i) {
                    const double y = (freeY + blockedY) * .5;
                    if (world.overlaps({feet.x,y,feet.z})) blockedY = y;
                    else freeY = y;
                }
                feet.y = freeY;
                if (!creative && !world.waterAt(feet + Vec3{0,.025,0}))
                    health = std::max(0.f, health - fallDamage(fallPeak - feet.y));
                airborne = false;
            }
            verticalSpeed = 0;
        } else {
            if (world.waterAt(next + Vec3{0,.025,0})) {
                airborne = false;
                verticalSpeed = std::max(verticalSpeed, -1.1f);
            } else if (!climbing && !swimming) {
                fallPeak = airborne ? std::max(fallPeak, next.y) : std::max(feet.y, next.y);
                airborne = true;
            }
            feet = next;
        }
        const auto submerged=world.get({int(std::floor(feet.x)),int(std::floor(feet.y+.25)),int(std::floor(feet.z))});
        if(!creative) health=std::max(0.f,health-std::max(world.groundDamage(feet),lava(submerged) ? 38.f : submerged == Material::fire ? 12.f : 0.f)*playerStep);
    }
};

bool loadPlayerCheckpoint(const std::filesystem::path& root,Player& player,bool& flashlight);
void savePlayerCheckpoint(const std::filesystem::path& root,const Player& player,bool flashlight);
}
