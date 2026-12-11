#pragma once

#include "world.hpp"
#include "progression.hpp"
#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/packed_world.hpp"

#include <array>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string_view>

namespace dangerous_cavern {
inline bool actor_attack_damage(birch::EntityHandle actor, const birch::EntityHitConfirmed &hit) noexcept {
    return hit.actor == actor && hit.attribute == birch::Attribute::health &&
           hit.appliedDelta<0.F;
}

inline bool player_attack_damage(const birch::WorldPlay &play, const birch::EntityHitConfirmed &hit) noexcept {
    return actor_attack_damage(play.player_handle(), hit);
}

// One Cavern XP rule for every zone; callers identify the local enemies.
inline void queue_combat_experience(birch::EntityHandle actor, bool eligible,
                                    const birch::EntityHitConfirmed &hit,birch::GameplayRules::Commands &out) {
    if (eligible && actor_attack_damage(actor, hit))
        out.emplace_back([actor,amount=-hit.appliedDelta](birch::EntityRegistry &entities) {
            (void)entities.changeAttribute(actor,birch::Attribute::experience,amount);
        });
}

inline void queue_combat_experience(const birch::WorldPlay &play, bool eligible,
                                    const birch::EntityHitConfirmed &hit, birch::GameplayRules::Commands &out) {
    queue_combat_experience(play.player_handle(), eligible, hit, out);
}

inline void award_combat_experience(birch::WorldPlay &play,
                                    const birch_demo::DangerousEncounters &encounters,
                                    const birch::EntityHitConfirmed &hit,birch::GameplayRules::Commands &out) {
    queue_combat_experience(play,!encounters.name(hit.target).empty(),hit,out);
}

inline constexpr std::string_view packName = "dangerous-cavern.birchpack";
// Bump when authored cells, materials or terrain views change.
inline constexpr std::uint64_t packRevision = 0x00000008U;

inline birch::WorldDefinition load(const std::filesystem::path &path) {
    return birch::mount_world_pack(path, birch::WorldDefinition{world()},
                                   birch::PackedCoverage::complete, packRevision);
}

struct Shot {
    birch::Vec3 feet;
    float yaw{}, pitch{};
    std::optional<unsigned> solarHour{};
};

struct Session {
    struct NightActors {
        void sync(birch::WorldPlay &play, birch_demo::DangerousEncounters &encounters,
                  const birch::WorldCalendar &time, bool cycleEnabled) {
            const bool night = cycleEnabled && (time.hour >= 19U || time.hour < 6U);
            if (night == active_)
                return;
            if (night) {
                const auto shades = night_shade_homes();
                encounters.set_standalone_actors(play, shades, highwayman_home());
            } else {
                encounters.set_standalone_actors(play, {});
            }
            active_ = night;
        }
      private:
        bool active_{};
    };

    [[nodiscard]] std::optional<Shot> preview(std::string_view name) const {
        if (name.empty() || name == "town")
            return {};
        if (name == "brook")
            return Shot{trail_waypoints()[1] + birch::Vec3{0.F, .14F, 0.F}, -1.48F, .16F};
        if (name == "ridge") {
            const auto feet = ridge_lookout();
            const auto valley = world()->spawn() - feet;
            return Shot{feet + birch::Vec3{0.F, .15F, 0.F}, std::atan2(valley.x, valley.z)-.38F, .075F};
        }
        const auto mouth = cave_entrance();
        if (name == "woods-night") {
            constexpr int x = 1447, z = 1063;
            const birch::Vec3 feet = birch::Vec3{x+.5F, static_cast<float>(world()->ground_height(x,z)), z+.5F} *
                                     birch::kWorldVoxelSize;
            const auto view = highwayman_home() - feet;
            return Shot{feet, std::atan2(view.x, view.z), .04F, 22U};
        }
        if (name == "woods") {
            const auto trail = trail_waypoints();
            const auto i = trail.size() / 2U;
            const auto view = trail[i+1U] - trail[i];
            return Shot{trail[i] + birch::Vec3{0.F, .15F, 0.F}, std::atan2(view.x, view.z), 0.F};
        }
        if (name == "valley") {
            const auto feet = trail_waypoints()[10U];
            const auto village = world()->spawn() - feet;
            return Shot{feet + birch::Vec3{0.F,.15F,0.F}, std::atan2(village.x,village.z), .10F};
        }
        if (name == "interior") {
            const auto cave = cave_waypoints();
            const auto feet = cave[cave.size()-2U];
            const auto view = shade_spawn() - feet;
            return Shot{feet + birch::Vec3{0.F,.12F,0.F}, std::atan2(view.x,view.z), 0.F};
        }
        const auto trail = trail_waypoints();
        const auto feet = trail[trail.size()-2U];
        return Shot{feet + birch::Vec3{0.F, .2F, 0.F},
                    std::atan2(mouth.x-feet.x, mouth.z-feet.z), 0.F};
    }

};
} // namespace dangerous_cavern
