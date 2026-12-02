#pragma once

#include "inventory.hpp"

namespace darkcraft {
enum class PausePage { closed, pause, options, graphics };
struct GraphicsOptions {
    int lighting = 1, distance = 0;
    bool autoJump = false;
    static constexpr std::array<const char*, 4> lightingNames{"Basic", "Nice", "Pretty", "Fancy"};
    static constexpr std::array<const char*, 3> distanceNames{"Low", "Medium", "High"};
    int window(bool daytime) const { return 8 + 4 * std::max(distance, daytime ? 1 : 0); }
};
struct PauseLayout {
    UiRect panel;
    std::array<UiRect, 4> buttons;
    PauseLayout(int width, int height) {
        panel = {(width - 420) / 2, (height - 304) / 2, 420, 304};
        for (int i = 0; i < 4; ++i) buttons[i] = {panel.x + 24, panel.y + 58 + i * 54, 372, 42};
    }
};
}
