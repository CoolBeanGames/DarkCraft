#pragma once

#include "drops.hpp"

namespace darkcraft {
enum class MenuButton { leftDown, leftUp, rightDown, rightMove, rightUp, cancel };

class InventoryMenu {
public:
    bool action(MenuButton button, int x, int y, const InventoryLayout& layout,
                Inventory& inventory, DropField& drops, Vec3 feet) {
        const int slot = layout.at(x, y);
        if (button == MenuButton::cancel) {
            cancelGesture();
            return true;
        }
        if (button == MenuButton::rightMove || button == MenuButton::rightUp) {
            if (painting_) paintTo(x, y, layout, inventory);
            if (button == MenuButton::rightUp) painting_ = false;
            return true;
        }
        if (button == MenuButton::leftUp) {
            const int origin = std::exchange(dragOrigin_, -1);
            if (origin < 0 || origin == slot) return true;
            if (slot >= 0) inventory.deposit(slot, false);
            else if (!layout.panel.hit(x, y)) return discard(inventory, drops, feet);
        } else if (inventory.carried.count) {
            dragOrigin_ = -1;
            painting_ = button == MenuButton::rightDown && layout.panel.hit(x, y);
            if (painting_) {
                painted_.fill(false);
                lastX_ = x;
                lastY_ = y;
                if (slot >= 0) paintSlot(slot, inventory);
            } else if (slot >= 0) inventory.deposit(slot, true);
            else if (!layout.panel.hit(x, y)) return discard(inventory, drops, feet);
        } else if (slot >= 0) {
            const bool half = button == MenuButton::rightDown;
            inventory.lift(slot, half);
            if (!half && inventory.carried.count) dragOrigin_ = slot;
        }
        return true;
    }

    void cancelGesture() { dragOrigin_ = -1; painting_ = false; }

private:
    int dragOrigin_ = -1, lastX_ = 0, lastY_ = 0;
    bool painting_ = false;
    std::array<bool, Inventory::slots> painted_{};

    void paintSlot(int slot, Inventory& inventory) {
        if (painted_[slot]) return;
        painted_[slot] = true;
        inventory.deposit(slot, true);
    }

    // Clip the pointer segment against every slot and process crossings in travel order.
    void paintTo(int x, int y, const InventoryLayout& layout, Inventory& inventory) {
        std::array<std::pair<double, int>, Inventory::slots> crossings{};
        auto end = crossings.begin();
        for (int i = 0; i < Inventory::slots && inventory.carried.count; ++i) {
            if (painted_[i]) continue;
            const auto r = layout.slots[i];
            double first = 0, last = 1;
            auto clip = [&](int start, int finish, int low, int high) {
                const int delta = finish - start;
                if (!delta) return start >= low && start <= high;
                double a = double(low - start) / delta, b = double(high - start) / delta;
                if (a > b) std::swap(a, b);
                first = std::max(first, a);
                last = std::min(last, b);
                return first <= last;
            };
            if (clip(lastX_, x, r.x, r.x + r.width - 1) &&
                clip(lastY_, y, r.y, r.y + r.height - 1))
                *end++ = {first, i};
        }
        std::sort(crossings.begin(), end);
        for (auto it = crossings.begin(); it != end && inventory.carried.count; ++it)
            paintSlot(it->second, inventory);
        lastX_ = x;
        lastY_ = y;
    }

    static bool discard(Inventory& inventory, DropField& drops, Vec3 feet) {
        if (!inventory.carried.count) return true;
        if (!drops.spawn(inventory.carried, feet + Vec3{0, .08, 0}, true)) return false;
        inventory.carried = {};
        return true;
    }
};
}
