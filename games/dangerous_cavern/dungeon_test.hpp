#pragma once

#include "dungeon_items.hpp"
#include "starter_house.hpp"

namespace dangerous_cavern::dungeon_test {
using Item = birch_demo::DangerousItem;

struct Weapon {
    std::string_view id, name;
    std::size_t slot;
};

constexpr Weapon starter(Item item) {
    return {birch_demo::dangerous_item_spec(item).id, birch_demo::dangerous_item_name(item, true),
            birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(item)};
}

inline constexpr auto weapons = [] {
    std::array<Weapon, 3 + dungeonWeaponVariants.size()> result{
        starter(Item::sword), starter(Item::bow), starter(Item::wand)};
    for (std::size_t i = 0; i < dungeonWeaponVariants.size(); ++i) {
        const auto &v = dungeonWeaponVariants[i];
        result[i + 3] = {v.id, v.name, v.slot};
    }
    return result;
}();

struct Options {
    bool portal{};
    bool strange{true};
    void apply_appearance(birch_demo::DangerousItems &items) const {
        if (strange)
            for (const auto &look : strangeSet)
                items.set_appearance(look);
    }
    std::array<bool, weapons.size()> selected{};
    constexpr Options() {
        selected.fill(true);
    }

    void select_strange_only() {
        strange = true;
        for (std::size_t i = 0; i < weapons.size(); ++i)
            selected[i] = strange_look(weapons[i].slot) != nullptr;
    }

    bool all() const {
        return std::ranges::all_of(selected, [](bool b) { return b; });
    }

    // Supplies remain available even on a deliberately unarmed exploration run.
    std::size_t grant_kit(Discipline discipline, auto grant) const {
        for (const auto item : starterTableItems)
            grant(birch_demo::dangerous_item_spec(item).id);
        std::optional<std::size_t> slot;
        for (std::size_t i = 0; i < weapons.size(); ++i) {
            if (!selected[i])
                continue;
            const auto &weapon = weapons[i];
            grant(weapon.id);
            if (!slot || weapon.slot == starter(starter_weapon(discipline)).slot)
                slot = weapon.slot;
        }
        return slot.value_or(starter(Item::torch).slot);
    }
};
} // namespace dangerous_cavern::dungeon_test
