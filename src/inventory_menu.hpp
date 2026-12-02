#pragma once

#include "drops.hpp"

namespace darkcraft {
enum class MenuButton { leftDown, leftUp, rightDown };

class InventoryMenu {
public:
    bool action(MenuButton button, int x, int y, const InventoryLayout& layout,
                Inventory& inventory, DropField& drops, Vec3 feet) {
        const int slot = layout.at(x, y);
        if (button == MenuButton::leftUp) {
            const int origin = std::exchange(dragOrigin_, -1);
            if (origin < 0 || origin == slot) return true;
            if (slot >= 0) inventory.deposit(slot, false);
            else if (!layout.panel.hit(x, y)) return discard(inventory, drops, feet);
        } else if (inventory.carried.count) {
            dragOrigin_ = -1;
            if (slot >= 0) inventory.deposit(slot, true);
            else if (!layout.panel.hit(x, y)) return discard(inventory, drops, feet);
        } else if (slot >= 0) {
            inventory.lift(slot, button == MenuButton::rightDown);
            if (button == MenuButton::leftDown && inventory.carried.count) dragOrigin_ = slot;
        }
        return true;
    }
    void cancelGesture() { dragOrigin_ = -1; }

private:
    int dragOrigin_ = -1;
    static bool discard(Inventory& inventory, DropField& drops, Vec3 feet) {
        if (!inventory.carried.count) return true;
        if (!drops.spawn(inventory.carried, feet + Vec3{0, .08, 0}, true)) return false;
        inventory.carried = {};
        return true;
    }
};
}
