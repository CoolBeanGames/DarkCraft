#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <gl/GL.h>
#include <psapi.h>
#include <shellapi.h>

#include "render.hpp"
#include "bugs.hpp"
#include "inventory.hpp"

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
constexpr float step = 1.f / 120.f;

struct Player {
    Vec3 feet{20.5f, 1.f, 7.5f};
    float yaw = 0, pitch = 0, verticalSpeed = 0;
    float health = 100;
    Hotbar hotbar;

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
        }
        if (jump && world.overlaps(feet + Vec3{0, -.06f, 0})) verticalSpeed = 6.25f;
        verticalSpeed = std::max(-18.f, verticalSpeed - 17.f * step);
        const auto next = feet + Vec3{0, verticalSpeed * step, 0};
        if (world.overlaps(next)) verticalSpeed = 0;
        else feet = next;
        health = std::max(0.f, health - world.groundDamage(feet) * step);
    }
};

struct Input {
    bool captured = false, detailed = true, dig = false, miningHeld = false, place = false, capture = false;
    unsigned bugCaptures = 0;
    int selected = 0, wheelDelta = 0;
    bool flashlight = true;
    POINT center{};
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

LRESULT CALLBACK windowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CLOSE: PostQuitMessage(0); return 0;
    case WM_KILLFOCUS:
    case WM_SIZE:
    case WM_MOVE: releaseMouse(); break;
    case WM_LBUTTONDOWN:
        if (input.captured) input.dig = input.miningHeld = true;
        else captureMouse(window);
        return 0;
    case WM_RBUTTONDOWN: input.place = input.captured; return 0;
    case WM_LBUTTONUP: input.miningHeld = false; return 0;
    case WM_MOUSEWHEEL:
        input.wheelDelta += GET_WHEEL_DELTA_WPARAM(wparam);
        input.selected = (input.selected - input.wheelDelta / WHEEL_DELTA % Hotbar::slots + Hotbar::slots) % Hotbar::slots;
        input.wheelDelta %= WHEEL_DELTA;
        return 0;
    case WM_KEYDOWN:
        if (lparam & (1L << 30)) return 0;
        if (wparam == VK_ESCAPE) releaseMouse();
        if (wparam >= '0' && wparam <= '9')
            input.selected = wparam == '0' ? 9 : int(wparam - '1');
        if (wparam >= VK_NUMPAD0 && wparam <= VK_NUMPAD9)
            input.selected = wparam == VK_NUMPAD0 ? 9 : int(wparam - VK_NUMPAD1);
        if (wparam == 'F') input.flashlight = !input.flashlight;
        if (wparam == VK_F3) input.detailed = !input.detailed;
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

void edit(World& world, SceneRenderer& renderer, Player& player, bool dig, std::string& notice) {
    const auto hit = world.trace(player.eye(), player.direction(), 6.f);
    if (!hit) return;
    const auto held = player.hotbar.selectedStack().material;
    if (dig) {
        const auto target = world.get(hit->block);
        if (!player.hotbar.canAdd(target)) {
            notice = "Hotbar full";
            return;
        }
        if (world.damage(hit->block, miningDamage(target, Tool::hand, held))) {
            player.hotbar.add(target);
            notice.clear();
            if (!world.outdoors()) renderer.rebuild(world);
        }
        return;
    }

    if (held == Material::air || world.get(hit->adjacent) != Material::air ||
        !world.set(hit->adjacent, held)) return;
    if (world.overlaps(player.feet)) {
        world.set(hit->adjacent, Material::air);
        return;
    }
    player.hotbar.consume();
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

void loadPlayer(const std::filesystem::path& root, Player& player) {
    const auto path = root / "player.txt";
    if (!std::filesystem::exists(path)) return;
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    int version = 0, selected = 0, flashlight = 0;
    Player saved;
    if (!(in >> version >> saved.feet.x >> saved.feet.y >> saved.feet.z >>
          saved.yaw >> saved.pitch >> saved.health >> selected >> flashlight) || version != 1 ||
        !std::isfinite(saved.feet.x) || !std::isfinite(saved.feet.y) || !std::isfinite(saved.feet.z) ||
        !std::isfinite(saved.yaw) || !std::isfinite(saved.pitch) || !std::isfinite(saved.health) ||
        std::abs(saved.feet.x) >= Overworld::horizontalLimit || std::abs(saved.feet.z) >= Overworld::horizontalLimit ||
        saved.feet.y < minY || saved.feet.y >= maxY || std::abs(saved.pitch) > 89 ||
        saved.health < 0 || saved.health > 100 || selected < 0 || selected >= Hotbar::slots ||
        (flashlight != 0 && flashlight != 1))
        throw std::runtime_error("Invalid player save.");
    for (int i = 0; i < Hotbar::slots; ++i) {
        int id = 0;
        unsigned count = 0;
        if (!(in >> id >> count) || id < 0 || id >= int(Material::count) ||
            ((id == 0) != (count == 0)))
            throw std::runtime_error("Invalid hotbar in player save.");
        saved.hotbar.restore(i, {Material(id), count});
    }
    saved.hotbar.select(selected);
    player = std::move(saved);
    input.selected = selected;
    input.flashlight = flashlight != 0;
}

void savePlayer(const std::filesystem::path& root, const Player& player) {
    const auto temporary = root / "player.tmp";
    std::ofstream out(temporary);
    out.imbue(std::locale::classic());
    out.precision(17);
    out << 1 << ' ' << player.feet.x << ' ' << player.feet.y << ' ' << player.feet.z << ' '
        << player.yaw << ' ' << player.pitch << ' ' << player.health << ' ' << player.hotbar.selected()
        << ' ' << int(input.flashlight) << '\n';
    for (const auto& stack : player.hotbar.stacks())
        out << int(stack.material) << ' ' << stack.count << '\n';
    out.close();
    if (!out) throw std::runtime_error("Could not write the player save.");
    std::filesystem::rename(temporary, root / "player.txt");
}

void verifyPlayerCheckpoint(const std::filesystem::path& root) {
    Player source;
    source.feet = {-2.25, 8, 5.75};
    source.hotbar.select(3);
    source.hotbar.restore(3, {Material::timber, 2});
    savePlayer(root, source);
    source.hotbar.consume();
    savePlayer(root, source);

    Player restored;
    loadPlayer(root, restored);
    input.selected = 0;
    if (restored.feet.x != source.feet.x || restored.feet.z != source.feet.z ||
        restored.hotbar.selected() != 3 || restored.hotbar.selectedStack().material != Material::timber ||
        restored.hotbar.selectedStack().count != 1)
        throw std::runtime_error("Player checkpoint did not round-trip through disk.");
}

void verifyPlayControls(HWND window, World& world, SceneRenderer& renderer) {
    const Cell target{0, 9, 3}, support{0, 9, 4};
    const auto originalTarget = world.get(target), originalSupport = world.get(support);
    world.set(target, Material::limestone);
    world.set(support, Material::slate);
    Player sample;
    sample.feet = {.5, 8, .5};
    std::string notice;
    edit(world, renderer, sample, true, notice);
    edit(world, renderer, sample, true, notice);
    if (world.get(target) != Material::air || sample.hotbar.selectedStack().material != Material::limestone ||
        sample.hotbar.selectedStack().count != 1)
        throw std::runtime_error("Mining failed to collect the damaged block into a stack.");

    SendMessageW(window, WM_KEYDOWN, '0', 0);
    if (input.selected != 9) throw std::runtime_error("Zero key did not select slot ten.");
    SendMessageW(window, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(-WHEEL_DELTA)), 0);
    if (input.selected != 0) throw std::runtime_error("Mouse wheel did not wrap to slot one.");
    sample.hotbar.select(input.selected);
    edit(world, renderer, sample, false, notice);
    if (world.get(target) != Material::limestone || sample.hotbar.selectedStack().count != 0 ||
        sample.hotbar.selectedStack().material != Material::air)
        throw std::runtime_error("Placement failed to consume and clear the last block.");
    world.set(target, originalTarget);
    world.set(support, originalSupport);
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

bool canClearBlock() {
    World test;
    test.set({20, 1, 9}, Material::ironstone);
    Player player;
    for (int i = 0; i < 42; ++i) player.move(test, 1.f, 0.f, i == 0);
    return player.feet.z > 9.f && player.feet.y >= 2.f;
}

int run(HINSTANCE instance, bool benchmark, bool interior, const std::filesystem::path& output) {
    if (benchmark && !canClearBlock()) throw std::runtime_error("Jump could not clear a full block.");
    Window window;
    window.open(instance, benchmark);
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
    SceneRenderer renderer;
    renderer.rebuild(world);
    if (benchmark && world.outdoors()) {
        const auto deadline = Clock::now() + std::chrono::seconds(20);
        while (world.activeCount() < Overworld::windowSize * Overworld::windowSize) {
            if (Clock::now() >= deadline) throw std::runtime_error("Benchmark chunks did not load in time.");
            world.stream(player.feet);
            renderer.update(world, player.eye(), world.takeMeshChanges());
            Sleep(1);
        }
        verifyPlayerCheckpoint(root);
        verifyPlayControls(window.handle, world, renderer);
        benchmarkShelter(world);
        renderer.update(world, player.eye(), world.takeMeshChanges());
    }
    const auto& views = interior ? interiorViews : outdoorViews;
    auto prior = Clock::now();
    float accumulator = 0, fps = 0, frameMs = 0, miningCooldown = 0, saveElapsed = 0;
    std::vector<double> frameTimes;
    frameTimes.reserve(600);
    std::size_t frame = 0;
    double ram = memoryMiB();
    bool captureFailed = false;
    std::string notice;
    if (benchmark || world.outdoors()) {
        for (int i = 0; i < 32; ++i) player.hotbar.add(Material::slate);
        for (int i = 0; i < 24; ++i) player.hotbar.add(Material::timber);
        for (int i = 0; i < 8; ++i) player.hotbar.add(Material::ember);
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

        const auto now = Clock::now();
        const float elapsed = std::chrono::duration<float>(now - prior).count();
        prior = now;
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
        } else {
            world.stream(player.feet);
            float forward = 0, sideways = 0;
            if (input.captured) {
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
                player.move(world, forward, sideways, input.captured && pressed(VK_SPACE));
                accumulator -= step;
            }
            player.hotbar.select(input.selected);
            miningCooldown = std::max(0.f, miningCooldown - elapsed);
            if (input.dig || (input.miningHeld && miningCooldown == 0)) {
                edit(world, renderer, player, true, notice);
                miningCooldown = .12f;
            }
            if (input.place) edit(world, renderer, player, false, notice);
            input.dig = input.place = false;
            saveElapsed += elapsed;
            if (saveElapsed >= .5f) {
                world.flushOne();
                saveElapsed = 0;
            }
        }
        renderer.update(world, player.eye(), world.takeMeshChanges());

        const bool flashlightComparison = benchmark && (frame == 820 || frame == 821);
        if (flashlightComparison) {
            player.feet = interior ? Vec3{20.5, 1, 27.5} : Vec3{-2.5, 8, .5};
            player.yaw = interior ? 90.f : 0.f;
            player.pitch = interior ? 0.f : 12.f;
            if (frame == 821) SendMessageW(window.handle, WM_KEYDOWN, 'F', 0);
        }

        constexpr const char* biomes[]{"DESERT", "PLAINS", "FOREST"};
        const int playerX = int(std::floor(player.feet.x)), playerZ = int(std::floor(player.feet.z));
        const char* location = interior ? "ARCHIVE" : biomes[int(biomeAt(World::defaultSeed, playerX, playerZ))];
        if (!interior && !world.loaded(chunkAt(playerX, playerZ))) location = "LOADING";
        char title[120], diagnostics[180];
        std::snprintf(title, sizeof(title), "DARKCRAFT   %.0f FPS   %.2f ms", fps, frameMs);
        std::snprintf(diagnostics, sizeof(diagnostics), "WORKING SET %.0f MiB   CHUNKS %zu   %s   SEED %u   XYZ %.1f %.1f %.1f",
                      ram, world.activeCount(), location, World::defaultSeed, player.feet.x, player.feet.y, player.feet.z);
        renderer.draw(player.eye(), player.yaw, player.pitch, width, height, window.font,
                      title, notice.empty() ? diagnostics : notice.c_str(), input.detailed, input.flashlight, player.hotbar, player.health);

        if (flashlightComparison) {
            captureFailed |= !saveFrame(output / (input.flashlight ? "flashlight-on.png" : "flashlight-off.png"),
                                        width, height);
            if (frame == 821) SendMessageW(window.handle, WM_KEYDOWN, 'F', 0);
        }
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
                   << "seed=" << World::defaultSeed << '\n'
                   << "active_chunks=" << world.activeCount() << '\n'
                   << "samples=" << frameTimes.size() << '\n'
                   << "average_fps=" << 1000. * frameTimes.size() / total << '\n'
                   << "p50_ms=" << percentile(.50) << '\n' << "p95_ms=" << percentile(.95) << '\n'
                   << "p99_ms=" << percentile(.99) << '\n' << "working_set_mib=" << ram << '\n'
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
    const bool interior = (count == 2 && std::wstring_view(args[1]) == L"--interior") ||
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
        return run(instance, benchmark, interior, output);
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
