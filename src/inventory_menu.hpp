#pragma once

#include "drops.hpp"

namespace darkcraft {
enum class MenuButton { leftDown, leftMove, leftUp, rightDown, rightMove, rightUp, cancel, quickMove };

class InventoryMenu {
public:
    template<class Storage>
    bool action(MenuButton button, int x, int y, const InventoryLayout& layout,
                Storage& inventory, DropField& drops, Vec3 feet) {
        const int slot = layout.at(x, y);
        if (button == MenuButton::quickMove) {
            cancelGesture();
            if constexpr (requires { inventory.quickMove(slot); })
                if (slot >= 0 && !inventory.carried.count) inventory.quickMove(slot);
            return true;
        }
        if (button == MenuButton::cancel) {
            cancelGesture();
            return true;
        }
        if (button == MenuButton::rightMove || button == MenuButton::rightUp) {
            if (painting_) paintTo(x, y, layout, inventory);
            if (button == MenuButton::rightUp) painting_ = false;
            return true;
        }
        if(button==MenuButton::leftMove || (button==MenuButton::leftUp && distributing_)) {
            if(!distributing_) return true;
            paintTo(x,y,layout,inventory);
            if(button==MenuButton::leftMove) return true;
            distributing_=false;
            if constexpr(requires { inventory.distributionRoom(slot); }) {
                if(selectedCount_>1) {
                    const unsigned share=inventory.carried.count/unsigned(selectedCount_);
                    for(int i=0;i<selectedCount_;++i) {
                        const int target=selected_[i];
                        const unsigned amount=std::min(share,inventory.distributionRoom(target));
                        if(!amount) continue;
                        auto held=inventory.carried;
                        const auto reserve=held.count-amount;
                        held.count=amount;
                        inventory.carried=held;
                        inventory.deposit(target,false);
                        held.count=reserve+inventory.carried.count;
                        inventory.carried=held.count?held:Stack{};
                    }
                    return true;
                }
            }
            if(selectedCount_==1) inventory.deposit(selected_[0],false);
            else if(slot>=0) inventory.deposit(slot,false);
            else if(!layout.contains(x,y)) return discard(inventory,drops,feet);
            return true;
        }
        if (button == MenuButton::leftUp) {
            const int origin = std::exchange(dragOrigin_, -1);
            if (origin < 0 || origin == slot) return true;
            if (slot >= 0) inventory.deposit(slot, false);
            else if (!layout.contains(x, y)) return discard(inventory, drops, feet);
        } else if (inventory.carried.count) {
            dragOrigin_ = -1;
            painting_ = button == MenuButton::rightDown && layout.contains(x, y);
            if(button==MenuButton::leftDown && layout.contains(x,y)) {
                distributing_=true;
                selectedCount_=0;
                painted_.fill(false);
                lastX_=x;lastY_=y;
                if(slot>=0) paintSlot(slot,inventory);
            } else if (painting_) {
                painted_.fill(false);
                lastX_ = x;
                lastY_ = y;
                if (slot >= 0) paintSlot(slot, inventory);
            } else if (slot >= 0) inventory.deposit(slot, button == MenuButton::rightDown);
            else if (!layout.contains(x, y)) return discard(inventory, drops, feet);
        } else if (slot >= 0) {
            const bool half = button == MenuButton::rightDown;
            inventory.lift(slot, half);
            if (!half && inventory.carried.count) dragOrigin_ = slot;
        }
        return true;
    }

    void cancelGesture() { dragOrigin_ = -1; painting_ = distributing_ = false; }

private:
    int dragOrigin_ = -1, lastX_ = 0, lastY_ = 0;
    bool painting_ = false, distributing_=false;
    std::array<int,Inventory::slots+80> selected_{};
    int selectedCount_=0;
    std::array<bool, Inventory::slots + 80> painted_{};

    template<class Storage>
    void paintSlot(int slot, Storage& inventory) {
        if (painted_[slot]) return;
        painted_[slot] = true;
        if(distributing_) {
            if constexpr(requires { inventory.distributionRoom(slot); }) {
                if(inventory.distributionRoom(slot)) selected_[selectedCount_++]=slot;
            }
        } else inventory.deposit(slot,true);
    }

    // Clip the pointer segment against every slot and process crossings in travel order.
    template<class Storage>
    void paintTo(int x, int y, const InventoryLayout& layout, Storage& inventory) {
        std::array<std::pair<double, int>, Inventory::slots + 80> crossings{};
        auto end = crossings.begin();
        for (int i = 0; i < int(layout.slots.size()) && inventory.carried.count; ++i) {
            if (painted_[i]) continue;
            const auto r = layout.slots[i];
            if (r.width <= 0) continue;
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

    template<class Storage>
    static bool discard(Storage& inventory, DropField& drops, Vec3 feet) {
        if constexpr (requires { inventory.cancelTemplate(); })
            if(inventory.cancelTemplate()) return true;
        if (!inventory.carried.count) return true;
        if (!drops.spawn(inventory.carried, feet + Vec3{0, .08, 0}, true)) return false;
        inventory.carried = {};
        return true;
    }
};
}
