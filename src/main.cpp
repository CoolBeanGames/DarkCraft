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

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <locale>
#include <numbers>
#include <stdexcept>
#include <string>

namespace {
using namespace darkcraft;
using Clock = std::chrono::steady_clock;
constexpr float radians = std::numbers::pi_v<float> / 180.f;
constexpr float miningReach = 9.f, placementReach = 6.f;
constexpr float step = 1.f / 120.f;

struct Player {
    Vec3 feet{20.5f, 1.f, 7.5f};
    float yaw = 0, pitch = 0, verticalSpeed = 0;
    float health = 100;
    Inventory inventory;
    DropField drops;
    StationBook stations;
    StationMenu station;
    float swing = 0;
    double fallPeak = 0;
    bool airborne = false;
    Combat combat;

    Vec3 direction() const {
        return {std::sin(yaw * radians) * std::cos(pitch * radians), std::sin(pitch * radians),
                std::cos(yaw * radians) * std::cos(pitch * radians)};
    }
    Vec3 eye() const { return feet + Vec3{0, 1.62f, 0}; }

    void move(const World& world, float forward, float sideways, bool jump) {
        const float length = std::max(1.f, std::hypot(forward, sideways));
        const float speed = 4.7f * step / length;
        const float s = std::sin(yaw * radians);
        const float c = std::cos(yaw * radians);
        for (Vec3 delta : {Vec3{(s * forward - c * sideways) * speed, 0, 0},
                           Vec3{0, 0, (c * forward + s * sideways) * speed}}) {
            if (!world.overlaps(feet + delta)) feet = feet + delta;
            else if (world.overlaps(feet + Vec3{0,-.06,0})) {
                const auto target = feet + delta;
                const auto material = world.get({int(std::floor(target.x + 9*delta.x)),int(std::floor(target.y+.1)),
                                                 int(std::floor(target.z + 9*delta.z))});
                if (stairs(material) && !world.overlaps(target+Vec3{0,.51,0})) feet = target+Vec3{0,.51,0};
            }
        }
        const Cell occupied{int(std::floor(feet.x)),int(std::floor(feet.y+.12)),int(std::floor(feet.z))};
        const bool climbing = world.get(occupied) == Material::ladder;
        if (climbing) {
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
                health = std::max(0.f, health - fallDamage(fallPeak - feet.y));
                airborne = false;
            }
            verticalSpeed = 0;
        } else {
            if (!climbing) {
                fallPeak = airborne ? std::max(fallPeak, next.y) : std::max(feet.y, next.y);
                airborne = true;
            }
            feet = next;
        }
        health = std::max(0.f, health - world.groundDamage(feet) * step);
    }
};

struct MenuClick { MenuButton button; int x, y; };

struct Input {
    bool captured = false, detailed = true, dig = false, miningHeld = false, place = false, capture = false;
    unsigned bugCaptures = 0;
    int selected = 0, wheelDelta = 0;
    bool flashlight = true, inventoryOpen = false, recapture = false, endMenu = false;
    std::vector<MenuClick> menuClicks;
    POINT center{};
    PausePage pause = PausePage::closed;
    std::optional<POINT> pauseClick;
    GraphicsOptions graphics{DARKCRAFT_BOUNCES + 1, 0};
    bool dayTest = false;
    float daySeconds = 0;
} input;

void releaseMouse() {
    if (!input.captured) return;
    input.captured = false;
    input.miningHeld = false;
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
        if (hit(2)) PostQuitMessage(0);
        break;
    case PausePage::options:
        if (hit(0)) input.pause = PausePage::graphics;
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

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CLOSE: PostQuitMessage(0); return 0;
    case WM_KILLFOCUS:
    case WM_SIZE:
    case WM_MOVE: releaseMouse(); break;
    case WM_LBUTTONDOWN:
        if (input.pause != PausePage::closed) {
            input.pauseClick = POINT{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            return 0;
        }
        if (input.inventoryOpen) {
            SetCapture(window);
            queueMenuClick(MenuButton::leftDown, lparam);
            return 0;
        }
        if (input.captured) input.dig = input.miningHeld = true;
        else captureMouse(window);
        return 0;
    case WM_RBUTTONDOWN:
        if (input.inventoryOpen) {
            SetCapture(window);
            queueMenuClick(MenuButton::rightDown, lparam);
        } else input.place = input.captured;
        return 0;
    case WM_MOUSEMOVE:
        if (input.pause == PausePage::graphics && (wparam & MK_LBUTTON)) {
            RECT bounds{};
            GetClientRect(window, &bounds);
            const auto slider = PauseLayout(bounds.right, bounds.bottom).buttons[2];
            const int x = GET_X_LPARAM(lparam), y = GET_Y_LPARAM(lparam);
            if (slider.hit(x, y)) input.pauseClick = POINT{x,y};
        }
        if (input.inventoryOpen && (wparam & MK_RBUTTON))
            queueMenuClick(MenuButton::rightMove, lparam);
        break;
    case WM_RBUTTONUP:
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
        input.miningHeld = false;
        return 0;
    case WM_MOUSEWHEEL:
        input.wheelDelta += GET_WHEEL_DELTA_WPARAM(wparam);
        input.selected = (input.selected - input.wheelDelta / WHEEL_DELTA % Hotbar::slots + Hotbar::slots) % Hotbar::slots;
        input.wheelDelta %= WHEEL_DELTA;
        return 0;
    case WM_KEYDOWN:
        if (lparam & (1L << 30)) return 0;
        if (wparam == VK_ESCAPE && !input.inventoryOpen) {
            pauseBack(window);
            return 0;
        }
        if (wparam == VK_F3) {
            input.dayTest = !input.dayTest;
            input.daySeconds = 0;
            return 0;
        }
        if (wparam == VK_F4) input.detailed = !input.detailed;
        if (input.pause != PausePage::closed && wparam != VK_F12) return 0;
        if (wparam == VK_TAB || (wparam == VK_ESCAPE && input.inventoryOpen)) {
            toggleInventory(window);
            return 0;
        }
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
        if (!RegisterClassW(&type)) throw std::runtime_error("Could not register the game window.");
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

bool interact(World& world, SceneRenderer& renderer, Player& player, HWND window) {
    const auto hit = world.trace(player.eye(), player.direction(), placementReach);
    if (!hit) return false;
    const auto cell = hit->block;
    const auto kind = world.get(cell);
    if (isDoor(kind)) {
        const bool opening = !openDoor(kind);
        const Cell bottom{cell.x,cell.y-int(upperDoor(kind)),cell.z};
        const Cell top{bottom.x,bottom.y+1,bottom.z};
        const auto oldLower = world.get(bottom), oldUpper = world.get(top);
        if (isDoor(oldLower) && !upperDoor(oldLower)) world.set(bottom,opening ? Material::doorOpen : Material::door);
        if (upperDoor(oldUpper)) world.set(top,opening ? Material::doorUpperOpen : Material::doorUpper);
        if (!opening && world.overlaps(player.feet)) {
            world.set(bottom,oldLower);
            world.set(top,oldUpper);
        }
        if (!world.outdoors()) renderer.rebuild(world);
        return true;
    }
    if (kind != Material::craftingTable && kind != Material::chest &&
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
    toggleInventory(window);
    return true;
}

void updateFurnaces(World& world, SceneRenderer& renderer, Player& player, float seconds) {
    bool changed = false;
    for (auto& [cell, station] : player.stations) {
        if (station.kind != Material::furnace ||
            (world.outdoors() && !world.loaded(chunkAt(cell.x, cell.z)))) continue;
        const auto block = world.get(cell);
        if (block != Material::furnace && block != Material::furnaceLit) continue;
        const auto glowing = station.furnace.tick(seconds);
        const auto next = glowing ? Material::furnaceLit : Material::furnace;
        if (block != next) {
            world.set(cell, next);
            changed = true;
        }
    }
    if (changed && !world.outdoors()) renderer.rebuild(world);
}

void edit(World& world, SceneRenderer& renderer, Player& player, bool dig, std::string& notice, float seconds = .12f) {
    const auto hit = world.trace(player.eye(), player.direction(), dig ? miningReach : placementReach);
    if (!hit) return;
    const auto held = player.inventory.hotbar.selectedStack();
    if (dig) {
        const auto target = world.get(hit->block);
        const float rate = miningRate(target, held.item);
        if (rate <= 0) { notice = "Coal ore needs a stone pick"; return; }
        const auto station = player.stations.find(hit->block);
        std::size_t dropCount = 1;
        if (station != player.stations.end()) {
            if (station->second.kind == Material::chest)
                dropCount += std::ranges::count_if(station->second.chest, [](Stack item) { return item.count != 0; });
            else dropCount += std::ranges::count_if(station->second.furnace.slots, [](Stack item) { return item.count != 0; });
        }
        if (player.drops.entries().size() + dropCount > DropField::limit) {
            notice = "Too many loose items";
            return;
        }
        if (world.damage(hit->block, rate * seconds)) {
            const auto c = hit->block;
            if (isDoor(target)) {
                const Cell other{c.x,c.y+(upperDoor(target) ? -1 : 1),c.z};
                const auto part = world.get(other);
                if (isDoor(part) && upperDoor(part) != upperDoor(target)) world.set(other,Material::air);
            }
            const Vec3 position{c.x + .5, c.y + .18, c.z + .5};
            player.drops.spawn({miningYield(target), 1}, position);
            if (station != player.stations.end()) {
                if (station->second.kind == Material::chest) {
                    for (const auto stack : station->second.chest) if (stack.count) player.drops.spawn(stack, position);
                } else {
                    for (const auto stack : station->second.furnace.slots) if (stack.count) player.drops.spawn(stack, position);
                }
                player.stations.erase(station);
            }
            notice.clear();
            if (!world.outdoors()) renderer.rebuild(world);
        } else {
            const auto name = block(target).name;
            char progress[120];
            std::snprintf(progress,sizeof(progress),"Mining %.*s   %.0f%%",int(name.size()),name.data(),
                (1.f-world.state(hit->block).health/block(target).maxHealth)*100.f);
            notice = progress;
        }
        return;
    }

    const auto material = held.material();
    const auto cell = hit->adjacent;
    const Cell upper{cell.x,cell.y+1,cell.z};
    if (material == Material::air || world.get(cell) != Material::air) return;
    if (material == Material::door && (world.get(upper) != Material::air ||
        !solid(world.get({cell.x,cell.y-1,cell.z})))) return;
    if (!world.set(cell,material)) return;
    const bool addedUpper = material == Material::door && world.set(upper,Material::doorUpper);
    if (world.overlaps(player.feet) || (material == Material::door && !addedUpper)) {
        world.set(cell, Material::air);
        if (addedUpper) world.set(upper,Material::air);
        return;
    }
    player.inventory.hotbar.consume();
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
    int lighting = -1, distance = -1;
    if (std::ifstream(userData() / "graphics.txt") >> lighting >> distance &&
        lighting >= 0 && lighting <= 3 && distance >= 0 && distance <= 2)
        input.graphics = {lighting,distance};
}
void saveGraphics() {
    const auto folder = userData();
    std::filesystem::create_directories(folder);
    std::ofstream out(folder / "graphics.tmp");
    out << input.graphics.lighting << ' ' << input.graphics.distance << '\n';
    out.close();
    if (!out) throw std::runtime_error("Could not save graphics options.");
    std::filesystem::rename(folder / "graphics.tmp", folder / "graphics.txt");
}

class SaveLock {
public:
    explicit SaveLock(const std::filesystem::path& root) {
        std::filesystem::create_directories(root);
        const auto path = root / L"world.lock";
        handle_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Could not open the overworld save. Close any other DarkCraft window.");
    }
    ~SaveLock() { CloseHandle(handle_); }
    SaveLock(const SaveLock&) = delete;
    SaveLock& operator=(const SaveLock&) = delete;
private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

Stack readStack(std::istream& in) {
    unsigned id = 0;
    std::uint64_t count = 0;
    if (!(in >> id >> count) || count > std::numeric_limits<unsigned>::max())
        throw std::runtime_error("Invalid item record.");
    const Stack stack{Item(id), unsigned(count)};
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
          saved.yaw >> saved.pitch >> saved.health >> selected >> flashlight) || (version < 1 || version > 3) ||
        !std::isfinite(saved.feet.x) || !std::isfinite(saved.feet.y) || !std::isfinite(saved.feet.z) ||
        !std::isfinite(saved.yaw) || !std::isfinite(saved.pitch) || !std::isfinite(saved.health) ||
        std::abs(saved.feet.x) >= Overworld::horizontalLimit || std::abs(saved.feet.z) >= Overworld::horizontalLimit ||
        saved.feet.y < minY || saved.feet.y >= maxY || std::abs(saved.pitch) > 89 ||
        saved.health < 0 || saved.health > 100 || selected < 0 || selected >= Hotbar::slots ||
        (flashlight != 0 && flashlight != 1))
        throw std::runtime_error("Invalid player save.");
    const int slots = version == 1 ? Hotbar::slots : Inventory::slots;
    for (int i = 0; i < slots; ++i) {
        if (!saved.inventory.restore(i, readStack(in))) throw std::runtime_error("Invalid equipment slot.");
    }
    if (version >= 2) {
        saved.inventory.carried = readStack(in);
        std::size_t count = 0;
        if (!(in >> count) || count > DropField::limit) throw std::runtime_error("Invalid pickup count.");
        for (std::size_t i = 0; i < count; ++i) {
            const auto stack = readStack(in);
            Vec3 position{};
            int armed = 0;
            if (!(in >> position.x >> position.y >> position.z >> armed) ||
                !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
                std::abs(position.x) >= Overworld::horizontalLimit || std::abs(position.z) >= Overworld::horizontalLimit ||
                position.y < minY || position.y >= maxY || (armed != 0 && armed != 1) ||
                !saved.drops.spawn(stack, position, armed == 0))
                throw std::runtime_error("Invalid world pickup.");
        }
    }
    if (version >= 3) {
        for (auto& stack : saved.station.personal) stack = readStack(in);
        for (auto& stack : saved.station.table) stack = readStack(in);
        unsigned count = 0;
        if (!(in >> count) || count > 100000) throw std::runtime_error("Invalid station count.");
        for (unsigned i = 0; i < count; ++i) {
            Cell cell{};
            int material = 0;
            if (!(in >> cell.x >> cell.y >> cell.z >> material) ||
                (material != int(Material::chest) && material != int(Material::furnace)) ||
                cell.y < minY || cell.y >= maxY || !saved.stations.try_emplace(cell, StationState{Material(material)}).second)
                throw std::runtime_error("Invalid station position.");
            auto& entry = saved.stations.at(cell);
            if (entry.kind == Material::chest) {
                for (auto& stack : entry.chest) stack = readStack(in);
            } else {
                if (!(in >> entry.furnace.progress >> entry.furnace.burn) ||
                    !std::isfinite(entry.furnace.progress) || !std::isfinite(entry.furnace.burn) ||
                    entry.furnace.progress < 0 || entry.furnace.progress >= 4 ||
                    entry.furnace.burn < 0 || entry.furnace.burn > 32)
                    throw std::runtime_error("Invalid furnace time.");
                for (auto& stack : entry.furnace.slots) stack = readStack(in);
            }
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
    out << 3 << ' ' << player.feet.x << ' ' << player.feet.y << ' ' << player.feet.z << ' '
        << player.yaw << ' ' << player.pitch << ' ' << player.health << ' ' << player.inventory.hotbar.selected()
        << ' ' << int(input.flashlight) << '\n';
    auto writeStack = [&](Stack stack) { out << unsigned(stack.item) << ' ' << stack.count << '\n'; };
    for (int i = 0; i < Inventory::slots; ++i) writeStack(player.inventory.at(i));
    writeStack(player.inventory.carried);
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
        if (station.kind == Material::chest) {
            for (const auto stack : station.chest) writeStack(stack);
        } else {
            out << station.furnace.progress << ' ' << station.furnace.burn << '\n';
            for (const auto stack : station.furnace.slots) writeStack(stack);
        }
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
    savePlayer(root, source);
    source.inventory.hotbar.consume();
    savePlayer(root, source);

    Player restored;
    loadPlayer(root, restored);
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
    legacy << "1 .5 8 .5 0 0 100 0 1\n1 7\n";
    for (int i = 1; i < Hotbar::slots; ++i) legacy << "0 0\n";
    legacy.close();
    loadPlayer(root, restored);
    if (restored.inventory.at(0) != Stack{Material::slate, 7} ||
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
    for (int i=0; i<24 && world.get(target)!=Material::air; ++i) edit(world, renderer, sample, true, notice);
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
        for (int hit = 0; hit < 24 && world.get(target)!=Material::air; ++hit) edit(world, renderer, sample, true, notice);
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
    for (int i=0; i<24 && world.get(farTarget)!=Material::air; ++i) edit(world, renderer, sample, true, notice);
    if (world.get(farTarget) != Material::air || sample.drops.entries().size() != 1)
        throw std::runtime_error("Mining failed at 8.5 blocks.");
    world.set(farTarget, farOriginal);
    world.set(target, originalTarget);
    world.set(support, originalSupport);
}

void applyMenuInput(InventoryMenu& menu, const InventoryLayout& layout, Player& player, std::string& notice) {
    StationInventory adapter(player.inventory, player.station, player.stations);
    for (const auto& click : input.menuClicks)
        if (!menu.action(click.button, click.x, click.y, layout, adapter, player.drops, player.feet))
            notice = "Too many loose items";
    input.menuClicks.clear();
    if (input.endMenu) {
        menu.cancelGesture();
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
    click(WM_LBUTTONDOWN, 1);
    click(WM_LBUTTONUP, 1);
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
    world.set(target,Material::craftingTable);
    if (!interact(world,renderer,player,window) || !input.inventoryOpen ||
        player.station.side()!=3 || world.get({0,51,2}) != Material::air ||
        player.inventory.hotbar.selectedStack().count != 2)
        throw std::runtime_error("Crafting interaction failed to take priority over placement.");
    toggleInventory(window);
    InventoryMenu menu;
    std::string notice;
    applyMenuInput(menu,InventoryLayout(1920,1080),player,notice);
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
    const auto lamp = sample(6, 4), litWall = sample(25, 9);
    if (visible) return lamp[0] > 30 && litWall[0] > 8 && black(sample(140, 19));
    return black(lamp) && black(litWall);
}

bool canClearBlock() {
    World test;
    test.set({20, 1, 9}, Material::ironstone);
    Player player;
    for (int i = 0; i < 42; ++i) player.move(test, 1.f, 0.f, i == 0);
    return player.feet.z > 9.f && player.feet.y >= 2.f;
}

int run(HINSTANCE instance, bool benchmark, bool interior, bool lightingLab, const std::filesystem::path& output) {
    if (!benchmark) loadGraphics();
    if (benchmark && !canClearBlock()) throw std::runtime_error("Jump could not clear a full block.");
    Window window;
    window.open(instance, benchmark);
    if (benchmark) verifyInventoryWindow(window.handle);
    std::filesystem::path root;
    std::optional<SaveLock> saveLock;
    if (!interior) {
        root = benchmark ? output.parent_path() / "benchmark-world" :
            userData() / "saves" / "overworld-7241";
        saveLock.emplace(root);
    }
    auto worldStorage = interior ? std::make_unique<World>() : std::make_unique<World>(root);
    auto& world = *worldStorage;
    Player player;
    if (world.outdoors()) {
        player.feet = {.5, surfaceAt(World::defaultSeed, 0, 0) + 1., .5};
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
    float stationTick = 0;
    if (benchmark || world.outdoors()) {
        for (int i = 0; i < 32; ++i) player.inventory.hotbar.add(Material::slate);
        for (int i = 0; i < 24; ++i) player.inventory.hotbar.add(Material::timber);
        for (int i = 0; i < 8; ++i) player.inventory.hotbar.add(Material::ember);
        player.inventory.hotbar.restore(3, {Item::pick, 1});
    }
    if (world.outdoors() && !benchmark) loadPlayer(root, player);
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &startup, nullptr) != Gdiplus::Ok)
        throw std::runtime_error("Could not initialize PNG capture.");
    struct GdiSession {
        ULONG_PTR token;
        ~GdiSession() { Gdiplus::GdiplusShutdown(token); }
    } gdi{token};

    for (;;) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                world.flush();
                if (world.outdoors() && !benchmark) savePlayer(root, player);
                if (!benchmark) saveGraphics();
                return benchmark ? 2 : 0;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        RECT bounds{};
        GetClientRect(window.handle, &bounds);
        const int width = bounds.right, height = bounds.bottom;
        if (width < 1 || height < 1 || IsIconic(window.handle)) {
            if (benchmark) return 2;
            Sleep(20);
            prior = Clock::now();
            continue;
        }

        applyPauseClick(window.handle, width, height);
        renderer.setLighting(world, input.graphics.lighting);
        const auto now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - prior).count();
        prior = now;
        if (input.dayTest && input.pause == PausePage::closed) input.daySeconds += std::min(elapsed, .1f);
        const float daylight = input.dayTest
            ? std::clamp(std::cos(input.daySeconds * (.0314159f)) * 1.45f + .12f, 0.f, 1.f) : 0.f;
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
        } else if (input.pause == PausePage::closed) {
            world.stream(player.feet, input.graphics.window(daylight > 0));
            float forward = 0, sideways = 0;
            if (input.captured && !input.inventoryOpen) {
                POINT cursor{};
                GetCursorPos(&cursor);
                player.yaw = std::remainder(player.yaw - (cursor.x - input.center.x) * .12f, 360.f);
                player.pitch = std::clamp(player.pitch - (cursor.y - input.center.y) * .12f, -89.f, 89.f);
                SetCursorPos(input.center.x, input.center.y);
                forward = float(pressed('W')) - float(pressed('S'));
                sideways = float(pressed('D')) - float(pressed('A'));
            }
            accumulator += std::min(elapsed, .1f);
            while (accumulator >= step) {
                player.move(world, forward, sideways, input.captured && !input.inventoryOpen && pressed(VK_SPACE));
                player.drops.tick(world, player.feet, player.inventory, step);
                accumulator -= step;
            }
            player.inventory.hotbar.select(input.selected);
            miningCooldown = std::max(0.f, miningCooldown - elapsed);
            if (!input.inventoryOpen && (input.dig || (input.miningHeld && miningCooldown == 0))) {
                if (!player.combat.attack(world, player.eye(), player.direction(),
                                          player.inventory.hotbar.selectedStack().item))
                    edit(world, renderer, player, true, notice);
                miningCooldown = .12f;
                player.swing = .26f;
            }
            if (!input.inventoryOpen && input.place && !interact(world, renderer, player, window.handle))
                edit(world, renderer, player, false, notice);
            player.combat.tick(world, player.feet, daylight > 0, std::min(elapsed,.1f), player.health);
            if (player.health <= 0) {
                player.feet = world.outdoors() ? Vec3{.5,surfaceAt(World::defaultSeed,0,0)+1.,.5}
                                               : Vec3{20.5,1,7.5};
                player.health = 100;
                player.airborne = false;
                player.verticalSpeed = 0;
                player.combat = {};
                notice = "Respawned";
            }
            player.swing = std::max(0.f, player.swing - elapsed);
            stationTick += std::min(elapsed, .1f);
            if (stationTick >= .15f) {
                updateFurnaces(world, renderer, player, stationTick);
                stationTick = 0;
            }
            input.dig = input.place = false;
            if (world.simulateBlocks(std::min(elapsed, .15f), player.feet) && !world.outdoors()) renderer.rebuild(world);
            saveElapsed += elapsed;
            if (saveElapsed >= .5f) {
                world.flushOne();
                saveElapsed = 0;
            }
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
            player.feet = {17.5, surfaceAt(World::defaultSeed, 17, 15) + 1., 15.5};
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
            player.feet = {19.5,surfaceAt(World::defaultSeed,19,15)+4.,15.5};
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
        const InventoryLayout layout(width,height,(input.inventoryOpen || input.endMenu) ? player.station.count() : 0,player.station.columns());
        applyMenuInput(menu, layout, player, notice);
        SidePanel side;
        if (input.inventoryOpen) {
            StationInventory adapter(player.inventory, player.station, player.stations);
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
        constexpr const char* biomes[]{"DESERT", "PLAINS", "FOREST"};
        const int playerX = int(std::floor(player.feet.x)), playerZ = int(std::floor(player.feet.z));
        const char* location = interior ? "ARCHIVE" : biomes[int(biomeAt(World::defaultSeed, playerX, playerZ))];
        if (!interior && !world.loaded(chunkAt(playerX, playerZ))) location = "LOADING";
        char title[120], diagnostics[180];
        std::snprintf(title, sizeof(title), "DARKCRAFT   %s   %.0f FPS   %.2f ms", GraphicsOptions::lightingNames[input.graphics.lighting], fps, frameMs);
        std::snprintf(diagnostics, sizeof(diagnostics), "WORKING SET %.0f MiB   CHUNKS %zu   %s   SEED %u   XYZ %.1f %.1f %.1f",
                      ram, world.activeCount(), location, World::defaultSeed, player.feet.x, player.feet.y, player.feet.z);
        renderer.draw(player.eye(), player.yaw, player.pitch, width, height, window.font,
                      title, notice.empty() ? diagnostics : notice.c_str(), input.detailed, input.flashlight && daylight == 0 && !dayCapture, player.inventory, player.health,
                      player.drops, std::fmod(std::chrono::duration<float>(now - started).count(), 72.f), input.inventoryOpen, cursor.x, cursor.y, input.graphics, input.pause, dayCapture ? 1.f : daylight, input.dayTest, side, player.swing / .26f, player.combat.enemy);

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
            notice = captureBug({player.feet, player.yaw, player.pitch, fps, frameMs, width, height, world.outdoors()}, root);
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
                   << "seed=" << World::defaultSeed << '\n'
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
    const bool lightingLab = (count == 2 && std::wstring_view(args[1]) == L"--lighting-lab") ||
                             (count == 3 && std::wstring_view(args[1]) == L"--benchmark-lighting");
    const bool interior = lightingLab || (count == 2 && std::wstring_view(args[1]) == L"--interior") ||
                          (count == 3 && std::wstring_view(args[1]) == L"--benchmark-interior");
    const bool benchmark = count == 3 && (interior || std::wstring_view(args[1]) == L"--benchmark");
    const std::filesystem::path requestedOutput = benchmark ? args[2] : L"";
    if (args) LocalFree(args);
    std::filesystem::path output;
    try {
        if (benchmark) output = std::filesystem::absolute(requestedOutput);
        else {
            auto folder = std::filesystem::current_path();
            while (folder != folder.root_path() && !std::filesystem::exists(folder / "docs" / "BLUEPRINT.md"))
                folder = folder.parent_path();
            if (folder == folder.root_path()) folder = userData();
            output = folder / "dev" / "reports" / "manual";
        }
        return run(instance, benchmark, interior, lightingLab, output);
    } catch (const std::exception& error) {
        if (benchmark && !output.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(output, ec);
            std::ofstream(output / "error.txt") << error.what();
        } else {
            MessageBoxA(nullptr, error.what(), "DarkCraft", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
