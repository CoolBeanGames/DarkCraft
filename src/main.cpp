#include "portals.hpp"
#include "creative.hpp"
#include "title.hpp"
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>
#include <psapi.h>
#include <shellapi.h>

#include "render.hpp"
#include "bugs.hpp"
#include "inventory_menu.hpp"
#include "stations.hpp"
#include "combat.hpp"
#include "game_audio.hpp"
#include "gamepad.hpp"
#include "controller_crafting.hpp"
#include "livestock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <locale>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace darkcraft;
using Clock = std::chrono::steady_clock;
constexpr float radians = std::numbers::pi_v<float> / 180.f;
constexpr float miningReach = 9.f, placementReach = 6.f;
constexpr float step = 1.f / 120.f;
constexpr double dayDuration=600., nightDuration=300.;
float daylightAt(double seconds) {
    return float(std::clamp((dayDuration-seconds)/20.,0.,1.));
}

GameAudio* gameAudio = nullptr;
void play(Sound sound) { if (gameAudio) gameAudio->play(sound); }
Sound hitSound(Material material) {
    if (material==Material::gravel) return Sound::gravel;
    if (block(material).preferredTool==Tool::axe) return Sound::wood;
    if (block(material).preferredTool==Tool::shovel) return Sound::dirt;
    return Sound::stone;
}
Sound footstepSound(const World& world,Vec3 feet) {
    if(world.waterAt(feet+Vec3{0,.05,0})) return Sound::waterStep;
    const auto material=world.get({int(std::floor(feet.x)),int(std::floor(feet.y-.06)),int(std::floor(feet.z))});
    if(material==Material::grass || material==Material::leaves) return Sound::grassStep;
    if(material==Material::gravel) return Sound::gravelStep;
    if(block(material).preferredTool==Tool::shovel) return Sound::dirtStep;
    if(block(material).preferredTool==Tool::axe || bedPart(material)) return Sound::woodStep;
    return Sound::stoneStep;
}
std::filesystem::path gameAssets() {
    std::wstring path(32768,L'\0');
    const auto size=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
    if (!size || size>=path.size()) return "assets";
    path.resize(size);
    return std::filesystem::path(path).parent_path()/"assets";
}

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
    void wearTool() {
        if(!creative && inventory.hotbar.damageTool()) play(Sound::toolBreak);
    }

    Vec3 direction() const {
        return {std::sin(yaw * radians) * std::cos(pitch * radians), std::sin(pitch * radians),
                std::cos(yaw * radians) * std::cos(pitch * radians)};
    }
    Vec3 eye() const { return feet + Vec3{0, sleeping ? .75 : 1.62, 0}; }

    void move(const World& world, float forward, float sideways, bool jump, bool sprint = false, bool autoJump = false, bool descend = false) {
        const float length = std::max(1.f, std::hypot(forward, sideways));
        const float speed = (sprint ? 7.2f : 4.7f) * step / length;
        const float s = std::sin(yaw * radians);
        const float c = std::cos(yaw * radians);
        for (Vec3 delta : {Vec3{(s * forward - c * sideways) * speed + knockback.x*step, 0, 0},
                           Vec3{0, 0, (c * forward + s * sideways) * speed + knockback.z*step}}) {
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
            const auto next = feet + Vec3{0,(int(jump)-int(descend))*5.1*step,0};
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
            verticalSpeed += std::clamp(speed - verticalSpeed, -8.f * step, 8.f * step);
            airborne = false;
        } else if (climbing) {
            verticalSpeed = (jump || forward > 0) ? 3.6f : (forward < 0 ? -2.f : 0.f);
            airborne = false;
        } else {
            if (jump && world.overlaps(feet + Vec3{0, -.06f, 0})) verticalSpeed = 7.f;
            verticalSpeed = std::max(-18.f, verticalSpeed - 17.f * step);
        }
        const auto next = feet + Vec3{0, verticalSpeed * step, 0};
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
        if(!creative) health=std::max(0.f,health-std::max(world.groundDamage(feet),lava(submerged) ? 38.f : submerged == Material::fire ? 12.f : 0.f)*step);
    }
};

struct MenuClick { MenuButton button; int x, y; };

enum class SessionExit { windows, title };
constexpr int backToTitle=4;

struct Input {
    std::optional<SessionExit> exit;
    bool captured = false, detailed = true, dig = false, miningHeld = false, place = false, capture = false;
    unsigned bugCaptures = 0;
    bool miningInterrupted = false, padMining=false, padUsing=false, padSprint=false;
    int selected = 0, wheelDelta = 0;
    bool flashlight = true, inventoryOpen = false, recapture = false, endMenu = false;
    std::vector<MenuClick> menuClicks;
    POINT center{};
    PadStick cursorRemainder{};
    bool controllerGlyphs=false, recipeBrowser=false;
    int recipeIndex=0;
    const char* recipeFeedback=nullptr;
    std::optional<POINT> padCursor;
    PausePage pause = PausePage::closed;
    std::optional<POINT> pauseClick;
    GraphicsOptions graphics{DARKCRAFT_BOUNCES + 1, 0};
    bool realmToggle=false, fullscreenToggle=false, glitch=false;
    bool rightHeld=false, bowRelease=false, forcePlace=false, digRelease=false;
    bool dayTest = false, dead = false, respawnPressed = false, flyToggle = false, creativeToggle=false;
    int catalogPage=0;
    std::string catalogQuery;
    bool searchCatalog=false;
    Clock::time_point lastJumpPress{};
    double daySeconds = 0;
} input;

void releaseMouse() {
    if (!input.captured) return;
    input.captured = false;
    input.miningHeld = false;
    input.miningInterrupted = true;
    input.rightHeld=false;
    ClipCursor(nullptr);
    ShowCursor(TRUE);
}

void captureMouse(HWND window) {
    if (input.captured) return;
    RECT bounds{};
    GetClientRect(window, &bounds);
    MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&bounds), 2);
    input.center = {(bounds.left + bounds.right) / 2, (bounds.top + bounds.bottom) / 2};
    ClipCursor(&bounds);
    SetCursorPos(input.center.x, input.center.y);
    ShowCursor(FALSE);
    input.captured = true;
}

void toggleInventory(HWND window) {
    if (input.inventoryOpen) {
        input.inventoryOpen = false;
        input.recipeBrowser=false;
        input.endMenu = true;
        if (GetCapture() == window) ReleaseCapture();
        if (input.recapture && GetFocus() == window) captureMouse(window);
    } else {
        input.recapture = input.captured;
        releaseMouse();
        input.dig = input.place = false;
        input.inventoryOpen = true;
    }
}

void queueMenuClick(MenuButton button, LPARAM point) {
    input.menuClicks.push_back({button, GET_X_LPARAM(point), GET_Y_LPARAM(point)});
}

void pauseBack(HWND window) {
    switch (input.pause) {
    case PausePage::closed:
        input.recapture = input.captured;
        releaseMouse();
        input.dig = input.place = false;
        input.pause = PausePage::pause;
        break;
    case PausePage::pause:
        input.pause = PausePage::closed;
        if (input.recapture && GetFocus() == window) captureMouse(window);
        break;
    case PausePage::options: input.pause = PausePage::pause; break;
    case PausePage::graphics: input.pause = PausePage::options; break;
    }
}
void applyPauseClick(HWND window, int width, int height) {
    const auto click = std::exchange(input.pauseClick, std::nullopt);
    if (!click) return;
    const auto b = PauseLayout(width, height).buttons;
    auto hit = [&](int i) { return b[i].hit(click->x, click->y); };
    switch (input.pause) {
    case PausePage::pause:
        if (hit(0)) pauseBack(window);
        if (hit(1)) input.pause = PausePage::options;
        if (hit(2)) input.exit=SessionExit::title;
        if (hit(3)) input.exit=SessionExit::windows;
        break;
    case PausePage::options:
        if (hit(0)) input.pause = PausePage::graphics;
        if (hit(1)) input.graphics.autoJump = !input.graphics.autoJump;
        if (hit(3)) pauseBack(window);
        break;
    case PausePage::graphics:
        if (hit(0)) input.graphics.lighting = (input.graphics.lighting + (click->x < b[0].x + 130 ? 3 : 1)) % 4;
        if (hit(2)) input.graphics.distance = std::clamp((int(click->x) - b[2].x) * 3 / b[2].width, 0, 2);
        if (hit(3)) pauseBack(window);
        break;
    case PausePage::closed: break;
    }
}

void jumpPressed() {
    const auto now=Clock::now();
    if(now-input.lastJumpPress<std::chrono::milliseconds(330)) {
        input.flyToggle=true;
        input.lastJumpPress={};
    } else input.lastJumpPress=now;
}

void controllerMenu(HWND window,const PadState& pad,Player& player,int width,int height,float seconds) {
    POINT pointer{};
    GetCursorPos(&pointer);
    ScreenToClient(window,&pointer);
    const bool browse=input.inventoryOpen && player.creative && player.station.kind==Material::air;
    auto warp=[&] {
        if(pointer.x<0 || pointer.y<0 || pointer.x>=width || pointer.y>=height) return;
        input.padCursor=pointer;
        auto screen=pointer;
        ClientToScreen(window,&screen);
        SetCursorPos(screen.x,screen.y);
    };
    if(input.inventoryOpen && !browse && supportsRecipes(player.station) && pad.pressed(padRB)) {
        input.recipeBrowser=!input.recipeBrowser;
        input.recipeFeedback=nullptr;
        return;
    }
    if(input.recipeBrowser) {
        const int delta=int(pad.pressed(padDown))-int(pad.pressed(padUp));
        if(delta) {
            input.recipeIndex=(input.recipeIndex+delta+int(controllerRecipes.size()))%int(controllerRecipes.size());
            input.recipeFeedback=nullptr;
        }
        if(pad.pressed(padA) || pad.pressed(padY)) {
            const auto& preset=controllerRecipes[input.recipeIndex];
            if(preset.width>player.station.side() || preset.height>player.station.side())
                input.recipeFeedback="Requires a crafting table";
            else if(!fillControllerRecipe(player.inventory,player.station,preset))
                input.recipeFeedback="Need ingredients and an empty grid";
            else if(pad.pressed(padY)) {
                StationInventory crafting(player.inventory,player.station,player.stations,player.creative);
                crafting.quickMove(Inventory::slots+player.station.side());
                input.recipeFeedback=recipe(player.station.grid(),player.station.side()).count?
                    "Inventory full. Recipe remains in grid":"Crafted";
            } else input.recipeFeedback="Recipe placed in the grid";
        }
        return;
    }
    const int directionX=int(pad.pressed(padRight))-int(pad.pressed(padLeft));
    const int directionY=int(pad.pressed(padDown))-int(pad.pressed(padUp));
    if(input.inventoryOpen && (directionX || directionY)) {
        const auto matches=browse?creativeMatches(input.catalogQuery):std::vector<Item>{};
        const int extra=browse?std::clamp(int(matches.size())-input.catalogPage*creativePageSize,0,creativePageSize):player.station.count();
        const InventoryLayout layout(width,height,extra,browse?10:player.station.columns(),browse);
        StationInventory station(player.inventory,player.station,player.stations,player.creative);
        std::optional<POINT> best;
        double score=1e12;
        for(int i=0;i<int(layout.slots.size());++i) {
            const auto& slot=layout.slots[i];
            if(slot.width<=0 || (!browse && i>=Inventory::slots && !station.available(i-Inventory::slots))) continue;
            const POINT center{slot.x+slot.width/2,slot.y+slot.height/2};
            const double dx=center.x-pointer.x,dy=center.y-pointer.y;
            const double primary=directionX?directionX*dx:directionY*dy;
            const double secondary=directionX?dy:dx;
            const double candidate=primary*primary+secondary*secondary*4.;
            if(primary>3 && candidate<score) {best=center;score=candidate;}
        }
        if(best) {pointer=*best;warp();}
    }
    const float dx=pad.move.x+(input.inventoryOpen?0.f:float(pad.held(padRight))-float(pad.held(padLeft)));
    const float dy=-pad.move.y+(input.inventoryOpen?0.f:float(pad.held(padDown))-float(pad.held(padUp)));
    if(dx!=0 || dy!=0) {
        const bool outside=pointer.x<0 || pointer.y<0 || pointer.x>=width || pointer.y>=height;
        if(outside) pointer=POINT{width/2,height/2};
        const auto delta=[&](float value,float& remainder) {
            const auto total=value*600.f*seconds+remainder;
            const auto whole=long(total);
            remainder=total-whole;
            return whole;
        };
        pointer.x=std::clamp(pointer.x+delta(dx,input.cursorRemainder.x),0L,long(width-1));
        pointer.y=std::clamp(pointer.y+delta(dy,input.cursorRemainder.y),0L,long(height-1));
        warp();
    }
    if(input.pause!=PausePage::closed) {
        if(pad.pressed(padA)) input.pauseClick=pointer;
        return;
    }
    const auto menu=[&](MenuButton b){input.menuClicks.push_back({b,int(pointer.x),int(pointer.y)});};
    if(pad.pressed(padA)) menu(MenuButton::leftDown);
    else if(pad.held(padA) && (dx!=0 || dy!=0 || directionX || directionY)) menu(MenuButton::leftMove);
    if(pad.released(padA)) menu(MenuButton::leftUp);
    if(pad.pressed(padX)) menu(MenuButton::rightDown);
    else if(pad.held(padX) && (dx!=0 || dy!=0 || directionX || directionY)) menu(MenuButton::rightMove);
    if(pad.released(padX)) menu(MenuButton::rightUp);
    if(pad.pressed(padY)) menu(MenuButton::quickMove);
}

void applyController(HWND window,const PadState& pad,Player& player,int width,int height,float seconds) {
    if(!pad.connected) {
        if(input.padMining) input.miningInterrupted=true;
        if(input.padUsing) player.bowCharge=0;
        input.padMining=input.padUsing=input.padSprint=false;
        if(input.inventoryOpen && (pad.released(padA) || pad.released(padX)))
            input.menuClicks.push_back({MenuButton::cancel,0,0});
        return;
    }
    if(pad.buttons!=pad.prior || pad.mine!=pad.priorMine || pad.use!=pad.priorUse || std::hypot(pad.move.x,pad.move.y)>.04f || std::hypot(pad.look.x,pad.look.y)>.04f)
        input.controllerGlyphs=true;
    if(input.dead) {
        if(pad.pressed(padA)) input.respawnPressed=true;
        return;
    }
    if(input.recipeBrowser && pad.pressed(padB)) {
        input.recipeBrowser=false;
        return;
    }
    const bool menuWasOpen=input.inventoryOpen || input.pause!=PausePage::closed;
    if(pad.pressed(padStart) || (pad.pressed(padB) && menuWasOpen)) {
        if(input.inventoryOpen) toggleInventory(window);
        else pauseBack(window);
    } else if(!menuWasOpen && pad.pressed(padY)) {
        toggleInventory(window);
    }
    const bool menuOpen=input.inventoryOpen || input.pause!=PausePage::closed;
    if(menuOpen || menuWasOpen) {
        if(input.padMining) input.miningInterrupted=true;
        input.padMining=input.padUsing=input.padSprint=false;
        player.bowCharge=0;
        if(menuOpen && menuWasOpen) controllerMenu(window,pad,player,width,height,seconds);
        return;
    }
    if(pad.pressed(padA)) jumpPressed();
    if(pad.pressed(padLeftStick)) input.padSprint=!input.padSprint;
    if(pad.move.y<=.05f) input.padSprint=false;
    if(pad.pressed(padUp)) input.flashlight=!input.flashlight;
    input.selected=(input.selected+int(pad.pressed(padRB))-int(pad.pressed(padLB))+Hotbar::slots)%Hotbar::slots;
    if(pad.pressed(padDown)) {
        player.inventory.hotbar.select(input.selected);
        const auto held=player.inventory.hotbar.selectedStack();
        if(held.count && player.drops.spawn({held.item,1,held.wear},player.feet+Vec3{0,.25,0},true) && !player.creative)
            player.inventory.hotbar.consume();
    }
    if(pad.mine && !pad.priorMine) input.dig=true;
    if(!pad.mine && pad.priorMine && input.padMining) {
        input.digRelease=true;
        input.miningInterrupted=true;
    }
    if(pad.use && !pad.priorUse) {input.place=true;input.forcePlace=false;}
    if(!pad.use && pad.priorUse && input.padUsing) input.bowRelease=true;
    input.padMining=pad.mine && (input.padMining || !pad.priorMine);
    input.padUsing=pad.use && (input.padUsing || !pad.priorUse);
    player.yaw=std::remainder(player.yaw-pad.look.x*210.f*seconds,360.f);
    player.pitch=std::clamp(player.pitch+pad.look.y*155.f*seconds,-89.f,89.f);
}

void verifyControllerWindow(HWND window) {
    const auto saved=input;
    Player sample;
    const auto action=[&](PadState pad) {applyController(window,pad,sample,1920,1080,.016f);};
    const auto idle=padStick(1530,-1000,7849), full=padStick(-32768,32767,7849);
    if(idle.x || idle.y || std::abs(std::hypot(full.x,full.y)-1.f)>.001f ||
       Gamepad::trigger(29,false) || !Gamepad::trigger(29,true))
        throw std::runtime_error("Controller deadzone, range or trigger threshold failed.");
    action({.look={1,1},.buttons=padRB,.connected=true});
    if(sample.yaw>=0 || sample.pitch<=0 || input.selected!=(saved.selected+1)%Hotbar::slots)
        throw std::runtime_error("Controller look or next hotbar slot failed.");
    action({.mine=true,.use=true,.connected=true});
    if(!input.dig || !input.place || !input.padMining || !input.padUsing)
        throw std::runtime_error("Controller triggers did not reach world actions.");
    action({.priorMine=true,.priorUse=true,.connected=true});
    if(!input.digRelease || !input.bowRelease || input.padMining || input.padUsing)
        throw std::runtime_error("Controller trigger release failed.");
    action({.buttons=padY,.connected=true});
    if(!input.inventoryOpen) throw std::runtime_error("Controller inventory did not open.");
    action({.buttons=padB,.connected=true});
    if(input.inventoryOpen) throw std::runtime_error("Controller inventory did not close.");
    action({.buttons=padStart,.connected=true});
    if(input.pause!=PausePage::pause) throw std::runtime_error("Controller pause did not open.");
    action({.buttons=padB,.connected=true});
    if(input.pause!=PausePage::closed) throw std::runtime_error("Controller pause did not close.");
    input=saved;
}

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CLOSE: PostQuitMessage(0); return 0;
    case WM_KILLFOCUS:
    case WM_SIZE:
    case WM_MOVE: releaseMouse(); break;
    case WM_LBUTTONDOWN:
        input.controllerGlyphs=false;
        if (input.dead) { input.respawnPressed = true; return 0; }
        if (input.pause != PausePage::closed) {
            input.pauseClick = POINT{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            return 0;
        }
        if (input.inventoryOpen) {
            SetCapture(window);
            queueMenuClick((wparam & MK_SHIFT) ? MenuButton::quickMove : MenuButton::leftDown, lparam);
            return 0;
        }
        if (input.captured) input.dig = input.miningHeld = true;
        else captureMouse(window);
        return 0;
    case WM_RBUTTONDOWN:
        input.controllerGlyphs=false;
        if (input.inventoryOpen) {
            SetCapture(window);
            queueMenuClick(MenuButton::rightDown, lparam);
        } else { input.place = input.captured; input.rightHeld=input.captured; input.forcePlace=(wparam&MK_CONTROL)!=0; }
        return 0;
    case WM_MOUSEMOVE:
        if(input.padCursor && input.padCursor->x==GET_X_LPARAM(lparam) && input.padCursor->y==GET_Y_LPARAM(lparam))
            input.padCursor.reset();
        else if(!input.captured) {input.controllerGlyphs=false;input.recipeBrowser=false;}
        if (input.pause == PausePage::graphics && (wparam & MK_LBUTTON)) {
            RECT bounds{};
            GetClientRect(window, &bounds);
            const auto slider = PauseLayout(bounds.right, bounds.bottom).buttons[2];
            const int x = GET_X_LPARAM(lparam), y = GET_Y_LPARAM(lparam);
            if (slider.hit(x, y)) input.pauseClick = POINT{x,y};
        }
        if(input.inventoryOpen && (wparam&MK_LBUTTON)) queueMenuClick(MenuButton::leftMove,lparam);
        if (input.inventoryOpen && (wparam & MK_RBUTTON))
            queueMenuClick(MenuButton::rightMove, lparam);
        break;
    case WM_RBUTTONUP:
        input.rightHeld=false;
        input.bowRelease=true;
        if (input.inventoryOpen) {
            queueMenuClick(MenuButton::rightUp, lparam);
            if (GetCapture() == window) ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (input.inventoryOpen) queueMenuClick(MenuButton::cancel, 0);
        break;
    case WM_LBUTTONUP:
        if (input.inventoryOpen) {
            queueMenuClick(MenuButton::leftUp, lparam);
            if (GetCapture() == window) ReleaseCapture();
        }
        input.digRelease=input.captured && input.miningHeld && !input.inventoryOpen;
        input.miningHeld = false;
        input.miningInterrupted = true;
        return 0;
    case WM_MOUSEWHEEL:
        input.controllerGlyphs=false;
        input.wheelDelta += GET_WHEEL_DELTA_WPARAM(wparam);
        input.selected = (input.selected - input.wheelDelta / WHEEL_DELTA % Hotbar::slots + Hotbar::slots) % Hotbar::slots;
        input.wheelDelta %= WHEEL_DELTA;
        return 0;
    case WM_CHAR:
        if(input.inventoryOpen && input.searchCatalog) {
            if(wparam==8 && !input.catalogQuery.empty()) input.catalogQuery.pop_back();
            else if(wparam>=32 && wparam<=126 && input.catalogQuery.size()<36) input.catalogQuery+=char(wparam);
            input.catalogPage=0;
            return 0;
        }
        break;
    case WM_SYSKEYDOWN:
        if(wparam==VK_RETURN && (lparam&(1L<<29)) && !(lparam&(1L<<30))) {
            input.fullscreenToggle=true;
            return 0;
        }
        break;
    case WM_KEYDOWN:
        input.controllerGlyphs=false;
        input.recipeBrowser=false;
        if (lparam & (1L << 30)) return 0;
        if(wparam==VK_F9) {input.glitch=!input.glitch;return 0;}
        if (input.dead) {
            if (wparam == VK_RETURN) input.respawnPressed = true;
            return 0;
        }
        if (wparam == VK_SPACE && input.captured && !input.inventoryOpen && input.pause == PausePage::closed)
            jumpPressed();
        if (wparam == VK_ESCAPE && !input.inventoryOpen) {
            pauseBack(window);
            return 0;
        }
        if(wparam==VK_F6) {input.realmToggle=true;return 0;}
        if (wparam == VK_F3) {
            input.dayTest = !input.dayTest;
            input.daySeconds = 0;
            return 0;
        }
        if(wparam==VK_F4 && input.pause==PausePage::closed) {
            input.creativeToggle=!input.creativeToggle;
            return 0;
        }
        if(wparam==VK_F5) input.detailed=!input.detailed;
        if (input.pause != PausePage::closed && wparam != VK_F12) return 0;
        if (wparam == VK_TAB || (wparam == VK_ESCAPE && input.inventoryOpen)) {
            toggleInventory(window);
            return 0;
        }
        if(input.inventoryOpen && input.searchCatalog && wparam!=VK_F1 && wparam!=VK_F12) return 0;
        if (wparam == VK_ESCAPE) releaseMouse();
        if (wparam >= '0' && wparam <= '9')
            input.selected = wparam == '0' ? 9 : int(wparam - '1');
        if (wparam >= VK_NUMPAD0 && wparam <= VK_NUMPAD9)
            input.selected = wparam == VK_NUMPAD0 ? 9 : int(wparam - VK_NUMPAD1);
        if (wparam == 'F') input.flashlight = !input.flashlight;
        if (wparam == VK_F1) ++input.bugCaptures;
        if (wparam == VK_F12) input.capture = true;
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

bool pressed(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

struct Window {
    HWND handle = nullptr;
    HDC dc = nullptr;
    HGLRC context = nullptr;
    unsigned font = 0;
    bool fullscreen=false;
    WINDOWPLACEMENT windowed{sizeof(WINDOWPLACEMENT)};
    void toggleFullscreen() {
        const bool recapture=input.captured;
        releaseMouse();
        if(!fullscreen) {
            MONITORINFO monitor{sizeof(MONITORINFO)};
            if(!GetWindowPlacement(handle,&windowed) ||
               !GetMonitorInfoW(MonitorFromWindow(handle,MONITOR_DEFAULTTONEAREST),&monitor)) return;
            SetWindowLongW(handle,GWL_STYLE,WS_POPUP|WS_VISIBLE);
            const auto r=monitor.rcMonitor;
            SetWindowPos(handle,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        } else {
            SetWindowLongW(handle,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
            SetWindowPlacement(handle,&windowed);
            SetWindowPos(handle,nullptr,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);
        }
        fullscreen=!fullscreen;
        if(recapture && GetFocus()==handle) captureMouse(handle);
    }
    ~Window() {
        releaseMouse();
        if (context) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(context);
        }
        if (dc) ReleaseDC(handle, dc);
        if (handle) DestroyWindow(handle);
    }

    void open(HINSTANCE instance, bool benchmark) {
        WNDCLASSW type{};
        type.style = CS_OWNDC;
        type.lpfnWndProc = windowProc;
        type.hInstance = instance;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.lpszClassName = L"DarkCraftWindow";
        if (!RegisterClassW(&type) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) throw std::runtime_error("Could not register the game window.");
        RECT size{0, 0, benchmark ? 1920 : 1280, benchmark ? 1080 : 720};
        const DWORD style = benchmark ? WS_POPUP : WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&size, style, FALSE);
        handle = CreateWindowExW(0, type.lpszClassName, L"DarkCraft", style, 0, 0,
                                 size.right - size.left, size.bottom - size.top, nullptr, nullptr, instance, nullptr);
        if (!handle) throw std::runtime_error("Could not open the game window.");
        dc = GetDC(handle);
        PIXELFORMATDESCRIPTOR format{};
        format.nSize = sizeof(format);
        format.nVersion = 1;
        format.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        format.iPixelType = PFD_TYPE_RGBA;
        format.cColorBits = 32;
        format.cDepthBits = 24;
        int selected = ChoosePixelFormat(dc, &format);
        if (!selected || !SetPixelFormat(dc, selected, &format))
            throw std::runtime_error("Could not configure OpenGL for the window.");
        context = wglCreateContext(dc);
        if (!context || !wglMakeCurrent(dc, context)) throw std::runtime_error("Could not start OpenGL.");
        using SwapInterval = BOOL (WINAPI*)(int);
        PROC swap = wglGetProcAddress("wglSwapIntervalEXT");
        if (swap && reinterpret_cast<std::uintptr_t>(swap) > 3 && swap != reinterpret_cast<PROC>(-1))
            reinterpret_cast<SwapInterval>(swap)(benchmark ? 0 : 1);
        font = glGenLists(128);
        const auto uiFont = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                       FIXED_PITCH | FF_MODERN, L"Consolas");
        const auto previous = SelectObject(dc, uiFont);
        const BOOL fontLoaded = wglUseFontBitmapsW(dc, 32, 96, font + 32);
        SelectObject(dc, previous);
        DeleteObject(uiFont);
        if (!fontLoaded) throw std::runtime_error("Could not initialize the diagnostics font.");
        ShowWindow(handle, SW_SHOW);
    }
};

double memoryMiB() {
    PROCESS_MEMORY_COUNTERS counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return counters.WorkingSetSize / (1024. * 1024.);
}

Stack plantLoot(Player& player,Material m,bool decay = false) {
    if(m==Material::gravel) { player.lootRoll=1664525u*player.lootRoll+1013904223u; if((player.lootRoll>>16)%10==0) return {Item::flint,1}; }
    if(wheatCrop(m)) return m==Material::wheatRipe?Stack{Item::wheat,1}:Stack{Item::seeds,1};
    if (m!=Material::leaves) return {miningYield(m),1};
    player.lootRoll=1664525u*player.lootRoll+1013904223u;
    const auto roll=(player.lootRoll>>12)%100;
    return roll<10 ? Stack{Material::sapling,1} : roll<20 ? Stack{Item::stick,1} : decay ? Stack{} : Stack{Material::leaves,1};
}

double length(Vec3 v) {return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
void fireArrow(Player& player,Vec3 start,Vec3 direction,float speed,bool hostile) {
    if(player.arrows.size()>=96) player.arrows.erase(player.arrows.begin());
    player.arrows.push_back({start,direction*speed,direction,0,hostile,false});
}
void tickArrows(World& world,Player& player,float dt) {
    for(auto& arrow:player.arrows) {
        arrow.life+=dt;
        if(arrow.embedded) continue;
        arrow.velocity.y-=11*dt;
        const auto delta=arrow.velocity*dt;
        const auto reach=length(delta);
        if(reach<.0001) continue;
        const auto direction=delta*float(1/reach);
        arrow.direction=direction;
        const auto blockHit=world.trace(arrow.position,direction,float(reach),false,true);
        double nearest=blockHit?blockHit->distance:reach+1;
        Combat* hostile=nullptr;
        Animal* animal=nullptr;
        bool hitPlayer=false;
        const auto test=[&](Vec3 center,double radius) {
            const auto v=center+arrow.position*-1.f;
            const auto p=v.x*direction.x+v.y*direction.y+v.z*direction.z;
            const auto offset=v.x*v.x+v.y*v.y+v.z*v.z-p*p;
            if(offset>radius*radius) return false;
            const auto root=std::sqrt(std::max(0.,radius*radius-offset));
            if(p+root<0) return false;
            const auto distance=std::max(0.,p-root);
            if(distance>reach || distance>=nearest) return false;
            nearest=distance;
            return true;
        };
        if(arrow.hostile) {
            if(!player.creative) for(double h:{.45,1.0,1.47})
                hitPlayer |= test(player.feet+Vec3{0,h,0},.35);
        } else {
            for(auto* actor:{&player.combat,&player.skeleton,&player.griefer})
                if(actor->enemy && actor->deathAge==0)
                    for(double h:{.45,1.,1.4})
                        if(test(*actor->enemy+Vec3{0,h,0},.37)) hostile=actor;
            for(auto& candidate:player.livestock.animals)
                if(candidate.feet && test(*candidate.feet+Vec3{0,candidate.chicken?.38:.57,0},candidate.chicken?.55:.50)) {
                    hostile=nullptr;animal=&candidate;
                }
        }
        if(hitPlayer || hostile || animal) {
            if(hitPlayer) player.health=std::max(0.f,player.health-12);
            if(hostile) hostile->hurt(7,direction);
            if(animal) {animal->health-=7;animal->hit=.22f;}
            arrow.life=100;
        } else if(blockHit) {
            arrow.position=arrow.position+direction*float(std::max(0.,blockHit->distance-.015));
            arrow.embedded=true;
            arrow.life=0;
            const auto material=world.get(blockHit->block);
            const float hp=world.state(blockHit->block).health;
            if(material!=Material::air && hp>1.f) world.damage(blockHit->block,std::min(1.35f,hp-1.f));
        } else arrow.position=arrow.position+delta;
    }
    std::erase_if(player.arrows,[](const Projectile& arrow){return arrow.life>(arrow.embedded?60.f:5.f);});
}
void blast(World& world,Player& player,Vec3 p) {
    const auto center=p+Vec3{0,.55,0};
    const auto delta=player.feet+Vec3{0,.8,0}+center*-1.f;
    const auto playerDistance=length(delta);
    if(!player.creative && playerDistance<4 &&
       (playerDistance<.01 || !world.trace(center,delta*float(1/playerDistance),float(playerDistance),true)))
        player.health=std::max(0.f,player.health-32.f*float(1-playerDistance/5));
    unsigned order=0;
    for(int dy=-2;dy<=2;++dy) for(int dz=-2;dz<=2;++dz) for(int dx=-2;dx<=2;++dx) {
        if(dx*dx+dy*dy+dz*dz>6) continue;
        const Cell c{int(std::floor(p.x))+dx,int(std::floor(p.y))+dy,int(std::floor(p.z))+dz};
        const auto material=world.get(c);
        if(material==Material::air || liquid(material)) continue;
        if(material==Material::tnt) {
            if(player.litTnt.size()<128 && std::ranges::none_of(player.litTnt,[&](const auto& charge){return charge.first==c;}))
                player.litTnt.emplace_back(c,.35f);
            continue;
        }
        if(auto station=player.stations.find(c);station!=player.stations.end()) {
            const auto spill=[&](const auto& slots) {
                const auto needed=std::ranges::count_if(slots,[](Stack stack){return stack.count!=0;});
                if(player.drops.entries().size()+needed>DropField::limit) return false;
                for(auto stack:slots) if(stack.count) player.drops.scatter(stack,{c.x+.5,c.y+.35,c.z+.5},order++);
                return true;
            };
            if(!(station->second.kind==Material::furnace?spill(station->second.furnace.slots):spill(station->second.chest))) continue;
            player.stations.erase(station);
        }
        const auto mate=world.bedMate(c);
        if(!world.set(c,Material::air)) continue;
        if(mate) world.set(*mate,Material::air);
        if(material==Material::obsidian) collapsePortal(world,c);
        if(isDoor(material)) {
            const Cell other{c.x,c.y+(upperDoor(material)?-1:1),c.z};
            if(isDoor(world.get(other)) && upperDoor(world.get(other))!=upperDoor(material)) world.set(other,Material::air);
        }
        player.lootRoll=1664525u*player.lootRoll+1013904223u;
        if((player.lootRoll>>16)%4!=0)
            if(auto loot=plantLoot(player,material);loot.count)
                player.drops.scatter(loot,{c.x+.5,c.y+.35,c.z+.5},order++);
    }
}

bool consumeArrow(Inventory& inv) {
    for(int i=0;i<Inventory::equipmentStart;++i) {
        auto slot=inv.at(i);
        if(slot.item!=Item::arrow||!slot.count) continue;
        if(--slot.count==0) slot={};
        inv.restore(i,slot);
        return true;
    }
    return false;
}

bool interact(World& world, SceneRenderer& renderer, Player& player, HWND window,Dimension dimension=Dimension::overworld) {
    const auto heldItem=player.inventory.hotbar.selectedStack().item;
    if(world.outdoors() && dimension==Dimension::overworld) {
        using Use=Livestock::Use;
        switch(player.livestock.use(world,player.eye(),player.direction(),placementReach,heldItem,player.drops)) {
        case Use::fed: if(!player.creative) player.inventory.hotbar.consume();return true;
        case Use::sheared: player.wearTool();return true;
        case Use::milked:
            if(player.creative) {
                auto milk=Stack{Item::milkBucket,1};
                player.inventory.collect(milk);
            } else player.inventory.hotbar.restore(player.inventory.hotbar.selected(),{Item::milkBucket,1});
            return true;
        case Use::unavailable: return true;
        case Use::none: break;
        }
    }
    const auto hit = world.trace(player.eye(), player.direction(), placementReach);
    if (!hit) return false;
    const auto cell = hit->block;
    const auto kind = world.get(cell);
    if(bedPart(kind)) {
        Vec3 respawn{cell.x+.5,cell.y+1.,cell.z+.5};
        player.bedSpawn=respawn;
        player.sleeping=!player.sleeping;
        if(player.sleeping && input.dayTest && dimension==Dimension::overworld && input.daySeconds>=dayDuration)
            input.daySeconds=0.;
        return true;
    }
    const auto held=player.inventory.hotbar.selectedStack().item;
    const int selected=player.inventory.hotbar.selected();
    const auto consume=[&] { if(!player.creative) player.inventory.hotbar.consume(); };
    const auto rebuild=[&] { if(!world.outdoors()) renderer.rebuild(world); };
    if(held==Item::lighter) {
        if(ignitePortal(world,cell) || ignitePortal(world,hit->adjacent)) {player.wearTool();rebuild();return true;}
        if(kind!=Material::tnt && world.igniteFire(hit->adjacent)) {
            player.wearTool();rebuild();return true;
        }
    }
    if(kind==Material::tnt && (held==Item::lighter || torch(materialOf(held)))) {
        if(player.litTnt.size()<128 && std::ranges::none_of(player.litTnt,[&](const auto& entry){return entry.first==cell;}))
            {player.litTnt.emplace_back(cell,1.75f);if(held==Item::lighter) player.wearTool();}
        return true;
    }
    if(itemTool(held)==Tool::hoe && (kind==Material::soil || kind==Material::grass) &&
       (world.get({cell.x,cell.y+1,cell.z})==Material::air || world.get({cell.x,cell.y+1,cell.z})==Material::wildGrass)) {
        if(world.get({cell.x,cell.y+1,cell.z})==Material::wildGrass) world.set({cell.x,cell.y+1,cell.z},Material::air);
        world.set(cell,Material::tilledSoil);player.wearTool();rebuild();return true;
    }
    if(held==Item::seeds && (farmSoil(kind) || kind==Material::soil || kind==Material::grass) &&
       hit->adjacent==Cell{cell.x,cell.y+1,cell.z} && world.get(hit->adjacent)==Material::air) {
        if(world.set(hit->adjacent,Material::wheatSeedling)) {consume();rebuild();}
        return true;
    }
    if(held==Item::boneMeal && (kind==Material::sapling || (wheatCrop(kind)&&kind!=Material::wheatRipe))) {
        player.lootRoll=1664525u*player.lootRoll+1013904223u;
        if((player.lootRoll>>23)%2==0 && world.fertilize(cell,player.feet)) rebuild();
        consume();return true;
    }
    if (held==Item::bucket && (kind==Material::waterSource || kind==Material::lavaSource)) {
        if (world.set(cell,Material::air)) {
            if(!player.creative)
                player.inventory.hotbar.restore(selected,{lava(kind)?Item::lavaBucket:Item::waterBucket,1});
            if(!world.outdoors()) renderer.rebuild(world);
        }
        return true;
    }
    if (held==Item::waterBucket || held==Item::lavaBucket) {
        if(held==Item::waterBucket && water(kind) && hit->adjacent.y>cell.y) return true;
        if (world.get(hit->adjacent)==Material::air &&
            world.set(hit->adjacent,held==Item::waterBucket ? Material::waterSource : Material::lavaSource)) {
            if(!player.creative) player.inventory.hotbar.restore(selected,{Item::bucket,1});
            if(!world.outdoors()) renderer.rebuild(world);
        }
        return true;
    }
    if(gate(kind)) {
        const auto next=Material(int(Material::fenceGate)+((int(kind)-int(Material::fenceGate))^1));
        if(world.set(cell,next) && !gateOpen(next) && world.overlaps(player.feet)) world.set(cell,kind);
        rebuild();
        return true;
    }
    if (isDoor(kind)) {
        const bool opening = !openDoor(kind);
        const Cell bottom{cell.x,cell.y-int(upperDoor(kind)),cell.z};
        const Cell top{bottom.x,bottom.y+1,bottom.z};
        const auto oldLower = world.get(bottom), oldUpper = world.get(top);
        if (isDoor(oldLower) && !upperDoor(oldLower)) world.set(bottom,doorPart(acrossDoor(oldLower),false,opening));
        if (upperDoor(oldUpper)) world.set(top,doorPart(acrossDoor(oldUpper),true,opening));
        if (!opening && world.overlaps(player.feet)) {
            world.set(bottom,oldLower);
            world.set(top,oldUpper);
        }
        if (!world.outdoors()) renderer.rebuild(world);
        return true;
    }
    if (kind != Material::craftingTable && kind != Material::chest && kind!=Material::hopper &&
        kind != Material::furnace && kind != Material::furnaceLit) return false;
    player.station.kind = kind == Material::furnaceLit ? Material::furnace : kind;
    player.station.block = cell;
    player.station.paired = kind == Material::chest ? chestPartner(world, cell) : std::nullopt;
    if (player.station.paired) {
        const auto other = *player.station.paired;
        if (std::tie(other.x,other.z) < std::tie(cell.x,cell.z)) {
            player.station.block = other;
            player.station.paired = cell;
        }
    }
    if (kind==Material::chest) play(Sound::chestOpen);
    toggleInventory(window);
    return true;
}

void updateFurnaces(World& world, SceneRenderer& renderer, Player& player, float seconds) {
    bool changed = false, audible = false;
    for (auto& [cell, station] : player.stations) {
        if (station.kind != Material::furnace ||
            (world.outdoors() && !world.loaded(chunkAt(cell.x, cell.z)))) continue;
        const auto block = world.get(cell);
        if (block != Material::furnace && block != Material::furnaceLit) continue;
        const auto glowing = station.furnace.tick(seconds);
        const auto next = glowing ? Material::furnaceLit : Material::furnace;
        audible |= glowing && std::hypot(cell.x+.5-player.feet.x,cell.z+.5-player.feet.z)<7 &&
                   std::abs(cell.y-player.feet.y)<5;
        if (block != next) {
            world.set(cell, next);
            changed = true;
        }
    }
    if (gameAudio) gameAudio->furnace(audible);
    if (changed && !world.outdoors()) renderer.rebuild(world);
}

void updateMiningProgress(const World& world, Player& player, std::string& notice) {
    const bool interrupted=std::exchange(input.miningInterrupted,false);
    if (player.mining) {
        const auto hit = (input.miningHeld || input.padMining) && !interrupted && !input.inventoryOpen &&
            !input.dead && input.pause==PausePage::closed
            ? world.trace(player.eye(),player.direction(),miningReach,false,true) : std::nullopt;
        if (!hit || hit->block!=player.mining->target || world.get(hit->block)!=player.mining->material ||
            player.inventory.at(input.selected).item!=player.mining->item) {
            player.mining.reset();
            if (notice.starts_with("Mining ")) notice.clear();
        }
    }
}

void edit(World& world, SceneRenderer& renderer, Player& player, bool dig, std::string& notice, float seconds = .12f) {
    auto hit=world.trace(player.eye(),player.direction(),dig?miningReach:placementReach,false,dig);
    if(!dig && hit && plant(world.get(hit->block))) {
        hit=world.trace(player.eye(),player.direction(),placementReach,false,false,true);
    }
    if (!hit) { if(dig) player.mining.reset(); return; }
    const auto held = player.inventory.hotbar.selectedStack();
    if (dig) {
        const auto target = world.get(hit->block);
        if (liquid(target) || target==Material::fire || portalBlock(target)) {player.mining.reset(); return;}
        const float rate = (player.creative || target==Material::wildGrass ? 10000.f : .75f * miningRate(target, held.item)) * (world.waterAt(player.eye()) ? .5f : 1.f);
        if (rate <= 0) { player.mining.reset(); notice = target==Material::coalOre || target==Material::copperOre || target==Material::ironOre ?
            "Requires a stone pick" : "Requires an iron pick"; return; }
        const auto station = player.stations.find(hit->block);
        std::size_t dropCount = target==Material::wheatRipe?2:1;
        if (station != player.stations.end()) {
            if ((station->second.kind == Material::chest || station->second.kind==Material::hopper))
                dropCount += std::ranges::count_if(station->second.chest, [](Stack item) { return item.count != 0; });
            else dropCount += std::ranges::count_if(station->second.furnace.slots, [](Stack item) { return item.count != 0; });
        }
        if (player.drops.entries().size() + dropCount > DropField::limit) {
            notice = "Too many loose items";
            return;
        }
        if (!player.mining || player.mining->target!=hit->block ||
            player.mining->material!=target || player.mining->item!=held.item)
            player.mining=MiningProgress{hit->block,target,held.item};
        play(hitSound(target));
        player.mining->damage+=rate*seconds;
        const float required=world.state(hit->block).health;
        const auto mate=world.bedMate(hit->block);
        if (player.mining->damage>=required && world.set(hit->block,Material::air)) {
            player.mining.reset();
            if(target==Material::obsidian) collapsePortal(world,hit->block);
            player.wearTool();
            const auto c = hit->block;
            if (mate) world.set(*mate,Material::air);
            if (bedPart(target) && player.bedSpawn) {
                const auto p=*player.bedSpawn;
                const Cell base{int(std::floor(p.x)),int(p.y)-1,int(std::floor(p.z))};
                if(base==c || (mate && base==*mate)) player.bedSpawn.reset();
            }
            if (isDoor(target)) {
                const Cell other{c.x,c.y+(upperDoor(target) ? -1 : 1),c.z};
                const auto part = world.get(other);
                if (isDoor(part) && upperDoor(part) != upperDoor(target)) world.set(other,Material::air);
            }
            const Vec3 position{c.x + .5, c.y + .18, c.z + .5};
            unsigned dropOrder = 0;
            if(const auto loot=plantLoot(player,target);loot.count) player.drops.scatter(loot,position,dropOrder++);
            if(target==Material::wheatRipe) player.drops.scatter({Item::seeds,2},position,dropOrder++);
            if (station != player.stations.end()) {
                if ((station->second.kind == Material::chest || station->second.kind==Material::hopper)) {
                    for (const auto stack : station->second.chest) if (stack.count) player.drops.scatter(stack, position, dropOrder++);
                } else {
                    for (const auto stack : station->second.furnace.slots) if (stack.count) player.drops.scatter(stack, position, dropOrder++);
                }
                player.stations.erase(station);
            }
            notice.clear();
            if (!world.outdoors()) renderer.rebuild(world);
        } else {
            const auto name = block(target).name;
            char progress[120];
            std::snprintf(progress,sizeof(progress),"Mining %.*s   %.0f%%",int(name.size()),name.data(),
                std::min(100.f,100.f*player.mining->damage/required));
            notice = progress;
        }
        return;
    }

    auto material = held.material();
    const bool plug=water(world.get(hit->block)) && solid(material) ||
                    (lava(world.get(hit->block)) && (material==Material::soil || material==Material::stone || material==Material::cobblestone));
    const auto cell = plug ? hit->block : hit->adjacent;
    if(water(material) && water(world.get(hit->block)) && cell.y>hit->block.y) return;
    const auto previous = world.get(cell);
    if (torch(material) && hit->block.y==cell.y && solid(world.get(hit->block))) {
        const int direction=cell.x>hit->block.x?0:cell.x<hit->block.x?1:cell.z>hit->block.z?2:3;
        material=Material(int(permanentTorch(material)?Material::eternalWallXPos:Material::wallTorchXPos)+direction);
    } else if (torch(material) && !solid(world.get({cell.x,cell.y-1,cell.z}))) return;
    if(material==Material::sapling && world.get({cell.x,cell.y-1,cell.z})!=Material::soil &&
       world.get({cell.x,cell.y-1,cell.z})!=Material::grass) return;
    if (material==Material::bed) {
        const auto look=player.direction();
        const int direction=std::abs(look.x)>std::abs(look.z) ? (look.x>0?3:2) : (look.z>0?1:0);
        constexpr int opposite[]{1,0,3,2};
        const int across=direction<2?2:0;
        bool placed=false;
        for(const int face:{direction,opposite[direction],across,across+1})
            if(world.placeBed(cell,face,player.feet)) {placed=true;break;}
        if(!placed) { notice="Bed needs two clear, supported blocks"; return; }
        if(!player.creative) player.inventory.hotbar.consume();
        notice.clear();
        if(!world.outdoors()) renderer.rebuild(world);
        return;
    }
    const Cell upper{cell.x,cell.y+1,cell.z};
    if (material == Material::air || material==Material::fire || portalBlock(material) || (!plug && previous != Material::air && !water(previous) && previous!=Material::wildGrass)) return;
    if (material == Material::door && (world.get(upper) != Material::air ||
        !solid(world.get({cell.x,cell.y-1,cell.z})))) return;
    const auto wall=[&](int dx,int dz) { return int(solid(world.get({cell.x+dx,cell.y,cell.z+dz})))+
        int(solid(world.get({upper.x+dx,upper.y,upper.z+dz}))); };
    const int alongX=(material==Material::door || gate(material)) ? wall(1,0)+wall(-1,0) : 0;
    const int alongZ=(material==Material::door || gate(material)) ? wall(0,1)+wall(0,-1) : 0;
    const bool across=alongZ>alongX || (alongZ==alongX && std::abs(player.direction().x)>std::abs(player.direction().z));
    if (!world.set(cell,material==Material::door?doorPart(across,false,false):gate(material)&&across?Material::fenceGateAcross:material)) return;
    const bool addedUpper = material == Material::door && world.set(upper,doorPart(across,true,false));
    if (world.overlaps(player.feet) || (material == Material::door && !addedUpper)) {
        world.set(cell, previous);
        if (addedUpper) world.set(upper,Material::air);
        return;
    }
    if (material==Material::hopper) {
        auto& direction=stationAt(player.stations,cell,material).direction;
        direction={hit->block.x-cell.x,hit->block.y-cell.y,hit->block.z-cell.z};
        world.setHopperOutlet(cell,direction);
    }
    if(!player.creative) player.inventory.hotbar.consume();
    notice.clear();
    if (!world.outdoors()) renderer.rebuild(world);
}

struct View { Vec3 feet; float yaw, pitch; const char* filename; };
constexpr View interiorViews[]{
    {{20.5f,1,8.5f},0,8,"entry.png"},
    {{20.5f,1,17.f},-15,2,"causeway.png"},
    {{21.5f,1,32.f},22,5,"archive.png"},
    {{20.5f,1,42.f},0,-1,"growth.png"}
};

constexpr View outdoorViews[]{
    {{-2.5,8,.5},0,12,"spawn-tree.png"},
    {{.5,8,-.5},-18,-12,"plains.png"},
    {{4.5,8,1.5},53,-7,"shelter.png"},
    {{4.5,8,1.5},53,0,"overworld-night.png"}
};

std::filesystem::path userData() {
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (size == 0) throw std::runtime_error("Could not locate the Windows user data folder.");
    std::wstring folder(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder.data(), size);
    if (length == 0 || length >= size) throw std::runtime_error("Could not resolve the Windows user data folder.");
    folder.resize(length);
    return std::filesystem::path(folder) / "DarkCraft";
}

void loadGraphics() {
    int lighting = -1, distance = -1, jump = 0;
    std::ifstream in(userData() / "graphics.txt");
    if (in >> lighting >> distance && lighting >= 0 && lighting <= 3 && distance >= 0 && distance <= 2) {
        in >> jump;
        input.graphics = {lighting,distance,jump==1};
    }
}
void saveGraphics() {
    const auto folder = userData();
    std::filesystem::create_directories(folder);
    std::ofstream out(folder / "graphics.tmp");
    out << input.graphics.lighting << ' ' << input.graphics.distance << ' ' << int(input.graphics.autoJump) << '\n';
    out.close();
    if (!out) throw std::runtime_error("Could not save graphics options.");
    std::filesystem::rename(folder / "graphics.tmp", folder / "graphics.txt");
}

Stack readStack(std::istream& in, int version,std::unordered_map<Item,std::uint64_t>* overflow=nullptr) {
    unsigned id = 0;
    std::uint64_t count = 0;
    if (!(in >> id >> count) || count > std::numeric_limits<unsigned>::max())
        throw std::runtime_error("Invalid item record.");
    unsigned wear=0;
    if (version>=4 && !(in >> wear)) throw std::runtime_error("Invalid tool wear.");
    Stack stack{Item(id),unsigned(count),wear};
    const auto limit=stackLimit(stack.item);
    if(version<5 && overflow && stack.count>limit && limit>1 && validItem(stack.item)) {
        (*overflow)[stack.item]+=stack.count-limit;
        stack.count=limit;
    }
    if (!validStack(stack)) throw std::runtime_error("Invalid item stack.");
    return stack;
}

void loadPlayer(const std::filesystem::path& root, Player& player) {
    const auto path = root / "player.txt";
    if (!std::filesystem::exists(path)) return;
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    int version = 0, selected = 0, flashlight = 0;
    Player saved;
    if (!(in >> version >> saved.feet.x >> saved.feet.y >> saved.feet.z >>
          saved.yaw >> saved.pitch >> saved.health >> selected >> flashlight) || (version < 1 || version > 6) ||
        !std::isfinite(saved.feet.x) || !std::isfinite(saved.feet.y) || !std::isfinite(saved.feet.z) ||
        !std::isfinite(saved.yaw) || !std::isfinite(saved.pitch) || !std::isfinite(saved.health) ||
        std::abs(saved.feet.x) >= Overworld::horizontalLimit || std::abs(saved.feet.z) >= Overworld::horizontalLimit ||
        saved.feet.y < minY || saved.feet.y >= maxY || std::abs(saved.pitch) > 89 ||
        saved.health < 0 || saved.health > 100 || selected < 0 || selected >= Hotbar::slots ||
        (flashlight != 0 && flashlight != 1))
        throw std::runtime_error("Invalid player save.");
    const int slots = version == 1 ? Hotbar::slots : Inventory::slots;
    for (int i = 0; i < slots; ++i) {
        if (!saved.inventory.restore(i, readStack(in, version,&saved.overflow))) throw std::runtime_error("Invalid equipment slot.");
    }
    if (version >= 2) {
        saved.inventory.carried = readStack(in, version,&saved.overflow);
        std::size_t count = 0;
        if (!(in >> count) || count > DropField::limit) throw std::runtime_error("Invalid pickup count.");
        for (std::size_t i = 0; i < count; ++i) {
            const auto stack = readStack(in, version,&saved.overflow);
            Vec3 position{};
            int armed = 0;
            if (!(in >> position.x >> position.y >> position.z >> armed) ||
                !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
                std::abs(position.x) >= Overworld::horizontalLimit || std::abs(position.z) >= Overworld::horizontalLimit ||
                position.y < minY || position.y >= maxY || (armed != 0 && armed != 1) ||
                (stack.material()!=Material::fire && !saved.drops.spawn(stack, position, armed == 0)))
                throw std::runtime_error("Invalid world pickup.");
        }
    }
    if (version >= 3) {
        for (auto& stack : saved.station.personal) stack = readStack(in, version,&saved.overflow);
        for (auto& stack : saved.station.table) stack = readStack(in, version,&saved.overflow);
        unsigned count = 0;
        if (!(in >> count) || count > 100000) throw std::runtime_error("Invalid station count.");
        for (unsigned i = 0; i < count; ++i) {
            Cell cell{};
            int material = 0;
            if (!(in >> cell.x >> cell.y >> cell.z >> material) ||
                (material != int(Material::chest) && material != int(Material::furnace) && material!=int(Material::hopper)) ||
                cell.y < minY || cell.y >= maxY || !saved.stations.try_emplace(cell, StationState{Material(material)}).second)
                throw std::runtime_error("Invalid station position.");
            auto& entry = saved.stations.at(cell);
            if (entry.kind==Material::hopper) {
                auto& d=entry.direction;
                if (!(in>>d.x>>d.y>>d.z) || std::abs(d.x)+std::abs(d.y)+std::abs(d.z)>1 )
                    throw std::runtime_error("Invalid hopper direction.");
            }
            if (entry.kind != Material::furnace) {
                for (auto& stack : entry.chest) stack = readStack(in, version,&saved.overflow);
            } else {
                if (!(in >> entry.furnace.progress >> entry.furnace.burn) ||
                    !std::isfinite(entry.furnace.progress) || !std::isfinite(entry.furnace.burn) ||
                    entry.furnace.progress < 0 || entry.furnace.progress >= 4 ||
                    entry.furnace.burn < 0 || entry.furnace.burn > 32)
                    throw std::runtime_error("Invalid furnace time.");
                for (auto& stack : entry.furnace.slots) stack = readStack(in, version,&saved.overflow);
            }
        }
    }
    if (version>=4) {
        int hasBed=0;
        if (!(in >> hasBed) || (hasBed!=0 && hasBed!=1)) throw std::runtime_error("Invalid respawn data.");
        if (hasBed) {
            Vec3 bed{};
            if (!(in>>bed.x>>bed.y>>bed.z) || !std::isfinite(bed.x) || !std::isfinite(bed.y) || !std::isfinite(bed.z) ||
                std::abs(bed.x)>=Overworld::horizontalLimit || std::abs(bed.z)>=Overworld::horizontalLimit ||
                bed.y<minY || bed.y>maxY) throw std::runtime_error("Invalid bed location.");
            saved.bedSpawn=bed;
        }
    }
    if(version>=5) {
        unsigned types=0;
        if(!(in>>types) || types>255) throw std::runtime_error("Invalid recovered inventory.");
        for(unsigned i=0;i<types;++i) {
            unsigned id=0;
            std::uint64_t amount=0;
            if(!(in>>id>>amount) || id>255 || !validItem(Item(id)) || !amount ||
                !saved.overflow.emplace(Item(id),amount).second)
                throw std::runtime_error("Invalid recovered stack.");
        }
    }
    if(version>=6) {
        unsigned count=0;
        if(!(in>>count) || count>Livestock::capacity) throw std::runtime_error("Invalid livestock count.");
        std::array<bool,Livestock::capacity> seen{};
        for(unsigned n=0;n<count;++n) {
            unsigned index=0;
            Animal animal;
            Vec3 position;
            if(!(in>>index>>animal.sheep>>animal.chicken>>position.x>>position.y>>position.z
                   >>animal.health>>animal.growth>>animal.love>>animal.cooldown>>animal.woolRegrow) ||
               index>=Livestock::capacity || seen[index] || !std::isfinite(position.x) || !std::isfinite(position.y) ||
               !std::isfinite(position.z) || std::abs(position.x)>=Overworld::horizontalLimit ||
               std::abs(position.z)>=Overworld::horizontalLimit || position.y<minY || position.y>=maxY ||
               !(animal.health>0 && animal.health<=10 && animal.growth>=0 && animal.growth<=300 &&
                 animal.love>=0 && animal.love<=45 && animal.cooldown>=0 && animal.cooldown<=60 &&
                 animal.woolRegrow>=0 && animal.woolRegrow<=60))
                throw std::runtime_error("Invalid saved livestock.");
            animal.feet=position;animal.managed=true;
            seen[index]=true;saved.livestock.animals[index]=animal;
        }
    }
    saved.inventory.hotbar.select(selected);
    player = std::move(saved);
    input.selected = selected;
    input.flashlight = flashlight != 0;
}

void savePlayer(const std::filesystem::path& root, const Player& player) {
    const auto temporary = root / "player.tmp";
    std::ofstream out(temporary);
    out.imbue(std::locale::classic());
    out.precision(17);
    out << 6 << ' ' << player.feet.x << ' ' << player.feet.y << ' ' << player.feet.z << ' '
        << player.yaw << ' ' << player.pitch << ' ' << player.health << ' ' << player.inventory.hotbar.selected()
        << ' ' << int(input.flashlight) << '\n';
    auto writeStack = [&](Stack stack) { out << unsigned(stack.item) << ' ' << stack.count << ' ' << stack.wear << '\n'; };
    for (int i=0;i<Inventory::slots;++i) {
        const auto stack=player.inventory.at(i);
        writeStack(player.creative && i<Hotbar::slots && stack.count ? creativeStack(stack.item) : stack);
    }
    writeStack(player.inventory.infiniteCursor ? Stack{} : player.inventory.carried);
    out << player.drops.entries().size() << '\n';
    for (const auto& drop : player.drops.entries()) {
        writeStack(drop.stack);
        out << drop.position.x << ' ' << drop.position.y << ' ' << drop.position.z << ' '
            << int(drop.pickupReady) << '\n';
    }
    for (const auto stack : player.station.personal) writeStack(stack);
    for (const auto stack : player.station.table) writeStack(stack);
    out << player.stations.size() << '\n';
    for (const auto& [cell, station] : player.stations) {
        out << cell.x << ' ' << cell.y << ' ' << cell.z << ' ' << int(station.kind) << '\n';
        if (station.kind==Material::hopper)
            out << station.direction.x << ' ' << station.direction.y << ' ' << station.direction.z << '\n';
        if (station.kind != Material::furnace) {
            for (const auto stack : station.chest) writeStack(stack);
        } else {
            out << station.furnace.progress << ' ' << station.furnace.burn << '\n';
            for (const auto stack : station.furnace.slots) writeStack(stack);
        }
    }
    out << int(player.bedSpawn.has_value());
    if (player.bedSpawn) out << ' ' << player.bedSpawn->x << ' ' << player.bedSpawn->y << ' ' << player.bedSpawn->z;
    out << '\n';
    out << player.overflow.size() << '\n';
    for(const auto& [item,amount]:player.overflow) out << unsigned(item) << ' ' << amount << '\n';
    out << std::ranges::count_if(player.livestock.animals,[](const Animal& a){return a.managed && a.feet.has_value();}) << '\n';
    for(std::size_t i=0;i<player.livestock.animals.size();++i) {
        const auto& a=player.livestock.animals[i];
        if(!a.managed || !a.feet) continue;
        out<<i<<' '<<a.sheep<<' '<<a.chicken<<' '<<a.feet->x<<' '<<a.feet->y<<' '<<a.feet->z<<' '
           <<a.health<<' '<<a.growth<<' '<<a.love<<' '<<a.cooldown<<' '<<a.woolRegrow<<'\n';
    }
    out.close();
    if (!out) throw std::runtime_error("Could not write the player save.");
    std::filesystem::rename(temporary, root / "player.txt");
}

void verifyPlayerCheckpoint(const std::filesystem::path& root) {
    Player source;
    source.feet = {-2.25, 8, 5.75};
    source.inventory.hotbar.select(3);
    source.inventory.hotbar.restore(3, {Material::timber, 2});
    source.inventory.restore(Hotbar::slots, {Material::slate, 14});
    source.inventory.restore(Inventory::equipmentStart + 1, {Item::helmet, 1});
    source.inventory.carried = {Material::soil, 2};
    source.drops.spawn({Item::pick, 1}, {-2.25, 8.08, 5.75}, true);
    const Cell savedChest{-2,8,5}, savedFurnace{-1,8,5};
    stationAt(source.stations,savedChest,Material::chest).chest[39] = {Material::planks,9};
    auto& furnace = stationAt(source.stations,savedFurnace,Material::furnace).furnace;
    furnace.slots[0] = {Material::timber,2};
    furnace.progress = 2;
    furnace.burn = 12;
    source.station.personal[3] = {Item::stick,2};
    auto& lamb=source.livestock.animals[Livestock::wildCount];
    lamb.feet=Vec3{-2.5,8,6.5};
    lamb.managed=true;lamb.growth=180;lamb.woolRegrow=12;
    savePlayer(root, source);
    source.inventory.hotbar.consume();
    savePlayer(root, source);

    Player restored;
    loadPlayer(root, restored);
    const auto& savedLamb=restored.livestock.animals[Livestock::wildCount];
    if(!savedLamb.feet || savedLamb.growth!=180 || savedLamb.woolRegrow!=12)
        throw std::runtime_error("Livestock checkpoint lost a lamb.");
    input.selected = 0;
    if (restored.feet.x != source.feet.x || restored.feet.z != source.feet.z ||
        restored.inventory.hotbar.selected() != 3 || restored.inventory.hotbar.selectedStack().material() != Material::timber ||
        restored.inventory.hotbar.selectedStack().count != 1 ||
        restored.inventory.at(Hotbar::slots) != Stack{Material::slate, 14} ||
        restored.inventory.at(Inventory::equipmentStart + 1) != Stack{Item::helmet, 1} ||
        restored.inventory.carried != Stack{Material::soil, 2} || restored.drops.entries().size() != 1 ||
        restored.drops.entries()[0].stack != Stack{Item::pick, 1} || restored.drops.entries()[0].pickupReady ||
        restored.station.personal[3] != Stack{Item::stick,2} ||
        restored.stations.at(savedChest).chest[39] != Stack{Material::planks,9} ||
        restored.stations.at(savedFurnace).furnace.burn != 12)
        throw std::runtime_error("Player checkpoint did not round-trip through disk.");

    std::ofstream legacy(root / "player.txt");
    legacy << "1 .5 8 .5 0 0 100 0 1\n1 151\n";
    for (int i = 1; i < Hotbar::slots; ++i) legacy << "0 0\n";
    legacy.close();
    loadPlayer(root, restored);
    if (restored.inventory.at(0) != Stack{Material::slate,64} || restored.overflow.at(Item(Material::slate))!=87 ||
        restored.inventory.at(Hotbar::slots).count || !restored.drops.entries().empty())
        throw std::runtime_error("Legacy hotbar checkpoint failed to load.");
}

void verifyPlayControls(HWND window, World& world, SceneRenderer& renderer) {
    const Cell target{0, 9, 3}, support{0, 9, 4};
    const auto originalTarget = world.get(target), originalSupport = world.get(support);
    world.set(target, Material::limestone);
    world.set(support, Material::slate);
    Player sample;
    sample.feet = {.5, 8, .5};
    std::string notice;
    for (int i=0; i<120 && world.get(target)!=Material::air; ++i) edit(world, renderer, sample, true, notice);
    if (world.get(target) != Material::air || sample.inventory.hotbar.selectedStack().count ||
        sample.drops.entries().size() != 1 || sample.drops.entries().front().stack != Stack{Material::limestone, 1})
        throw std::runtime_error("Mining failed to spawn a loose block.");
    sample.drops.tick(world, {.5, 8, 3.2}, sample.inventory, 0);
    if (!sample.drops.entries().empty() || sample.inventory.hotbar.selectedStack() != Stack{Material::limestone, 1})
        throw std::runtime_error("Walking onto the block failed to collect it.");

    SendMessageW(window, WM_KEYDOWN, '0', 0);
    if (input.selected != 9) throw std::runtime_error("Zero key did not select slot ten.");
    SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(-WHEEL_DELTA)), 0);
    if (input.selected != 0) throw std::runtime_error("Mouse wheel did not wrap to slot one.");
    sample.inventory.hotbar.select(input.selected);
    edit(world, renderer, sample, false, notice);
    if (world.get(target) != Material::limestone || sample.inventory.hotbar.selectedStack().count != 0 ||
        sample.inventory.hotbar.selectedStack().material() != Material::air)
        throw std::runtime_error("Placement failed to consume and clear the last block.");
    sample.inventory.hotbar.restore(4, {Item::pick,1});
    sample.inventory.hotbar.select(4);
    for (const auto material : {Material::stone, Material::coalOre}) {
        world.set(target, material);
        for (int hit = 0; hit < 120 && world.get(target)!=Material::air; ++hit) edit(world, renderer, sample, true, notice);
    }
    if (sample.drops.entries().size() != 2 ||
        sample.drops.entries()[0].stack != Stack{Material::cobblestone, 1} ||
        sample.drops.entries()[1].stack != Stack{Item::coal, 1})
        throw std::runtime_error("Stone or coal ore produced the wrong pickup.");
    sample.drops.tick(world, {.5, 8, 3.2}, sample.inventory, 0);
    sample.inventory.hotbar.select(1);
    edit(world, renderer, sample, false, notice);
    if (world.get(target) != Material::air || sample.inventory.hotbar.selectedStack() != Stack{Item::coal, 1})
        throw std::runtime_error("Coal could be placed as a block.");
    const Cell farTarget{0, 51, 9};
    const auto farOriginal = world.get(farTarget);
    sample.feet = {.5, 50, .5};
    world.set(farTarget, Material::limestone);
    sample.inventory.hotbar.select(0);
    edit(world, renderer, sample, false, notice);
    if (world.get({0, 51, 8}) != Material::air)
        throw std::runtime_error("Extended mining reach also extended placement.");
    for (int i=0; i<120 && world.get(farTarget)!=Material::air; ++i) edit(world, renderer, sample, true, notice);
    if (world.get(farTarget) != Material::air || sample.drops.entries().size() != 1)
        throw std::runtime_error("Mining failed at 8.5 blocks.");
    world.set(farTarget, farOriginal);
    world.set(target, originalTarget);
    world.set(support, originalSupport);
}

void applyCreativeToggle(HWND window,Player& player,std::string& notice) {
    if(std::exchange(input.creativeToggle,false)) {
        if(input.inventoryOpen) toggleInventory(window);
        input.menuClicks.clear();
        input.flyToggle=false;
        input.lastJumpPress={};
        input.catalogPage=0;
        input.catalogQuery.clear();
        player.setCreative(!player.creative);
        notice=player.creative?"Creative mode":"Survival mode";
    }
}

void applyMenuInput(InventoryMenu& menu, const InventoryLayout& layout, Player& player, std::string& notice) {
    StationInventory adapter(player.inventory, player.station, player.stations,player.creative);
    auto matches=player.creative?creativeMatches(input.catalogQuery):std::vector<Item>{};
    CreativeInventory catalog(player.inventory,input.catalogPage,matches);
    const bool browse=player.creative && player.station.kind==Material::air;
    for(const auto& click:input.menuClicks) {
        if(browse) {
            if(layout.clearSearch.hit(click.x,click.y)) {
                if(click.button==MenuButton::leftDown) {
                    input.catalogQuery.clear();
                    input.catalogPage=0;
                    matches=creativeMatches(input.catalogQuery);
                    catalog.page=0;
                    menu.cancelGesture();
                }
                continue;
            }
            const int delta=layout.nextPage.hit(click.x,click.y)?1:
                            layout.previousPage.hit(click.x,click.y)?-1:0;
            if(delta) {
                if(click.button==MenuButton::leftDown) {
                    input.catalogPage=std::clamp(input.catalogPage+delta,0,creativePageCount(matches)-1);
                    catalog.page=input.catalogPage;
                    menu.cancelGesture();
                }
                continue;
            }
            menu.action(click.button,click.x,click.y,layout,catalog,player.drops,player.feet);
        } else if(!menu.action(click.button,click.x,click.y,layout,adapter,player.drops,player.feet))
            notice="Too many loose items";
    }
    input.menuClicks.clear();
    if (input.endMenu) {
        menu.cancelGesture();
        if (player.station.kind==Material::chest) play(Sound::chestClose);
        adapter.cancelTemplate();
        player.inventory.collect(player.inventory.carried);
        if (player.station.kind == Material::air || player.station.kind == Material::craftingTable)
            for (auto& stack : player.station.grid()) player.inventory.collect(stack);
        player.station.kind = Material::air;
        player.station.paired = std::nullopt;
        input.endMenu = false;
    }
}

void verifyInventoryWindow(HWND window) {
    Player sample;
    sample.inventory.restore(0, {Material::slate, 9});
    InventoryMenu menu;
    const InventoryLayout layout(1920, 1080);
    std::string notice;
    auto click = [&](UINT message, int index) {
        const auto r = layout.slots[index];
        SendMessageW(window, message, 0, MAKELPARAM(r.x + 4, r.y + 4));
    };
    SendMessageW(window, WM_KEYDOWN, VK_TAB, 0);
    if (!input.inventoryOpen) throw std::runtime_error("Tab did not open inventory.");
    click(WM_LBUTTONDOWN, 0);
    click(WM_LBUTTONUP, Hotbar::slots);
    click(WM_RBUTTONDOWN, Hotbar::slots);
    click(WM_RBUTTONUP, Hotbar::slots);
    click(WM_RBUTTONDOWN, 1);
    click(WM_RBUTTONUP, 1);
    SendMessageW(window, WM_LBUTTONDOWN, 0, MAKELPARAM(10, 10));
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
    applyMenuInput(menu, layout, sample, notice);
    if (sample.inventory.at(Hotbar::slots) != Stack{Material::slate, 4} ||
        sample.inventory.at(1) != Stack{Material::slate, 1} || sample.inventory.at(0).count ||
        sample.inventory.carried.count || sample.drops.entries().size() != 1 ||
        sample.drops.entries().front().stack != Stack{Material::slate, 4})
        throw std::runtime_error("Inventory drag, split, placement or discard failed.");
    const int first = Hotbar::slots + Inventory::columns;
    sample.inventory.restore(first, {Material::slate, 5});
    sample.inventory.restore(first + 4, {Material::slate, 1});
    click(WM_LBUTTONDOWN, first);
    click(WM_LBUTTONUP, first);
    click(WM_RBUTTONDOWN, first);
    const auto edge = layout.slots[first + 4];
    SendMessageW(window, WM_MOUSEMOVE, MK_RBUTTON, MAKELPARAM(edge.x + 4, edge.y + 4));
    click(WM_RBUTTONUP, first + 4);
    applyMenuInput(menu, layout, sample, notice);
    for (int i = 0; i < 5; ++i)
        if (sample.inventory.at(first + i) != Stack{Material::slate, unsigned(i == 4 ? 2 : 1)})
            throw std::runtime_error("Right-drag did not distribute exactly one per crossed slot.");
    if (sample.inventory.carried.count) throw std::runtime_error("Right-drag left a stack on the cursor.");
    SendMessageW(window, WM_KEYDOWN, VK_TAB, 0);
    applyMenuInput(menu, layout, sample, notice);
    if (input.inventoryOpen) throw std::runtime_error("Tab did not close inventory.");
}

bool spillPlayer(Player& player) {
    std::vector<Stack> items;
    auto add = [&](Stack stack) { if (stack.count) items.push_back(stack); };
    for (int i=0;i<Inventory::slots;++i) add(player.inventory.at(i));
    add(player.inventory.carried);
    for (auto stack : player.station.personal) add(stack);
    for (auto stack : player.station.table) add(stack);
    if (player.drops.entries().size()+items.size()>DropField::limit) return false;
    unsigned order=0;
    for (auto stack : items) player.drops.scatter(stack,player.feet+Vec3{0,.2,0},order++,true);
    player.inventory = {};
    player.station = {};
    return true;
}

void verifyCreativeInterface(HWND window,World& world,SceneRenderer& renderer) {
    {
        Player archer;
        const Cell target{0,51,4};
        const auto before=world.get(target);
        world.set(target,Material::stone);
        fireArrow(archer,{.5,51.78,.5},{0,0,1},20,false);
        for(int n=0;n<60;++n) tickArrows(world,archer,step);
        if(archer.arrows.size()!=1 || !archer.arrows.front().embedded ||
           world.state(target).health>=block(Material::stone).maxHealth ||
           archer.arrows.front().position.y>=51.78)
            throw std::runtime_error("An arrow did not arc, embed and damage its target.");
        world.set(target,Material::air);
        world.set(target,before);
    }
    {
        constexpr Cell lower{0,50,2},upper{0,51,2};
        const auto oldLower=world.get(lower),oldUpper=world.get(upper);
        world.set(lower,Material::stone);
        world.set(upper,Material::stone);
        const Cell fuseFloor{0,49,1};
        const auto oldFuseFloor=world.get(fuseFloor);
        world.set(fuseFloor,Material::stone);
        Combat griefer(Hostile::griefer);
        griefer.enemy=Vec3{.5,50,1.5};
        float health=100;
        griefer.tick(world,{.5,50,3.5},false,step,health);
        if(griefer.exploded) throw std::runtime_error("Griefer exploded through full cover.");
        world.set(lower,Material::air);
        world.set(upper,Material::air);
        griefer.enemy=Vec3{.5,50,1.5};
        griefer.tick(world,{.5,50,3.5},false,step,health);
        if(griefer.exploded || griefer.charge<=0) throw std::runtime_error("Griefer did not start its fuse.");
        griefer.tick(world,{.5,50,7.5},false,step,health);
        if(griefer.charge!=0) throw std::runtime_error("Escaping did not reset the griefer fuse.");
        griefer.enemy=Vec3{.5,50,1.5};
        for(int i=0;i<150 && !griefer.exploded;++i) griefer.tick(world,{.5,50,3.5},false,step,health);
        if(!griefer.exploded) throw std::runtime_error("Griefer fuse did not detonate.");
        world.set(fuseFloor,oldFuseFloor);
        Combat killed(Hostile::griefer);
        killed.enemy=Vec3{.5,50,1.5};
        killed.hurt(100,{0,0,1});
        if(killed.lootReady) throw std::runtime_error("A killed griefer dropped loot.");
        Combat skeleton(Hostile::skeleton);
        skeleton.enemy=Vec3{.5,50,1.5};
        skeleton.tick(world,{.5,50,5.5},false,step,health);
        if(!skeleton.fired) throw std::runtime_error("Skeleton did not fire at an exposed target.");
        const Cell roof{0,53,1};
        const auto oldRoof=world.get(roof);
        world.set(roof,Material::stone);
        if(directSun(world,{.5,50,1.5})) throw std::runtime_error("Roof failed to shade a mob.");
        world.set(roof,Material::air);
        if(!directSun(world,{.5,50,1.5})) throw std::runtime_error("Open sky failed to illuminate a mob.");
        world.set(roof,oldRoof);
        world.set(lower,oldLower);
        world.set(upper,oldUpper);
    }
    {
        World crater;
        Player builder;
        builder.creative=true;
        const Cell c{20,3,9};
        crater.set(c,Material::stone);
        blast(crater,builder,{20.5,3,8.5});
        if(crater.get(c)!=Material::air || builder.health!=100)
            throw std::runtime_error("Explosion did not remove a nearby block safely.");
    }
    const auto savedInput=input;
    Player player;
    player.feet={.5,50,.5};
    player.inventory.restore(1,{Item::pick,1,durability(Item::pick)-1});
    player.inventory.restore(Hotbar::slots,{Material::timber,7});
    InventoryMenu menu;
    std::string notice;
    SendMessageW(window,WM_KEYDOWN,VK_F4,0);
    applyCreativeToggle(window,player,notice);
    if(!player.creative || player.health!=100) throw std::runtime_error("F4 did not enable creative mode.");
    SendMessageW(window,WM_KEYDOWN,VK_TAB,0);
    const InventoryLayout catalogLayout(1920,1080,creativePageSize,10,true);
    const auto from=catalogLayout.slots[Inventory::slots];
    const auto to=catalogLayout.slots[0];
    SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM(from.x+3,from.y+3));
    SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(to.x+3,to.y+3));
    applyMenuInput(menu,catalogLayout,player,notice);
    if(player.inventory.at(0)!=creativeStack(creativeCatalog().front()) || player.inventory.carried.count)
        throw std::runtime_error("Creative catalog failed to drag a stack to the hotbar.");
    const auto next=catalogLayout.nextPage;
    SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM(next.x+3,next.y+3));
    SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(next.x+3,next.y+3));
    applyMenuInput(menu,catalogLayout,player,notice);
    if(input.catalogPage!=1) throw std::runtime_error("Creative catalog failed to change pages.");
    input.catalogQuery="timber";
    const auto clear=catalogLayout.clearSearch;
    SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM(clear.x+3,clear.y+3));
    SendMessageW(window,WM_LBUTTONUP,0,MAKELPARAM(clear.x+3,clear.y+3));
    applyMenuInput(menu,catalogLayout,player,notice);
    if(!input.catalogQuery.empty() || input.catalogPage!=0)
        throw std::runtime_error("Creative search did not clear and reset pagination.");
    SendMessageW(window,WM_KEYDOWN,VK_TAB,0);
    applyMenuInput(menu,catalogLayout,player,notice);

    const Cell wall{0,51,3}, placed{0,51,2};
    const auto oldWall=world.get(wall), oldPlaced=world.get(placed);
    world.set(wall,Material::stone);
    world.set(placed,Material::air);
    player.inventory.restore(0,{Material::timber,1});
    edit(world,renderer,player,false,notice);
    if(world.get(placed)!=Material::timber || player.inventory.at(0).count!=1)
        throw std::runtime_error("Creative placement consumed a block.");
    world.set(placed,oldPlaced);
    world.set(wall,oldWall);
    player.inventory.hotbar.select(1);
    player.wearTool();
    if(player.inventory.at(1).wear!=durability(Item::pick)-1)
        throw std::runtime_error("Creative mode wore a tool.");

    const Cell heat{0,50,0}, floor{0,49,0};
    const auto oldHeat=world.get(heat), oldFloor=world.get(floor);
    world.set(floor,Material::stone);
    world.set(heat,Material::lavaSource);
    player.move(world,0,0,false);
    if(player.health!=100) throw std::runtime_error("Creative mode did not prevent lava damage.");
    player.flying=true;
    player.move(world,0,0,true);
    if(player.feet.y<=50.01) throw std::runtime_error("Creative flight did not ascend.");
    SendMessageW(window,WM_KEYDOWN,VK_F4,0);
    applyCreativeToggle(window,player,notice);
    if(player.creative || player.flying || player.inventory.at(0)!=Stack{Material::timber,64} ||
       player.inventory.at(1)!=Stack{Item::pick,1,0} ||
       player.inventory.at(Hotbar::slots)!=Stack{Material::timber,7})
        throw std::runtime_error("Leaving creative did not restore finite stacks and tools.");
    player.feet={.5,50,.5};
    player.move(world,0,0,false);
    if(player.health>=100) throw std::runtime_error("Survival damage did not resume.");
    world.set(heat,oldHeat);
    world.set(floor,oldFloor);
    input=savedInput;
}

void verifySurvivalInterface(HWND window, World& world, SceneRenderer& renderer) {
    const auto original = input.graphics;
    const PauseLayout layout(1920,1080);
    auto click = [&](int i, int x=-1) {
        const auto button = layout.buttons[i];
        SendMessageW(window,WM_LBUTTONDOWN,0,MAKELPARAM(x < 0 ? button.x+180 : x,button.y+15));
        applyPauseClick(window,1920,1080);
    };
    SendMessageW(window,WM_KEYDOWN,VK_ESCAPE,0);
    click(1); click(0); click(0);
    click(2,layout.buttons[2].x+320);
    if (input.pause != PausePage::graphics || input.graphics.distance != 2 ||
        input.graphics.lighting != (original.lighting+1)%4)
        throw std::runtime_error("Graphics controls did not apply their selections.");
    for (int i=0;i<3;++i) SendMessageW(window,WM_KEYDOWN,VK_ESCAPE,0);
    input.graphics = original;
    SendMessageW(window,WM_KEYDOWN,VK_F3,0);
    if (!input.dayTest) throw std::runtime_error("F3 did not turn on the test day cycle.");
    SendMessageW(window,WM_KEYDOWN,VK_F3,0);
    if (input.dayTest) throw std::runtime_error("F3 did not restore perpetual darkness.");

    Player player;
    player.feet = {.5,50,.5};
    player.inventory.hotbar.restore(0,{Material::stone,2});
    const Cell target{0,51,3};
    const auto previous = world.get(target);
    world.set(target,Material::bed);
    player.pitch=-5;input.dayTest=true;input.daySeconds=dayDuration+15;
    if(!interact(world,renderer,player,window) || input.daySeconds!=0. || !player.sleeping ||
       daylightAt(dayDuration)!=0.f || daylightAt(0.)!=1.f)
        throw std::runtime_error("Overworld bed did not skip the night.");
    input.dayTest=false;player.sleeping=false;player.pitch=0;
    world.set(target,Material::craftingTable);
    if (!interact(world,renderer,player,window) || !input.inventoryOpen ||
        player.station.side()!=3 || world.get({0,51,2}) != Material::air ||
        player.inventory.hotbar.selectedStack().count != 2)
        throw std::runtime_error("Crafting interaction failed to take priority over placement.");
    toggleInventory(window);
    InventoryMenu menu;
    std::string notice;
    applyMenuInput(menu,InventoryLayout(1920,1080),player,notice);
    world.set(target,Material::chest);
    stationAt(player.stations,target,Material::chest).chest[0]={Material::planks,7};
    for(int i=0;i<120 && world.get(target)==Material::chest;++i)
        edit(world,renderer,player,true,notice);
    if(player.drops.entries().size()!=2 || player.drops.entries()[1].stack!=Stack{Material::planks,7} ||
       player.drops.entries()[1].speed<=0 || player.stations.contains(target))
        throw std::runtime_error("Chest contents did not spill with the chest.");
    player.inventory.restore(12,{Item::arrow,8});
    if(!spillPlayer(player) || player.inventory.at(12).count || player.drops.entries().size()!=4)
        throw std::runtime_error("Death did not clear and spill the complete inventory.");
    Player diver;
    diver.feet = {.5,50,.5};
    diver.inventory.hotbar.restore(0,{Material::stone,2});
    for (const auto fluid : {Material::waterSource, Material::lavaSource}) {
        world.set(target,fluid);
        edit(world,renderer,diver,false,notice);
        if (world.get(target)!=Material::stone)
            throw std::runtime_error("Solid placement failed to plug a fluid source.");
    }
    if (diver.inventory.hotbar.selectedStack().count)
        throw std::runtime_error("Plugging fluid sources did not consume both blocks.");

    const Cell shallow{0,50,1}, floor{0,49,1}, upper{0,51,1};
    const auto previousFloor=world.get(floor), previousWater=world.get(shallow), previousUpper=world.get(upper);
    world.set(floor,Material::stone);
    world.set(shallow,Material::water1);
    diver.feet={.5,63,1.5};
    for (int i=0;i<180;++i) diver.move(world,0,0,false);
    if (diver.feet.y>=50.09 || diver.health!=100)
        throw std::runtime_error("A long fall into shallow water caused damage.");
    world.set(shallow,Material::waterSource);
    world.set(upper,Material::waterSource);
    for (int i=0;i<36;++i) diver.move(world,0,0,true);
    const auto swimmingHeight=diver.feet.y;
    for (int i=0;i<100;++i) diver.move(world,0,0,false);
    if (swimmingHeight<=50.2 || diver.feet.y>=swimmingHeight)
        throw std::runtime_error("Swimming failed to rise and sink.");
    diver.feet={.5,49.5,1.5};
    world.set(target,Material::stone);
    edit(world,renderer,diver,true,notice);
    const auto underwaterDamage=diver.mining ? diver.mining->damage : 0.f;
    diver.mining.reset();
    world.set(upper,Material::air);
    edit(world,renderer,diver,true,notice);
    const auto dryDamage=diver.mining ? diver.mining->damage : 0.f;
    if (underwaterDamage<=0 || std::abs(dryDamage-2.f*underwaterDamage)>.01f ||
        world.state(target).health!=block(Material::stone).maxHealth)
        throw std::runtime_error("Submerged mining did not reach the target at half speed.");
    SendMessageW(window,WM_LBUTTONUP,0,0);
    updateMiningProgress(world,diver,notice);
    if(diver.mining || notice.starts_with("Mining "))
        throw std::runtime_error("Releasing mining did not clear progress.");
    edit(world,renderer,diver,true,notice);
    if(!diver.mining || std::abs(diver.mining->damage-dryDamage)>.01f)
        throw std::runtime_error("Resumed mining kept earlier damage.");
    for(int i=2;i<=3;++i) {
        input.pause=PausePage::pause;
        click(i);
        if(std::exchange(input.exit,std::nullopt)!=(i==2?SessionExit::title:SessionExit::windows))
            throw std::runtime_error("Pause menu exit targets did not differ.");
    }
    input.pause=PausePage::closed;
    world.set(floor,previousFloor);
    world.set(shallow,previousWater);
    world.set(upper,previousUpper);
    world.set(target,previous);
}

void benchmarkShelter(World& world) {
    for (int z = 3; z <= 8; ++z) {
        for (int x = 7; x <= 11; ++x) {
            world.set({x, 11, z}, Material::timber);
            world.set({x, 7, z}, Material::slate);
            for (int y = 8; y <= 10; ++y) {
                if (x != 7 && x != 11 && z != 3 && z != 8) continue;
                if (z == 3 && x == 9 && y <= 9) continue;
                world.set({x, y, z}, (x == 7 || x == 11) && (z == 3 || z == 8) ?
                    Material::timber : Material::slate);
            }
        }
    }
    world.set({8, 9, 2}, Material::ember);
}

void lightTerrainBenchmark(World& world) {
    for (const auto [x, z] : {ChunkKey{13, 14}, ChunkKey{10, 17}, ChunkKey{18, 16}}) {
        for (int y = maxY - 2; y >= minY; --y) {
            if (world.get({x, y, z}) == Material::air) continue;
            world.set({x, y + 1, z}, Material::ember);
            break;
        }
    }
}

void buildLightingLab(World& world) {
    for (int z = 3; z <= 13; ++z) {
        for (int x = 12; x <= 28; ++x) {
            world.set({x, 0, z}, Material::limestone);
            for (int y = 1; y <= 7; ++y) {
                const bool shell = x == 12 || x == 28 || z == 3 || z == 13 || y == 7;
                world.set({x, y, z}, shell ? Material::limestone : Material::air);
            }
        }
    }
    for (int y = 1; y <= 4; ++y)
        for (int z = 9; z <= 11; ++z) world.set({20, y, z}, Material::stone);
    for (int x = 21; x <= 25; ++x) {
        world.set({x, 1, 12}, Material::stone);
        world.set({x, 2, 13}, Material::timber);
    }
    world.set({18, 2, 10}, Material::ember);
    world.set({24, 2, 8}, Material::growth);
}

constexpr View lightingViews[]{
    {{20.5, 1, 5.5}, 0, 4, "lighting-lab.png"},
    {{16.5, 1, 7.5}, 28, 1, "warm-corner.png"},
    {{24.5, 1, 5.5}, -10, 5, "cyan-corner.png"},
    {{22.5, 1, 6.5}, -14, -3, "partition.png"}
};

void benchmarkWorldSystems(World& world,Player& player) {
    for(int z=-5;z<=8;++z) for(int x=-7;x<=7;++x) world.set({x,48,z},Material::stone);
    for(int z=1;z<6;++z) for(int x=-5;x<=5;++x) {
        if(x>=-1&&x<=1) continue;
        const bool boundary=z==1||z==5||x==-5||x==-2||x==2||x==5;
        world.set({x,49,z},boundary?Material::stone:Material::air);
    }
    world.set({-4,49,3},Material::waterSource);
    world.set({3,49,3},Material::lavaSource);
    world.set({4,49,3},Material::coalBlock);
    world.set({0,49,5},Material::eternalTorch);
    world.placeBed({-1,49,3},1,{.5,49.8,-4.5});
    world.set({1,49,3},Material::furnace);
    world.set({-2,49,0},Material::timber);
    world.set({2,49,0},Material::gravel);
    world.set({-1,49,0},Material::sapling);
    world.set({1,49,0},Material::wildGrass);
    player.feet={.5,49.8,-4.5};
    player.yaw=0;player.pitch=-13;
    world.set({1,49,4},Material::wetTilledSoil);
    world.set({1,50,4},Material::wheatRipe);
    world.set({2,49,-1},Material::tnt);
    world.set({-2,49,0},Material::hopper);
    world.setHopperOutlet({-2,49,0},{-1,0,0});
    player.livestock.animals[2].feet=Vec3{-.5,49,1};
    player.livestock.animals[0].feet=Vec3{-3.2,49,-1.3};
    player.livestock.animals[1].feet=Vec3{3.2,49,-.6};
    player.livestock.animals[1].love=30;
    player.livestock.animals[0].woolRegrow=45;
    auto& lamb=player.livestock.animals[Livestock::wildCount];
    lamb=Animal{true,false};lamb.growth=275;lamb.feet=Vec3{-2.3,49,-.7};
    world.set({-3,49,2},Material::fence);
    world.set({-2,49,2},Material::fenceGate);
    player.inventory.hotbar.select(3);
    for(int i=0;i<15;++i) world.simulateBlocks(.15,player.feet);
}

void benchmarkDistantLight(World& world) {
    for (int x = -3; x <= 3; ++x) {
        for (int z = 17; z <= 21; ++z) world.set({x, 50, z}, Material::stone);
        for (int y = 51; y <= 54; ++y) world.set({x, y, 21}, Material::stone);
    }
    world.set({0, 51, 18}, Material::ember);
}
void benchmarkLightOccluder(World& world, bool blocked) {
    for (int x = -4; x <= 4; ++x)
        for (int y = 49; y <= 55; ++y)
            world.set({x, y, 1}, blocked ? Material::stone : Material::air);
}
bool verifyDistantPixel(int width, int height, bool visible) {
    glReadBuffer(GL_BACK);
    auto sample = [width, height](int x, int y) {
        std::array<unsigned char, 4> pixel{};
        glReadPixels(width / 2 + x, height / 2 + y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };
    auto black = [](auto pixel) { return pixel[0] <= 5 && pixel[1] <= 5 && pixel[2] <= 5; };
    int strongest=0;
    for(int x=-9;x<=9;++x) for(int y=-15;y<=3;++y) {
        if(std::abs(x)<=2 && y>=-6) continue;
        if(std::abs(y)<=1) continue;
        strongest=std::max(strongest,int(sample(x,y)[0]));
    }
    const auto litWall=sample(25,9);
    if (visible) return strongest > 28 && litWall[0] > 8 && black(sample(140,19));
    return strongest <= 5 && black(litWall);
}

bool canClearBlock(Material material=Material::ironstone) {
    World test;
    test.set({20, 1, 9}, material);
    Player player;
    for (int i = 0; i < 42; ++i) player.move(test, 1.f, 0.f, i == 0);
    return player.feet.z > 9.f && player.feet.y >= 2.f;
}

struct PortalLink { Portal overworld,sorrow; };
std::vector<PortalLink> loadLinks(const std::filesystem::path& path) {
    std::ifstream in(path);
    std::vector<PortalLink> links;
    std::string line;
    while(std::getline(in,line)) {
        if(line.find_first_not_of(" \t\r")==std::string::npos) continue;
        PortalLink entry;
        std::istringstream row(line);
        if(!(row>>entry.overworld.base.x>>entry.overworld.base.y>>entry.overworld.base.z>>entry.overworld.alongX
               >>entry.sorrow.base.x>>entry.sorrow.base.y>>entry.sorrow.base.z>>entry.sorrow.alongX))
            throw std::runtime_error("Invalid Sorrow portal registry.");
        if((row>>std::ws).peek()!=EOF) {
            if(!(row>>entry.overworld.width>>entry.overworld.height>>entry.sorrow.width>>entry.sorrow.height))
                throw std::runtime_error("Invalid Sorrow portal dimensions.");
            if((row>>std::ws).peek()!=EOF &&
               (!(row>>entry.overworld.flat>>entry.sorrow.flat) || (row>>std::ws).peek()!=EOF))
                throw std::runtime_error("Invalid Sorrow portal plane.");
        }
        const auto valid=[](Portal p) {
            return std::abs(double(p.base.x))<Overworld::horizontalLimit-8 &&
                   std::abs(double(p.base.z))<Overworld::horizontalLimit-8 &&
                   p.width>=4 && p.height>=4 && std::max(p.width,p.height)>=5 &&
                   double(p.base.x)+(p.alongX || p.flat ? p.width : 0)<=Overworld::horizontalLimit &&
                   double(p.base.z)+(p.flat ? p.height : !p.alongX ? p.width : 0)<=Overworld::horizontalLimit &&
                   p.base.y>=minY && p.base.y+double(p.flat?1:p.height)<=maxY;
        };
        if(!valid(entry.overworld) || !valid(entry.sorrow) || links.size()>=16384)
            throw std::runtime_error("Invalid Sorrow portal registry.");
        links.push_back(entry);
    }

    return links;
}
void saveLinks(const std::filesystem::path& path,const std::vector<PortalLink>& links) {
    auto temp=path;temp+=".tmp";
    std::ofstream out(temp);
    const auto write=[&](Portal p){out<<p.base.x<<' '<<p.base.y<<' '<<p.base.z<<' '<<p.alongX<<' ';};
    for(const auto& entry:links) {write(entry.overworld);write(entry.sorrow);out<<entry.overworld.width<<' '<<entry.overworld.height<<' '<<entry.sorrow.width<<' '<<entry.sorrow.height<<' '<<entry.overworld.flat<<' '<<entry.sorrow.flat<<'\n';}
    out.close();
    if(!out) throw std::runtime_error("Could not save Sorrow portal links.");
    std::filesystem::rename(temp,path);
}
std::filesystem::path realmRoot(const std::filesystem::path& root,Dimension dimension) {
    return dimension==Dimension::sorrow?root/"sorrow":root;
}
Vec3 portalExit(Portal p) {
    const auto e=p.flat?p.cell(1,0,1):p.cell(1,1,1);
    return {e.x+.5,double(e.y),e.z+.5};
}
bool loadArrival(World& world,Vec3 feet) {
    const auto x=int(std::floor(feet.x)),z=int(std::floor(feet.z));
    const auto deadline=Clock::now()+std::chrono::seconds(5);
    do {
        world.stream(feet);
        bool ready=true;
        const auto low=chunkAt(x-5,z-5), high=chunkAt(x+5,z+5);
        for(int cz=low.z;cz<=high.z;++cz) for(int cx=low.x;cx<=high.x;++cx)
            ready &= world.loaded({cx,cz});
        if(ready) return true;
        Sleep(1);
    } while(Clock::now()<deadline);
    return false;
}
std::vector<Vec3> oceanFish(const World& world,Vec3 feet,float seconds) {
    std::vector<Vec3> result;
    if(!world.outdoors() || feet.y>15 || feet.y<-30) return result;
    const auto center=chunkAt(int(std::floor(feet.x)),int(std::floor(feet.z)));
    for(int dz=-2;dz<=2;++dz) for(int dx=-2;dx<=2;++dx) {
        const ChunkKey chunk{center.x+dx,center.z+dz};
        if(!world.loaded(chunk)) continue;
        const auto hash=ChunkHash{}(chunk);
        if(hash%3==0) continue;
        const double x=chunk.x*chunkSize+4+std::sin(seconds*.7+hash%43)*2.6;
        const double z=chunk.z*chunkSize+4+std::cos(seconds*.7+hash%43)*2.6;
        const double y=-1.4-double(hash%6)*.40+std::sin(seconds*.45+hash%23)*.29;
        if(world.waterAt({x,y,z}) && world.waterAt({x,y-.8,z}) &&
           world.get({int(std::floor(x)),0,int(std::floor(z))})==Material::waterSource)
            result.push_back({x,y,z});
    }
    return result;
}

int run(HINSTANCE instance, bool benchmark, bool interior, bool lightingLab, const std::filesystem::path& output,
        const std::optional<WorldChoice>& choice = std::nullopt) {
    input = {};
    const auto seed=choice ? choice->seed : World::defaultSeed;
    if (!benchmark) loadGraphics();
    if(benchmark && (!canClearBlock() || canClearBlock(Material::fence) || canClearBlock(Material::fenceGate)))
        throw std::runtime_error("Jump height or fence clearance failed.");
    Window window;
    window.open(instance, benchmark);
    if (benchmark) {verifyInventoryWindow(window.handle);verifyControllerWindow(window.handle);}
    std::filesystem::path root;
    std::optional<WorldLock> saveLock;
    if (!interior) {
        root = benchmark ? output.parent_path() / "benchmark-world" :
            choice->path;
        saveLock.emplace(root);
    }
    Dimension dimension=Dimension::overworld;
    if(!interior && !benchmark) {
        std::ifstream marker(root/"realm.txt");
        int tag=0;
        if(marker>>tag && tag==1) dimension=Dimension::sorrow;
    }
    auto currentRoot=realmRoot(root,dimension);
    auto links=(!interior&&!benchmark)?loadLinks(root/"portals.txt"):std::vector<PortalLink>{};
    auto worldStorage=interior?std::make_unique<World>():std::make_unique<World>(currentRoot,seed,dimension);
    auto& world = *worldStorage;
    Player player;
    const auto site=benchmark ? ChunkKey{} : spawnSite(seed);
    const Vec3 spawn{site.x+.5,surfaceAt(seed,site.x,site.z)+1.,site.z+.5};
    if (world.outdoors()) {
        player.feet = spawn;
        player.yaw = -22;
        player.pitch = -8;
    }
    if (lightingLab) {
        buildLightingLab(world);
        player.feet = lightingViews[0].feet;
        player.yaw = lightingViews[0].yaw;
        player.pitch = lightingViews[0].pitch;
        input.flashlight = false;
    }
    SceneRenderer renderer;
    renderer.loadEntityTextures(gameAssets()/"entities");
    renderer.setLighting(world, input.graphics.lighting);
    renderer.rebuild(world);
    if (benchmark && world.outdoors()) {
        const auto deadline = Clock::now() + std::chrono::seconds(20);
        while (world.activeCount() < Overworld::windowSize * Overworld::windowSize) {
            if (Clock::now() >= deadline) throw std::runtime_error("Benchmark chunks did not load in time.");
            world.stream(player.feet);
            renderer.update(world, player.eye(), world.takeMeshChanges());
            Sleep(1);
        }
        benchmarkLightOccluder(world, false);
        verifyPlayerCheckpoint(root);
        verifyPlayControls(window.handle, world, renderer);
        verifySurvivalInterface(window.handle,world,renderer);
        verifyCreativeInterface(window.handle,world,renderer);
        benchmarkShelter(world);
        lightTerrainBenchmark(world);
        renderer.update(world, player.eye(), world.takeMeshChanges());
    }
    const auto& views = lightingLab ? lightingViews : (interior ? interiorViews : outdoorViews);
    double labRebuildMs = 0;
    if (benchmark && lightingLab) {
        const auto start = Clock::now();
        for (int i = 0; i < 8; ++i) renderer.rebuild(world);
        labRebuildMs = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / 8;
    }
    const auto started = Clock::now();
    auto prior = started;
    float accumulator = 0, fps = 0, frameMs = 0, miningCooldown = 0, saveElapsed = 0;
    std::vector<double> frameTimes;
    frameTimes.reserve(600);
    std::size_t frame = 0, timedColumns = 0;
    double ram = memoryMiB(), timedRam = ram;
    bool captureFailed = false;
    std::string notice;
    InventoryMenu menu;
    float hopperTick=0;
    float stationTick = 0, footstep = 0, mobSound = 0, sheepSound=3, damageSound = 0;
    float monsterStep=0;
    std::array<float,Livestock::capacity> animalSteps{};
    if (benchmark || world.outdoors()) {
        for (int i = 0; i < 32; ++i) player.inventory.hotbar.add(Material::slate);
        for (int i = 0; i < 24; ++i) player.inventory.hotbar.add(Material::timber);
        for (int i = 0; i < 8; ++i) player.inventory.hotbar.add(Material::ember);
        player.inventory.hotbar.restore(3, {Item::pick, 1});
        if (!benchmark) player.inventory.hotbar.restore(4,{Item::bucket,1});
    }
    if (world.outdoors() && !benchmark) {
        loadPlayer(currentRoot, player);
        for(const auto& [cell,station]:player.stations)
            if(station.kind==Material::hopper) world.setHopperOutlet(cell,station.direction);
        input.dead=player.health<=0;
        if(input.dead) player.deathSpilled=spillPlayer(player);
    }
    if(dimension==Dimension::sorrow) player.combat=Combat(Hostile::wraith);
    Vec3 realmRespawn=dimension==Dimension::overworld?spawn:player.feet;
    std::optional<GameAudio> audio;
    if (!benchmark) { audio.emplace(gameAssets()/"audio"); gameAudio=&*audio; }
    struct ClearAudio { ~ClearAudio() {gameAudio=nullptr;} } clearAudio;
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        throw std::runtime_error("Could not initialize PNG capture.");
    struct GdiSession {
        ULONG_PTR token;
        ~GdiSession() { Gdiplus::GdiplusShutdown(token); }
    } gdi{token};

    const auto closeSession = [&](SessionExit target) {
        world.flush();
        if (world.outdoors() && !benchmark) savePlayer(currentRoot, player);
        if (!benchmark) saveGraphics();
        return benchmark ? 2 : (target==SessionExit::title ? backToTitle : 0);
    };
    float portalWait=0,portalCooldown=0;
    std::optional<Portal> realmFixture;
    std::optional<Vec3> sorrowView;
    auto changeRealm=[&](std::optional<Portal> origin)->bool {
        const auto next=dimension==Dimension::overworld?Dimension::sorrow:Dimension::overworld;
        const auto nextRoot=realmRoot(root,next);
        auto destination=std::make_unique<World>(nextRoot,seed,next);
        const auto start=origin?origin->base:Cell{int(std::floor(player.feet.x)),int(std::floor(player.feet.y)),int(std::floor(player.feet.z))};
        const auto coordinate=[&](int n) {
            constexpr double boundary=Overworld::horizontalLimit-32.;
            return int(std::floor(std::clamp(next==Dimension::sorrow?n/8.:n*8.,-boundary,boundary)));
        };
        const int x=coordinate(start.x),z=coordinate(start.z);
        const auto ground=next==Dimension::sorrow?sorrowFloor(seed,x,z):surfaceAt(seed,x,z);
        Portal target{{x,std::max(2,ground+1),z},origin?origin->alongX:true};
        bool linked=false;
        auto matching=links.end();
        if(origin) {
            matching=std::ranges::find_if(links,[&](const auto& link){
                return (dimension==Dimension::sorrow?link.sorrow:link.overworld)==*origin;
            });
            if(matching!=links.end()) {
                target=next==Dimension::sorrow?matching->sorrow:matching->overworld;
                linked=true;
            }
        }
        if(origin && !linked) {
            const auto destinationAvailable=[&](Portal candidate) {
                return std::ranges::none_of(links,[&](const auto& link) {
                    const auto p=next==Dimension::sorrow?link.sorrow:link.overworld;
                    return std::abs(p.base.x-candidate.base.x)<7 && std::abs(p.base.z-candidate.base.z)<7;
                });
            };
            bool found=destinationAvailable(target);
            for(int radius=1;!found && radius<=6;++radius)
                for(int dz=-radius;!found && dz<=radius;++dz)
                    for(int dx=-radius;!found && dx<=radius;++dx) {
                        if(std::max(std::abs(dx),std::abs(dz))!=radius) continue;
                        const auto tx=x+dx*8,tz=z+dz*8;
                        const int y=next==Dimension::sorrow?sorrowFloor(seed,tx,tz):surfaceAt(seed,tx,tz);
                        const Portal candidate{{tx,std::max(2,y+1),tz},target.alongX};
                        if(destinationAvailable(candidate)) {target=candidate;found=true;}
                    }
            if(!found) {notice="No space for a separate sister portal";return false;}
        }
        auto arrival=portalExit(target);
        if(!loadArrival(*destination,arrival)) {notice="Destination is still loading";return false;}
        Player stored;
        const auto selected=input.selected;
        const auto flashlight=input.flashlight;
        loadPlayer(nextRoot,stored);
        input.selected=selected;
        input.flashlight=flashlight;
        if(origin && (!linked || !portalFrame(*destination,target,true))) {
            buildSisterPortal(*destination,target);
            if(!linked) {
                if(links.size()>=16384) {notice="Portal registry is full";return false;}
                links.push_back(next==Dimension::sorrow?PortalLink{*origin,target}:PortalLink{target,*origin});
            }
            destination->flush();
            saveLinks(root/"portals.txt",links);
        } else if(!origin) {
            for(int y=int(arrival.y);y<maxY-2;++y) {
                arrival.y=y;
                if(!destination->overlaps(arrival) && !destination->waterAt(arrival) &&
                   destination->heatAt(arrival)==0 && destination->overlaps(arrival+Vec3{0,-.10,0})) break;
            }
            if(destination->overlaps(arrival) || !destination->overlaps(arrival+Vec3{0,-.10,0})) {
                arrival=portalExit(target);
                destination->set({int(arrival.x),int(arrival.y)-1,int(arrival.z)},Material::obsidian);
                destination->set({int(arrival.x),int(arrival.y),int(arrival.z)},Material::air);
                destination->set({int(arrival.x),int(arrival.y)+1,int(arrival.z)},Material::air);
            }
        }
        if(input.inventoryOpen) toggleInventory(window.handle);
        world.flush();
        savePlayer(currentRoot,player);
        world=std::move(*destination);
        renderer.resetWorld();
        currentRoot=nextRoot;
        dimension=next;
        player.feet=arrival;
        realmRespawn=next==Dimension::overworld?spawn:arrival;
        player.verticalSpeed=0;player.airborne=false;player.flying=false;player.knockback={};
        player.sleeping=false;player.mining.reset();player.bowCharge=0;player.arrows.clear();player.litTnt.clear();
        player.combat=Combat(dimension==Dimension::sorrow?Hostile::wraith:Hostile::brine);
        player.skeleton=Combat(Hostile::skeleton);player.griefer=Combat(Hostile::griefer);
        player.livestock=std::move(stored.livestock);
        player.station=std::move(stored.station);
        player.stations=std::move(stored.stations);
        player.drops=std::move(stored.drops);
        player.bedSpawn=stored.bedSpawn;
        for(const auto& [cell,station]:player.stations)
            if(station.kind==Material::hopper) world.setHopperOutlet(cell,station.direction);
        savePlayer(currentRoot,player);
        const auto temp=root/"realm.tmp";
        {std::ofstream out(temp);out<<int(dimension)<<'\n';out.close();
         if(!out) throw std::runtime_error("Could not save the active realm.");}
        std::filesystem::rename(temp,root/"realm.txt");
        portalCooldown=3;portalWait=0;
        notice=dimension==Dimension::sorrow?"The Sorrow":"Overworld";
        return true;
    };
    Gamepad gamepad;
    for (;;) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) return closeSession(SessionExit::windows);
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if(std::exchange(input.fullscreenToggle,false) && !benchmark) window.toggleFullscreen();
        RECT bounds{};
        GetClientRect(window.handle, &bounds);
        const int width = bounds.right, height = bounds.bottom;
        if (width < 1 || height < 1 || IsIconic(window.handle)) {
            if (benchmark) return 2;
            Sleep(20);
            prior = Clock::now();
            continue;
        }

        const auto now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - prior).count();
        prior = now;
        const auto pad=benchmark?PadState{}:gamepad.poll(GetForegroundWindow()==window.handle);
        if(!benchmark) applyController(window.handle,pad,player,width,height,std::clamp(elapsed,0.f,.05f));
        applyPauseClick(window.handle, width, height);
        if (input.exit) return closeSession(*input.exit);
        applyCreativeToggle(window.handle,player,notice);
        updateMiningProgress(world,player,notice);
        if (gameAudio) gameAudio->pause(input.pause!=PausePage::closed);
        renderer.setLighting(world, input.graphics.lighting);
        if(input.dayTest && input.pause==PausePage::closed && dimension==Dimension::overworld)
            input.daySeconds=std::fmod(input.daySeconds+std::clamp(double(elapsed),0.,1.),dayDuration+nightDuration);
        const float daylight=dimension==Dimension::overworld && input.dayTest
            ? daylightAt(input.daySeconds) : 0.f;
        if(gameAudio) gameAudio->nightDrone(world.outdoors() && dimension==Dimension::overworld && daylight==0.f && !input.dead);
        if (!benchmark || frame >= 60) {
            frameMs += (elapsed * 1000.f - frameMs) * .07f;
            if (frameMs > 0) fps = 1000.f / frameMs;
        }
        if (frame % 120 == 0) ram = memoryMiB();
        if (benchmark) {
            const auto& view = views[(frame / 150) % std::size(views)];
            player.feet = view.feet;
            player.yaw = view.yaw;
            player.pitch = view.pitch;
        } else if (!input.dead && input.pause == PausePage::closed) {
            world.stream(player.feet, input.graphics.window(daylight > 0));
            float forward = 0, sideways = 0;
            if (input.captured && !input.inventoryOpen) {
                POINT cursor{};
                GetCursorPos(&cursor);
                if(cursor.x!=input.center.x || cursor.y!=input.center.y) input.controllerGlyphs=false;
                player.yaw = std::remainder(player.yaw - (cursor.x - input.center.x) * .12f, 360.f);
                player.pitch = std::clamp(player.pitch - (cursor.y - input.center.y) * .12f, -89.f, 89.f);
                SetCursorPos(input.center.x, input.center.y);
                forward = float(pressed('W')) - float(pressed('S'));
                sideways = float(pressed('D')) - float(pressed('A'));
                if(player.sleeping && (forward||sideways||pressed(VK_SPACE))) player.sleeping=false;
            }
            if (std::exchange(input.flyToggle,false) && player.creative) {
                player.flying = !player.flying;
                player.airborne = false;
                player.verticalSpeed = 0;
            }
            const bool gamepadPlaying=pad.connected && !input.inventoryOpen;
            if(gamepadPlaying) {
                forward=std::clamp(forward+pad.move.y,-1.f,1.f);
                sideways=std::clamp(sideways+pad.move.x,-1.f,1.f);
            }
            const bool jump=(input.captured && pressed(VK_SPACE)) || (gamepadPlaying && pad.held(padA));
            const bool sprint=(input.captured && pressed(VK_SHIFT)) || (gamepadPlaying && input.padSprint);
            const bool descend=(input.captured && pressed(VK_CONTROL)) || (gamepadPlaying && pad.held(padRightStick));
            if(player.sleeping && (forward||sideways||jump)) player.sleeping=false;
            const float priorHealth=player.health;
            const auto priorEnemyHealth=player.combat.health;
            const auto priorDrops=player.drops.entries().size();
            const auto priorFeet=player.feet;
            accumulator += std::min(elapsed, .1f);
            while (accumulator >= step) {
                player.move(world, forward, sideways, !input.inventoryOpen && jump,
                            !input.inventoryOpen && sprint, input.graphics.autoJump, !input.inventoryOpen && descend);
                player.drops.tick(world, player.feet, player.inventory, step);
                tickArrows(world,player,step);
                accumulator -= step;
            }
            if (player.drops.entries().size()<priorDrops) play(Sound::pickup);
            footstep -= elapsed;
            if (footstep<=0 && !player.flying && !player.airborne &&
                std::hypot(priorFeet.x-player.feet.x,priorFeet.z-player.feet.z)>.005) {
                play(footstepSound(world,player.feet));
                footstep=sprint ? .29f : .44f;
            }
            if(!player.overflow.empty()) {
                auto pending=player.overflow.begin();
                auto stack=Stack{pending->first,unsigned(std::min<std::uint64_t>(pending->second,stackLimit(pending->first)))};
                const auto start=stack.count;
                player.inventory.collect(stack);
                pending->second-=start-stack.count;
                if(!pending->second) player.overflow.erase(pending);
            }
            player.inventory.hotbar.select(input.selected);
            miningCooldown = std::max(0.f, miningCooldown - elapsed);
            if (!input.inventoryOpen && (player.creative ? std::exchange(input.digRelease,false) : (input.dig || ((input.miningHeld || input.padMining) && miningCooldown == 0)))) {
                if (input.dig || player.swing<.11f) play(Sound::swing);
                const auto tool=player.inventory.hotbar.selectedStack().item;
                const auto aim=player.direction();
                const auto eye=player.eye();
                const bool extra=player.skeleton.attack(world,eye,aim,tool) ||
                                 player.griefer.attack(world,eye,aim,tool);
                if(extra) {play(Sound::mobHurt);player.wearTool();}
                else if (!player.combat.attack(world,eye,aim,tool)) {
                    if (player.swingCooldown>0 ||
                        !player.livestock.attack(world,player.eye(),player.direction(),3.25f,
                            attackDamage(player.inventory.hotbar.selectedStack().item),player.drops))
                        edit(world, renderer, player, true, notice);
                    else {
                        player.swingCooldown=.4f;
                        play(Sound::mobHurt);
                        player.wearTool();
                    }
                }
                else if (player.combat.health<priorEnemyHealth) {
                    play(Sound::mobHurt);
                    player.wearTool();
                }
                miningCooldown = .12f;
                if(player.swing<=0) player.swing=.26f;
            }
            const auto held=player.inventory.hotbar.selectedStack().item;
            if (!input.inventoryOpen && input.place) {
                if(input.forcePlace) edit(world,renderer,player,false,notice);
                else if (interact(world,renderer,player,window.handle,dimension)) player.bowCharge=0;
                else if(held==Item::bow) player.bowCharge=.001f;
                else edit(world,renderer,player,false,notice);
            }
            if(held==Item::bow && player.bowCharge>0 && !input.inventoryOpen && (input.rightHeld || input.padUsing))
                player.bowCharge=std::min(1.f,player.bowCharge+elapsed);
            if (std::exchange(input.bowRelease,false) || held!=Item::bow) {
                if(held==Item::bow && player.bowCharge>=.16f && (player.creative || consumeArrow(player.inventory))) {
                    const auto aim=player.direction();
                    fireArrow(player,player.eye()+aim*.35f,aim,12+22*player.bowCharge,false);
                    play(Sound::swing);
                }
                player.bowCharge=0;
            }

            const auto beforeAnimals=player.livestock.animals;
            if(dimension==Dimension::overworld) player.livestock.tick(world,player.feet,std::min(elapsed,.1f),player.drops);
            for(std::size_t i=0;i<beforeAnimals.size();++i) {
                const auto before=beforeAnimals[i].feet;
                const auto& animal=player.livestock.animals[i];
                animalSteps[i]-=elapsed;
                if(!animal.feet) continue;
                const auto at=*animal.feet;
                if(std::hypot(at.x-player.feet.x,at.z-player.feet.z)>12 || std::abs(at.y-player.feet.y)>6) continue;
                if(animal.sheep && !animal.chicken && (sheepSound-=elapsed)<=0) {play(Sound::sheep);sheepSound=7.5f;}
                if(before && animalSteps[i]<=0 && animal.motion.grounded(world,at) &&
                   std::hypot(at.x-before->x,at.z-before->z)>.002) {
                    play(footstepSound(world,at));
                    animalSteps[i]=.43f;
                }
            }
            if (player.sleeping) {
                player.health=std::min(100.f,player.health+std::min(elapsed,.1f)*100.f/30);
                if(player.health>=100) {player.sleeping=false;notice="Rested";}
            }
            player.swingCooldown=std::max(0.f,player.swingCooldown-elapsed);
            std::vector<Cell> detonations;
            for(auto& [cell,fuse]:player.litTnt)
                if((fuse-=elapsed)<=0) detonations.push_back(cell);
            std::erase_if(player.litTnt,[](const auto& entry){return entry.second<=0;});
            for(const auto c:detonations) if(world.get(c)==Material::tnt) {
                world.set(c,Material::air);blast(world,player,{c.x+.5,double(c.y),c.z+.5});play(Sound::boom);
                play(Sound::poof);
                if(!world.outdoors()) renderer.rebuild(world);
            }
            const auto priorEnemy=player.combat.enemy;
            const auto priorDeath=player.combat.deathAge;
            for(auto* actor:{&player.combat,&player.skeleton,&player.griefer}) {
                actor->tick(world,player.feet,dimension==Dimension::overworld && daylight>.12f,std::min(elapsed,.1f),player.health,player.creative);
                if(!actor->enemy) continue;
                if(actor->fired) {
                    const auto from=*actor->enemy+Vec3{0,1.15,0};
                    auto delta=player.feet+Vec3{0,1.15,0}+from*-1.f;
                    const float distance=float(length(delta));
                    delta.y+=.016*distance*distance;
                    const auto aim=delta*float(1/std::max(length(delta),.001));
                    fireArrow(player,from+aim*.46f,aim,22,true);
                    play(Sound::swing);
                }
                if(actor->exploded) {blast(world,player,*actor->enemy);play(Sound::boom);}
                if(actor->lootReady && player.drops.hasRoom()) {
                    const auto item=(actor->kind==Hostile::brine || actor->kind==Hostile::wraith)?Item::brineStone:
                        actor->kind==Hostile::skeleton?Item::bone:Item::gunpowder;
                    player.drops.scatter({item,1},*actor->enemy+Vec3{0,.22,0},0);
                    actor->lootReady=false;
                }
            }
            if(gameAudio) gameAudio->hiss(player.griefer.charge>0);
            if(priorDeath>0 && priorDeath<1.f && player.combat.deathAge>=1.f) play(Sound::poof);
            monsterStep-=elapsed;
            if(priorEnemy && player.combat.enemy && player.combat.deathAge==0 && monsterStep<=0) {
                const auto at=*player.combat.enemy;
                if(player.combat.motion.grounded(world,at) && std::hypot(at.x-priorEnemy->x,at.z-priorEnemy->z)>.002 &&
                   std::hypot(at.x-player.feet.x,at.z-player.feet.z)<13 && std::abs(at.y-player.feet.y)<7) {
                    play(footstepSound(world,at));
                    monsterStep=.36f;
                }
            }
            if(player.health<priorHealth) {
                float reduction=0;
                for(int i=Inventory::equipmentStart+1;i<Inventory::slots;++i) {
                    const auto armor=player.inventory.at(i).item;
                    if(craftedArmor(armor)) reduction+=unsigned(armor)>=250 ? .045f : .055f+float((unsigned(armor)-224)/5)*.015f;
                }
                player.health+=(priorHealth-player.health)*std::min(.65f,reduction);
            }
            damageSound-=elapsed;
            if (player.health<priorHealth && damageSound<=0) { play(Sound::playerHurt);damageSound=.35f; }
            if (player.combat.enemy && player.combat.deathAge==0 && (mobSound-=elapsed)<=0) { play(Sound::growl); mobSound=5; }
            player.knockback = player.knockback + std::exchange(player.combat.playerImpulse,Vec3{});
            if (player.health <= 0) {
                input.dead = true;
                releaseMouse();
                if (input.inventoryOpen && GetCapture()==window.handle) ReleaseCapture();
                input.inventoryOpen = false;
                input.menuClicks.clear();
                player.deathSpilled = spillPlayer(player);
            }
            player.swing = std::max(0.f, player.swing - elapsed);
            stationTick += std::min(elapsed, .1f);
            if (stationTick >= .15f) {
                updateFurnaces(world, renderer, player, stationTick);
                hopperTick+=stationTick;
                if (hopperTick>=.4f) { tickHoppers(world,player.stations,player.drops); hopperTick=0; }
                stationTick = 0;
            }
            input.dig = input.place = input.digRelease = false;
            if (world.simulateBlocks(std::min(elapsed, .15f), player.feet) && !world.outdoors()) renderer.rebuild(world);
            for(const auto& [cell,material]:world.takePlantDrops())
                if(const auto loot=plantLoot(player,material,true);loot.count)
                    player.drops.scatter(loot,{cell.x+.5,cell.y+.2,cell.z+.5},0);
            for (const auto& [cell, material] : world.takeIgnitions()) {
                if (material != Material::chest) continue;
                const auto station = player.stations.find(cell);
                if (station == player.stations.end()) continue;
                unsigned order = 0;
                for (auto& stack : station->second.chest)
                    if (stack.count && player.drops.scatter(stack,{cell.x+.5,cell.y+.2,cell.z+.5},order++))
                        stack = {};
                if (std::ranges::none_of(station->second.chest, [](Stack stack) { return stack.count != 0; }))
                    player.stations.erase(station);
            }
            saveElapsed += elapsed;
            if (saveElapsed >= .5f) {
                world.flushOne();
                saveElapsed = 0;
            }
        }
        if(!benchmark && world.outdoors() && !input.dead && input.pause==PausePage::closed) {
            portalCooldown=std::max(0.f,portalCooldown-elapsed);
            const Cell body{int(std::floor(player.feet.x)),int(std::floor(player.feet.y+.4)),int(std::floor(player.feet.z))};
            const Cell feet{body.x,int(std::floor(player.feet.y)),body.z};
            const auto portal=portalBlock(world.get(feet))?findPortal(world,feet,true):
                              portalBlock(world.get(body))?findPortal(world,body,true):std::nullopt;
            portalWait=portal?portalWait+std::min(elapsed,.1f):0.f;
            const bool travel=portal && (portal->flat || portalWait>=.85f) && portalCooldown<=0;
            if(std::exchange(input.realmToggle,false) || travel) {
                changeRealm(travel?portal:std::nullopt);
                prior=Clock::now();
            }
        }
        if (input.dead && std::exchange(input.respawnPressed,false)) {
            player.feet = player.bedSpawn.value_or(world.outdoors() ? realmRespawn
                                                                    : Vec3{20.5,1,7.5});
            player.health = 100;
            player.airborne = player.flying = player.sleeping = false;
            player.verticalSpeed = 0;
            player.knockback = {};
            player.combat=Combat();
            player.skeleton=Combat(Hostile::skeleton);
            player.griefer=Combat(Hostile::griefer);
            player.arrows.clear();
            notice = player.deathSpilled ? "Respawned" : "Respawned. Too many loose items to drop inventory.";
            input.dead = false;
            input.selected = 0;
            if (GetFocus()==window.handle) captureMouse(window.handle);
        }
        const bool realmBench=benchmark && !interior;
        if(realmBench && frame==1145) {
            std::optional<ChunkKey> shore;
            for(int z=-1024;z<=1024 && !shore;z+=32)
                for(int x=-1024;x<=1024;x+=32)
                    if(surfaceAt(seed,x,z)<-8) {shore=ChunkKey{x,z};break;}
            if(!shore) throw std::runtime_error("Ocean fixture found no deep water.");
            {
                player.feet={shore->x+.5,-4,shore->z+.5};
                player.yaw=25;player.pitch=2;
                if(!loadArrival(world,player.feet)) throw std::runtime_error("Ocean fixtures did not load.");
                if(world.get({shore->x,seaLevel,shore->z})!=Material::waterSource)
                    throw std::runtime_error("Ocean did not fill to world level zero.");
            }
        }
        if(realmBench && frame==1175) {
            Portal source{{0,54,0},true,5,6,true};
            bool found=false;
            for(int z=-24;z<=24 && !found;z+=4) for(int x=-24;x<=24;++x)
                if(sorrowFloor(seed,x,z)<-2) {source.base.x=x*8;source.base.z=z*8;found=true;break;}
            if(!loadArrival(world,portalExit(source))) throw std::runtime_error("Portal fixtures did not load.");
            buildSisterPortal(world,source);
            realmFixture=source;
            player.feet={source.base.x+2.5,source.base.y+3.,source.base.z+6.5};
            player.yaw=180;player.pitch=-56;input.flashlight=true;
            for(int i=0;i<8;++i) renderer.update(world,player.eye(),world.takeMeshChanges());
        }
        if(realmBench && frame==1176 && realmFixture) {
            const auto source=*realmFixture;
            const auto activeSource=findPortal(world,source.cell(2,2),true);
            if(activeSource!=source || !changeRealm(activeSource) || dimension!=Dimension::sorrow ||
               links.back().overworld!=source || !portalFrame(world,links.back().sorrow,true))
                throw std::runtime_error("Overworld portal did not link to the Sorrow.");
            sorrowView=player.feet+Vec3{.5,0,1};
        }
        if(realmBench && frame>=1176 && frame<1192 && sorrowView) {
            player.feet=*sorrowView;
            player.yaw=180;player.pitch=-12;input.flashlight=true;
        }
        if(realmBench && frame==1192) {
            const auto source=links.back().overworld;
            if(!changeRealm(links.back().sorrow) || dimension!=Dimension::overworld ||
                !portalFrame(world,source,true) ||
                std::abs(player.feet.x-portalExit(source).x)>.01 ||
                std::abs(player.feet.z-portalExit(source).z)>.01)
                throw std::runtime_error("Sorrow portal did not return to its linked frame.");
        }
        const bool systemsCapture=benchmark && !interior && frame==953;
        if(systemsCapture) {
            benchmarkWorldSystems(world,player);
            for(int i=0;i<40;++i) renderer.update(world,player.eye(),world.takeMeshChanges());
        }
        if (benchmark && !interior && frame == 965) benchmarkDistantLight(world);
        if (benchmark && !interior && frame == 1010) benchmarkLightOccluder(world, true);
        const bool distantCapture = benchmark && !interior && (frame == 995 || frame == 1040);
        if (distantCapture) {
            player.feet = {.5, 50, -15.5};
            player.yaw = player.pitch = 0;
        }
        renderer.update(world, player.eye(), world.takeMeshChanges());

        const bool flashlightComparison = benchmark && !lightingLab && (frame == 820 || frame == 821);
        if (flashlightComparison) {
            player.feet = interior ? Vec3{20.5, 1, 27.5} : Vec3{-2.5, 8, .5};
            player.yaw = interior ? 90.f : 0.f;
            player.pitch = interior ? 0.f : 12.f;
            if (frame == 821) SendMessageW(window.handle, WM_KEYDOWN, 'F', 0);
        }

        const bool reliefCapture = benchmark && !interior && frame == 875;
        if (reliefCapture) {
            player.feet = {17.5, surfaceAt(seed, 17, 15) + 1., 15.5};
            player.yaw = -93;
            player.pitch = 5;
        }
        const bool graphicsCapture = benchmark && !interior && frame==925;
        const bool dayCapture = benchmark && !interior && frame==945;
        const bool workbenchCapture = benchmark && !interior && frame==915;
        if (graphicsCapture) input.pause = PausePage::graphics;
        if (workbenchCapture) {
            toggleInventory(window.handle);
            player.station.kind = Material::craftingTable;
            player.station.table = {Stack{Material::planks,2},Stack{Material::planks,1},Stack{Material::planks,1},
                Stack{Material::planks,1},Stack{},Stack{Material::planks,1},
                Stack{Material::planks,1},Stack{Material::planks,1},Stack{Material::planks,1}};
        }
        if (dayCapture) {
            SendMessageW(window.handle,WM_KEYDOWN,VK_F3,0);
            player.feet = {19.5,surfaceAt(seed,19,15)+4.,15.5};
            player.yaw = -92;
            player.pitch = -4;
            const int dayWindow = input.graphics.window(true);
            const auto deadline = Clock::now() + std::chrono::seconds(20);
            while (world.activeCount() != std::size_t(dayWindow*dayWindow)) {
                if (Clock::now() > deadline) throw std::runtime_error("The extended day view did not finish loading.");
                world.stream(player.feet,dayWindow);
                renderer.update(world,player.eye(),world.takeMeshChanges());
                Sleep(1);
            }
            for (int remaining=0; remaining<9; ++remaining)
                renderer.update(world,player.eye(),world.takeMeshChanges());
        }
        const bool creativeCapture=benchmark && !interior && frame==908;
        if(creativeCapture) {
            SendMessageW(window.handle,WM_KEYDOWN,VK_F4,0);
            applyCreativeToggle(window.handle,player,notice);
            toggleInventory(window.handle);
        }
        const bool inventoryCapture = benchmark && !interior && frame == 901;
        const bool dropsCapture = benchmark && !interior && frame == 900;
        if (dropsCapture) {
            player.drops.spawn({Material::slate, 4}, {6.5, 8, 3.15});
            player.drops.spawn({Item::pick, 1}, {6.35, 8, 2.40});
            player.pitch = -24;
        }
        if (inventoryCapture) {
            const InventoryLayout layout(width,height,player.station.count(),player.station.columns());
            SendMessageW(window.handle, WM_KEYDOWN, VK_TAB, 0);
            player.station.personal[0] = {Material::timber,4};
            player.inventory.restore(Hotbar::slots, {Material::limestone, 27});
            player.inventory.restore(Hotbar::slots + 1, {Material::grass, 18});
            player.inventory.restore(Hotbar::slots + 2, {Material::leaves, 5});
            const int first = Hotbar::slots + Inventory::columns;
            player.inventory.restore(first, {Material::slate, 5});
            player.inventory.restore(first + 4, {Material::slate, 1});
            const auto start = layout.slots[first], end = layout.slots[first + 4];
            const auto from = MAKELPARAM(start.x + 4, start.y + 4);
            const auto to = MAKELPARAM(end.x + 4, end.y + 4);
            SendMessageW(window.handle, WM_LBUTTONDOWN, 0, from);
            SendMessageW(window.handle, WM_LBUTTONUP, 0, from);
            SendMessageW(window.handle, WM_RBUTTONDOWN, 0, from);
            SendMessageW(window.handle, WM_MOUSEMOVE, MK_RBUTTON, to);
            SendMessageW(window.handle, WM_RBUTTONUP, 0, to);
        }
        const bool browse=player.creative && player.station.kind==Material::air && input.inventoryOpen;
        input.searchCatalog=browse;
        const InventoryLayout layout(width,height,browse?creativePageSize:
            (input.inventoryOpen || input.endMenu ? player.station.count() : 0),browse?10:player.station.columns(),browse);
        applyMenuInput(menu, layout, player, notice);
        SidePanel side;
        if(browse) {
            const auto matches=creativeMatches(input.catalogQuery);
            side.catalog=true; side.columns=10;side.page=input.catalogPage;side.pages=creativePageCount(matches);
            side.query=input.catalogQuery;
            for(int i=side.page*creativePageSize;i<std::min(int(matches.size()),(side.page+1)*creativePageSize);++i)
                side.items.push_back(creativeStack(matches[i]));
        } else if (input.inventoryOpen) {
            StationInventory adapter(player.inventory, player.station, player.stations,player.creative);
            side.title = player.station.title();
            side.columns = player.station.columns();
            for (int i = 0; i < player.station.count(); ++i) {
                side.enabled.push_back(adapter.available(i));
                side.items.push_back(adapter.at(i));
            }
            if (player.station.kind == Material::furnace)
                side.progress = stationAt(player.stations,player.station.block,Material::furnace).furnace.progress / 4.f;
        }
        POINT cursor{};
        if (inventoryCapture) {
            const auto end = layout.slots[Hotbar::slots + Inventory::columns + 4];
            cursor = {end.x + 30, end.y + 18};
        }
        else if (input.inventoryOpen || input.pause != PausePage::closed) {
            GetCursorPos(&cursor);
            ScreenToClient(window.handle, &cursor);
        }
        const bool effectsCapture=benchmark && !interior && frame==956;
        const bool underwaterCapture=benchmark && !interior && frame==957;
        const bool deathCapture=benchmark && !interior && (frame==958||frame==959);
        if(deathCapture) {
            player.feet={.5,49.8,-1.5};player.pitch=-17;player.yaw=0;
            player.combat.enemy=Vec3{.5,49,2.6};
            player.combat.deathAge=frame==958?.65f:1.24f;
            player.combat.hitFlash=0;
        }
        if(effectsCapture) {
            player.feet={.5,49.8,-1.5};player.pitch=-17;player.yaw=0;
            player.combat.enemy=Vec3{2.,49,1.7};
            player.combat.hitFlash=.22f;
        }
        if(underwaterCapture) {
            player.feet={-3.7,47.98,3.5};player.yaw=90;player.pitch=-6;
            player.combat.enemy.reset();
        }
        constexpr const char* biomes[]{"DESERT","PLAINS","FOREST","OCEAN","TUNDRA","MOUNTAIN","ICE MOUNTAIN"};
        const int playerX = int(std::floor(player.feet.x)), playerZ = int(std::floor(player.feet.z));
        const char* location = interior ? "ARCHIVE" : dimension==Dimension::sorrow ? "THE SORROW" : biomes[int(biomeAt(seed, playerX, playerZ))];
        if (!interior && !world.loaded(chunkAt(playerX, playerZ))) location = "LOADING";
        char title[120], diagnostics[180];
        std::snprintf(title, sizeof(title), "DARKCRAFT   %s   %.0f FPS   %.2f ms", GraphicsOptions::lightingNames[input.graphics.lighting], fps, frameMs);
        std::snprintf(diagnostics, sizeof(diagnostics), "WORKING SET %.0f MiB   CHUNKS %zu   %s   SEED %u   XYZ %.1f %.1f %.1f",
                      ram, world.activeCount(), location, seed, player.feet.x, player.feet.y, player.feet.z);
        WorldEffects effects;
        if(dimension==Dimension::overworld) effects.fish=oceanFish(world,player.feet,std::chrono::duration<float>(now-started).count());
        effects.underwater=world.waterAt(player.eye());
        effects.creative=player.creative;
        effects.controllerGlyphs=input.controllerGlyphs || (benchmark && (frame==818 || inventoryCapture || graphicsCapture));
        effects.recipeSelection=inventoryCapture?0:input.recipeBrowser && input.controllerGlyphs?input.recipeIndex:-1;
        effects.recipeFeedback=input.recipeFeedback;
        effects.recipeGrid=player.station.side();
        effects.enemyDeath=player.combat.deathAge;
        if(dimension==Dimension::sorrow && player.combat.enemy) {
            effects.hostiles[2]=HostileVisual{*player.combat.enemy,Hostile::wraith,player.combat.deathAge,
                player.combat.hitFlash>0,player.combat.gait,player.combat.stride};
        }
        effects.enemyGait=player.combat.gait;
        effects.enemyStride=player.combat.stride;
        if(const auto chicken=player.livestock.animals[2].feet) {
            const auto point=*chicken+Vec3{0,.4,0};
            effects.chickenLight=.10f;
            for(const auto& lamp:world.lightsNear(chunkAt(int(std::floor(point.x)),int(std::floor(point.z))))) {
                const Vec3 delta{lamp.cell.x+.5-point.x,lamp.cell.y+.5-point.y,lamp.cell.z+.5-point.z};
                const auto distance=length(delta);
                const auto range=block(lamp.material).lightRange;
                if(distance<.001 || distance>=range) continue;
                const auto hit=world.trace(point,delta*float(1/distance),float(distance),true);
                if(!hit || hit->block==lamp.cell)
                    effects.chickenLight=std::max(effects.chickenLight,float(1-distance/range));
            }
            const auto delta=point+player.eye()*-1.f;
            const auto distance=length(delta);
            const auto aim=player.direction();
            if(input.flashlight && distance>.01 && distance<14 &&
               (delta.x*aim.x+delta.y*aim.y+delta.z*aim.z)>.82*distance &&
               !world.trace(player.eye(),delta*float(1/distance),float(distance),true))
                effects.chickenLight=std::max(effects.chickenLight,float(1-distance/16));
        }
        for(int i=0;i<2;++i) {
            const auto& actor=i==0?player.skeleton:player.griefer;
            if(actor.enemy) effects.hostiles[i]=HostileVisual{*actor.enemy,actor.kind,actor.deathAge,actor.hitFlash>0,actor.gait,actor.stride};
        }
        for(const auto& arrow:player.arrows)
            effects.arrows.emplace_back(arrow.position+arrow.direction*-.43f,arrow.position);
        if(effectsCapture) {
            effects.crack=Cell{1,49,3};
            effects.crackedMaterial=Material::furnace;
            effects.crackStage=3;
        }
        if(player.mining) {
            effects.crack=player.mining->target;
            effects.crackedMaterial=player.mining->material;
            effects.crackStage=std::clamp(int(4*player.mining->damage/block(effects.crackedMaterial).maxHealth),0,3);
        }
        const bool glitchCapture=benchmark && !interior && frame==819;
        renderer.draw(player.eye(), player.yaw, player.pitch, width, height, window.font,
                      title, notice.empty() ? diagnostics : notice.c_str(), input.detailed, input.flashlight && daylight == 0 && !dayCapture && !distantCapture, player.inventory, player.health,
                      player.drops, std::fmod(std::chrono::duration<float>(now - started).count(), 72.f), input.inventoryOpen, cursor.x, cursor.y, input.graphics, input.pause, (dayCapture || systemsCapture || effectsCapture || underwaterCapture || deathCapture || glitchCapture) ? 1.f : daylight, input.dayTest, side, player.swing / .26f, dimension==Dimension::sorrow?std::nullopt:player.combat.enemy, player.combat.hitFlash > 0, input.dead,
                      player.livestock.animals, player.bowCharge,player.sleeping,effects);

        if(glitchCapture) {
            captureFailed|=!saveFrame(output/"glitch-off.png",width,height);
            SendMessageW(window.handle,WM_KEYDOWN,VK_F9,0);
            if(!input.glitch) throw std::runtime_error("F9 did not enable glitch mode.");
        }
        if(gameAudio) gameAudio->glitchStatic(input.glitch);
        if(input.glitch) renderer.drawGlitch(width,height,glitchCapture?3.38:std::chrono::duration<double>(now-started).count());
        if(glitchCapture) {
            captureFailed|=!saveFrame(output/"glitch-on.png",width,height);
            SendMessageW(window.handle,WM_KEYDOWN,VK_F9,0);
            if(input.glitch) throw std::runtime_error("F9 did not disable glitch mode.");
        }
        if(benchmark && frame==818) captureFailed|=!saveFrame(output/"controller-glyphs.png",width,height);
        if(systemsCapture) {
            captureFailed |= !saveFrame(output/"world-systems.png",width,height);
            for(auto& animal:player.livestock.animals) animal.feet.reset();
            player.inventory.hotbar.select(0);
        }
        if(creativeCapture) {
            captureFailed|=!saveFrame(output/"creative-catalog.png",width,height);
            toggleInventory(window.handle);
            player.setCreative(false);
        }
        if(effectsCapture) captureFailed|=!saveFrame(output/"cracks-and-hit.png",width,height);
        if(underwaterCapture) captureFailed|=!saveFrame(output/"underwater.png",width,height);
        if(deathCapture) {
            captureFailed|=!saveFrame(output/(frame==958?"mob-fallen.png":"mob-smoke.png"),width,height);
            player.combat=Combat();
        }
        if(realmBench && frame==1145 && world.waterAt(player.eye()))
            captureFailed|=!saveFrame(output/"ocean.png",width,height);
        if(realmBench && frame==1175) captureFailed|=!saveFrame(output/"flat-portal.png",width,height);
        if(realmBench && frame==1188 && dimension==Dimension::sorrow)
            captureFailed|=!saveFrame(output/"sorrow.png",width,height);
        if (graphicsCapture) {
            captureFailed |= !saveFrame(output / "graphics.png",width,height);
            input.pause = PausePage::closed;
        }
        if (dayCapture) {
            captureFailed |= !saveFrame(output / "day-test.png",width,height);
            SendMessageW(window.handle,WM_KEYDOWN,VK_F3,0);
        }
        if (workbenchCapture) {
            captureFailed |= !saveFrame(output / "workbench.png",width,height);
            toggleInventory(window.handle);
        }
        if (distantCapture) {
            const bool visible = frame == 995;
            if (!verifyDistantPixel(width, height, visible))
                throw std::runtime_error(visible ? "Distant torch was not visible at 34 blocks."
                                                 : "Distant torch was visible through a solid wall.");
            captureFailed |= !saveFrame(output / (visible ? "distant-light.png" : "distant-light-occluded.png"),
                                        width, height);
        }
        if (reliefCapture) captureFailed |= !saveFrame(output / "terrain-relief.png", width, height);
        if (dropsCapture) captureFailed |= !saveFrame(output / "pickups.png", width, height);
        if (inventoryCapture) {
            captureFailed |= !saveFrame(output / "inventory.png", width, height);
            SendMessageW(window.handle, WM_KEYDOWN, VK_TAB, 0);
        }
        if (flashlightComparison) {
            captureFailed |= !saveFrame(output / (input.flashlight ? "flashlight-on.png" : "flashlight-off.png"),
                                        width, height);
            if (frame == 821) SendMessageW(window.handle, WM_KEYDOWN, 'F', 0);
        }
        if (benchmark && frame == 60) timedColumns = world.activeCount();
        if (benchmark && frame == 599) timedRam = memoryMiB();
        if (benchmark && frame >= 60 && frame < 600) frameTimes.push_back(elapsed * 1000.);
        if (benchmark && frame >= 600 && frame % 150 == 60) {
            const auto& view = views[(frame / 150) % std::size(views)];
            captureFailed |= !saveFrame(output / view.filename, width, height);
        }
        // Exercise the same key handling and PNG/JSON path without polluting the real queue.
        if (benchmark && (frame == 1170 || frame == 1171))
            SendMessageW(window.handle, WM_KEYDOWN, VK_F1, 0);
        if (input.bugCaptures) {
            --input.bugCaptures;
            const auto root = benchmark ? output.parent_path() / "bug-smoke" : output.parent_path().parent_path() / "bugs";
            if(!benchmark) {
                releaseMouse();
                if(gameAudio) gameAudio->pause(true);
            }
            notice = captureBug({player.feet, player.yaw, player.pitch, fps, frameMs, width, height, choice ? choice->path.filename().string()+(dimension==Dimension::sorrow?"/sorrow":"") : (interior ? "first-playable" : "overworld-7241"), seed}, root, benchmark?nullptr:window.handle);
            if(!benchmark) prior=Clock::now();
            if (benchmark) captureFailed |= !notice.ends_with(" captured");
        }
        if (!benchmark && input.capture) {
            const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            const auto path = output / ("frame-" + std::to_string(stamp) + ".png");
            try {
                notice = saveFrame(path, width, height) ? "PNG saved to dev/reports/manual" : "PNG capture failed";
            } catch (const std::filesystem::filesystem_error&) {
                notice = "Could not write screenshot";
            }
            input.capture = false;
        }
        SwapBuffers(window.dc);
        ++frame;
        if (benchmark && frame == 1200) {
            world.flush();
            std::ranges::sort(frameTimes);
            auto percentile = [&](double rank) { return frameTimes[std::size_t(std::ceil(rank * frameTimes.size())) - 1]; };
            const auto total = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.);
            std::ofstream result(output / "benchmark.txt");
            result << "resolution=" << width << 'x' << height << '\n'
                   << "bounce_count=" << DARKCRAFT_BOUNCES << '\n'
                   << "lab_rebuild_ms=" << labRebuildMs << '\n'
                   << "seed=" << seed << '\n'
                   << "active_chunks=" << timedColumns << '\n'
                   << "samples=" << frameTimes.size() << '\n'
                   << "average_fps=" << 1000. * frameTimes.size() / total << '\n'
                   << "p50_ms=" << percentile(.50) << '\n' << "p95_ms=" << percentile(.95) << '\n'
                   << "p99_ms=" << percentile(.99) << '\n' << "working_set_mib=" << timedRam << '\n'
                   << "gl_renderer=" << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << '\n';
            result.flush();
            return captureFailed || !result ? 3 : 0;
        }
    }
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    const bool titleSmoke = count==3 && std::wstring_view(args[1])==L"--benchmark-title";
    const auto titleOutput = titleSmoke ? std::filesystem::path(args[2]) : std::filesystem::path{};
    const bool exportContent = count==3 && std::wstring_view(args[1])==L"--export-content";
    const std::filesystem::path contentPath=exportContent ? args[2]:L"";
    const bool lightingLab = (count == 2 && std::wstring_view(args[1]) == L"--lighting-lab") ||
                             (count == 3 && std::wstring_view(args[1]) == L"--benchmark-lighting");
    const bool interior = lightingLab || (count == 2 && std::wstring_view(args[1]) == L"--interior") ||
                          (count == 3 && std::wstring_view(args[1]) == L"--benchmark-interior");
    const bool benchmark = count == 3 && (interior || std::wstring_view(args[1]) == L"--benchmark");
    const std::filesystem::path requestedOutput = benchmark ? args[2] : L"";
    if (args) LocalFree(args);
    std::filesystem::path output;
    if (exportContent) {
        try {
            Window window;
            window.open(instance,true);
            Gdiplus::GdiplusStartupInput startup;
            ULONG_PTR token=0;
            if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok) return 1;
            struct Runtime {
                ULONG_PTR token;
                ~Runtime() {Gdiplus::GdiplusShutdown(token);}
            } runtime{token};
            SceneRenderer renderer;
            renderer.exportContent(contentPath);
            return 0;
        } catch (const std::exception& error) {
            MessageBoxA(nullptr,error.what(),"DarkCraft catalog",MB_OK|MB_ICONERROR);
            return 1;
        }
    }
    try {
        if(titleSmoke) {
            output=std::filesystem::absolute(titleOutput);
            chooseWorld(instance,output/"saves",output);
            return 0;
        }
        if (benchmark) output = std::filesystem::absolute(requestedOutput);
        else {
            auto folder = std::filesystem::current_path();
            while (folder != folder.root_path() && !std::filesystem::exists(folder / "docs" / "BLUEPRINT.md"))
                folder = folder.parent_path();
            if (folder == folder.root_path()) folder = userData();
            output = folder / "dev" / "reports" / "manual";
        }
        if (benchmark || interior) return run(instance,benchmark,interior,lightingLab,output);
        const auto saves=userData()/"saves";
        while(const auto world=chooseWorld(instance,saves)) {
            const auto result=run(instance,false,false,false,output,world);
            if(result!=backToTitle) return result;
        }
        return 0;
    } catch (const std::exception& error) {
        if ((benchmark || titleSmoke) && !output.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(output, ec);
            std::ofstream(output / "error.txt") << error.what();
        } else {
            MessageBoxA(nullptr, error.what(), "DarkCraft", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
