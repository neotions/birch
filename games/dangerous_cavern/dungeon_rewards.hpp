#pragma once

#include "birch/weighted_choice.hpp"

#include <array>
#include <random>
#include <string_view>

namespace dangerous_cavern {

enum class DungeonWeapon : std::uint8_t { emberWand, scimitar, longbow, iceWand };

// The Scimitar inherits the previous blade's slot, unlock bit and saved/network item ID.
inline constexpr std::array dungeonWeaponIds{
    std::string_view{"cavern:ember_wand"}, std::string_view{"cavern:gate_cleaver"},
    std::string_view{"cavern:ravine_longbow"}, std::string_view{"cavern:ice_wand"}};

inline constexpr std::array dungeonChestWeapons{
    DungeonWeapon::emberWand, DungeonWeapon::scimitar, DungeonWeapon::longbow};

class DungeonRewards {
  public:
    static constexpr std::size_t roomCount = 4;
    struct Chest {
        bool clear{}, opened{}, claimed{};
        std::optional<DungeonWeapon> weapon;
    };

    explicit DungeonRewards(std::uint64_t runSeed) {
        std::mt19937_64 next(runSeed);
        constexpr std::array<std::uint64_t, 2> bonusOdds{1, 1};
        constexpr std::array<std::uint64_t, 3> weaponWeights{1, 1, 1};
        // Predraw in room order. Interaction order, capacity rejects and
        // overworld round trips cannot consume or shift another chest's draw.
        for (auto &weapon : draws_) {
            if (birch::weighted_choice(bonusOdds, next) == 1U)
                weapon = dungeonChestWeapons[*birch::weighted_choice(weaponWeights, next)];
        }
    }

    [[nodiscard]] const Chest *chest(std::size_t room) const noexcept {
        return room < roomCount ? &chests_[room] : nullptr;
    }
    bool clear(std::size_t room) noexcept {
        if (room >= roomCount || chests_[room].clear)
            return false;
        chests_[room].clear = true;
        return true;
    }
    bool open(std::size_t room) noexcept {
        if (room >= roomCount || !chests_[room].clear || chests_[room].opened)
            return false;
        auto &chest = chests_[room];
        chest.weapon = draws_[room];
        chest.opened = true;
        return true;
    }
    [[nodiscard]] std::size_t key_count() const noexcept {
        std::size_t count = 0;
        for (const auto &chest : chests_)
            if (chest.opened)
                ++count;
        return count;
    }
    // Mark the bonus claimed only after the destination accepts it. A full
    // bag leaves the same visible weapon in the chest; the key is independent.
    template<class Accept>
    bool claim(std::size_t room, Accept &&accept) {
        if (room >= roomCount)
            return false;
        auto &chest = chests_[room];
        if (!chest.opened || chest.claimed || !chest.weapon || !accept(*chest.weapon))
            return false;
        chest.claimed = true;
        return true;
    }

  private:
    std::array<Chest, roomCount> chests_{};
    std::array<std::optional<DungeonWeapon>, roomCount> draws_{};
};

} // namespace dangerous_cavern
