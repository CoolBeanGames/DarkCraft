#pragma once

#include "blocks.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace darkcraft {
struct Stack {
    Material material = Material::air;
    unsigned count = 0;
};

class Hotbar {
public:
    static constexpr int slots = 10;
    const auto& stacks() const { return stacks_; }
    const Stack& selectedStack() const { return stacks_[selected_]; }
    int selected() const { return selected_; }
    void restore(int index, Stack stack) { stacks_.at(index) = stack; }
    void select(int index) { selected_ = std::clamp(index, 0, slots - 1); }
    void cycle(int direction) { selected_ = (selected_ + direction % slots + slots) % slots; }

    bool canAdd(Material material) const {
        return material > Material::air && material < Material::count && std::ranges::any_of(stacks_, [material](const Stack& stack) {
            return stack.material == Material::air ||
                   (stack.material == material && stack.count < std::numeric_limits<unsigned>::max());
        });
    }
    bool add(Material material) {
        if (!canAdd(material)) return false;
        auto slot = std::ranges::find_if(stacks_, [material](const Stack& stack) {
            return stack.material == material && stack.count < std::numeric_limits<unsigned>::max();
        });
        if (slot == stacks_.end()) slot = std::ranges::find(stacks_, Material::air, &Stack::material);
        slot->material = material;
        ++slot->count;
        return true;
    }
    bool consume() {
        auto& slot = stacks_[selected_];
        if (!slot.count) return false;
        if (--slot.count == 0) slot = {};
        return true;
    }

private:
    std::array<Stack, slots> stacks_{};
    int selected_ = 0;
};
}
