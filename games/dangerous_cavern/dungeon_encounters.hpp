#pragma once

#include "../birch_demo/dangerous_dungeon.hpp"
#include "dungeon_world.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace dangerous_cavern {

namespace dungeon_rosters {
using birch_demo::dangerous_dungeon::EnemySpec;
using birch_demo::dangerous_dungeon::Mob;
using dungeon::at;

// Keep guardians on the room's authored dry fighting shelf. Position and
// composition set the escalation; the first room is about seeing one pattern,
// the last about reading two patterns from different angles.
inline constexpr std::array rootHall{
    EnemySpec{Mob::shade, at(45,61,82), 2.72F, false, .85F},
    EnemySpec{Mob::shade, at(56,61,81), 2.64F, true,  .85F},
};
inline constexpr std::array splitGorge{
    EnemySpec{Mob::lanternShade, at(139,56,78), 2.68F, false, 1.F},
    EnemySpec{Mob::lanternShade, at(151,56,82), 3.04F, true,  1.F},
    EnemySpec{Mob::lanternShade, at(139,56,94),-2.63F, false, 1.F},
};
inline constexpr std::array floodedGallery{
    EnemySpec{Mob::giant, at(189,70,72), 1.05F, false, .87F},
    EnemySpec{Mob::giant, at(201,70,83), 2.06F, true,  .87F},
};
inline constexpr std::array brokenVault{
    EnemySpec{Mob::shade, at(234,54,112),-1.24F, false, 1.12F},
    EnemySpec{Mob::giant, at(243,54,104), 3.06F, false, 1.04F},
    EnemySpec{Mob::shade, at(251,54,113),-2.68F, true,  1.12F},
    EnemySpec{Mob::giant, at(238,54,125),-1.43F, true,  1.04F},
    EnemySpec{Mob::shade, at(249,54,130),-2.08F, false, 1.12F},
};

inline constexpr std::array<std::span<const EnemySpec>, dungeon::rooms.size()> all{
    rootHall, splitGorge, floodedGallery, brokenVault};
} // namespace dungeon_rosters

// The four chest gates refer to exact entity generations. Clearing a nearby
// room, losing aggro or unloading a column is not proof of defeat. The instance
// owns these guards across excursions to town; destroying it is a full reset.
class DungeonEncounters {
public:
    DungeonEncounters(birch::WorldPlay& play, birch_demo::DangerousEncounters& combat) {
        for (std::size_t room = 0; room < guards_.size(); ++room)
            guards_[room] = combat.add_room(play, dungeon_rosters::all[room]);
    }

    [[nodiscard]] std::span<const birch::EntityHandle> guards(std::size_t room) const noexcept {
        return room < guards_.size() ? std::span<const birch::EntityHandle>{guards_[room]}
                                     : std::span<const birch::EntityHandle>{};
    }

    [[nodiscard]] std::size_t remaining(const birch::WorldPlay& play, std::size_t room) const noexcept {
        std::size_t count{};
        for (const auto guard : guards(room))
            count += !play.entity_dead(guard);
        return count;
    }

    [[nodiscard]] bool cleared(const birch::WorldPlay& play, std::size_t room) const noexcept {
        return !guards(room).empty() && remaining(play, room) == 0U;
    }

private:
    std::array<std::vector<birch::EntityHandle>, dungeon::rooms.size()> guards_{};
};

} // namespace dangerous_cavern
