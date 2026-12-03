#pragma once

#include "player.hpp"
#include "sound.hpp"

#include <functional>

namespace darkcraft {
inline constexpr float miningReach=9.f,placementReach=6.f;

struct WorldActionHooks {
    std::function<void(Sound)> sound;
    std::function<void()> changed;
    std::function<void()> openStation;
    std::function<void()> sleepStarted;
};

Stack plantLoot(Player& player,Material material,bool decay=false);
bool interactBlock(World& world,Player& player,Dimension dimension,const WorldActionHooks& hooks={});
void editBlock(World& world,Player& player,bool dig,std::string& notice,const WorldActionHooks& hooks={},float seconds=.12f);
}
