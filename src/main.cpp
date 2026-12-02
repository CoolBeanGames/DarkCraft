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
            renderer.rebuild(world);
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
    renderer.rebuild(world);
}

struct View { Vec3 feet; float yaw, pitch; const char* filename; };
constexpr View views[]{
    {{20.5f,1,8.5f},0,8,"entry.png"},
    {{20.5f,1,17.f},-15,2,"causeway.png"},
    {{21.5f,1,32.f},22,5,"archive.png"},
    {{20.5f,1,42.f},0,-1,"growth.png"}
};

bool canClearBlock() {
    World test;
    test.set({20, 1, 9}, Material::ironstone);
    Player player;
    for (int i = 0; i < 42; ++i) player.move(test, 1.f, 0.f, i == 0);
    return player.feet.z > 9.f && player.feet.y >= 2.f;
}

int run(HINSTANCE instance, bool benchmark, const std::filesystem::path& output) {
    if (benchmark && !canClearBlock()) throw std::runtime_error("Jump could not clear a full block.");
    Window window;
    window.open(instance, benchmark);
    World world;
    Player player;
    SceneRenderer renderer;
    renderer.rebuild(world);
    auto prior = Clock::now();
    float accumulator = 0, fps = 0, frameMs = 0, miningCooldown = 0;
    std::vector<double> frameTimes;
    frameTimes.reserve(600);
    std::size_t frame = 0;
    double ram = memoryMiB();
    bool captureFailed = false;
    std::string notice;
    if (benchmark) {
        for (int i = 0; i < 24; ++i) player.hotbar.add(Material::ironstone);
        for (int i = 0; i < 11; ++i) player.hotbar.add(Material::timber);
        for (int i = 0; i < 4; ++i) player.hotbar.add(Material::ember);
    }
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
            if (message.message == WM_QUIT) return benchmark ? 2 : 0;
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
        }

        const bool flashlightComparison = benchmark && (frame == 820 || frame == 821);
        if (flashlightComparison) {
            player.feet = {20.5f, 1.f, 27.5f};
            player.yaw = 90;
            player.pitch = 0;
            if (frame == 821) SendMessageW(window.handle, WM_KEYDOWN, 'F', 0);
        }

        char title[120], diagnostics[180];
        std::snprintf(title, sizeof(title), "DARKCRAFT   %.0f FPS   %.2f ms", fps, frameMs);
        std::snprintf(diagnostics, sizeof(diagnostics), "WORKING SET %.0f MiB   SEED %u   XYZ %.1f %.1f %.1f",
                      ram, World::defaultSeed, player.feet.x, player.feet.y, player.feet.z);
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
            const auto root = benchmark ? output.parent_path() / "bug-smoke" : std::filesystem::path("dev/bugs");
            notice = captureBug({player.feet, player.yaw, player.pitch, fps, frameMs, width, height}, root);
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
            std::ranges::sort(frameTimes);
            auto percentile = [&](double rank) { return frameTimes[std::size_t(std::ceil(rank * frameTimes.size())) - 1]; };
            const auto total = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.);
            std::ofstream result(output / "benchmark.txt");
            result << "resolution=" << width << 'x' << height << '\n'
                   << "seed=" << World::defaultSeed << '\n'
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
    const bool benchmark = count == 3 && std::wstring(args[1]) == L"--benchmark";
    auto output = std::filesystem::absolute(benchmark ? args[2] : L"dev/reports/manual");
    if (args) LocalFree(args);
    try {
        return run(instance, benchmark, output);
    } catch (const std::exception& error) {
        if (benchmark) {
            std::error_code ec;
            std::filesystem::create_directories(output, ec);
            std::ofstream(output / "error.txt") << error.what();
        } else {
            MessageBoxA(nullptr, error.what(), "DarkCraft", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
