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

// Loading cards show the destination. Window and HUD captions also identify the game.
// Both strings must be printable with the native ASCII atlas.
struct AreaLabels {
    std::string_view destination, caption;
};
inline constexpr AreaLabels brookLabels{"Birch Brook", "Dangerous Cavern - Birch Brook"};
inline constexpr AreaLabels realmLabels{"Strange Dimension", "Dangerous Cavern - Strange Dimension"};
inline constexpr AreaLabels caveLabels{"Knockwater Cave", "Dangerous Cavern - Knockwater Cave"};
inline constexpr float minimapSpanScale = 2.5F;

inline constexpr std::string_view packName = "dangerous-cavern.birchpack";
// Bump when authored cells, materials or terrain views change.
inline constexpr std::uint64_t packRevision = 0x00000010U;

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
        if (name.empty() || name == "town" || name.starts_with("arrival-"))
            return {};
        if (name == "landing" || name == "landing-night")
            return Shot{{430.85F,37.82F,294.17F},.035F,-.055F,
                         name=="landing-night"?std::optional<unsigned>{22}:std::optional<unsigned>{10}};
        if (name == "landing-bridge")
            return Shot{{429.50F,47.08F,313.43F},3.10F,.46F,10U};
        if (name == "landing-pixel")
            return Shot{{430.50F,37.78F,295.17F},-.43F,.33F,10U};
        if (name == "cabin") return Shot{{356,48,259},-1.38F,-.13F};
        if (name == "grotto") return Shot{{421,44.7F,367},.09F,-.22F};
        if (name == "mill") return Shot{{469,38.7F,300},1.5F,.012F};
        if (name == "prospect") return Shot{{381,42,276},.29F,.04F};
        if (name == "brook" || name == "brook-night")
            return Shot{trail_waypoints()[1] + birch::Vec3{0.F, .14F, 0.F}, -1.48F, .16F,
                        name == "brook-night" ? std::optional<unsigned>{23} : std::nullopt};
        if (name == "marsh") return Shot{coast_waypoints()[4], -.16F, .095F};
        // The tower sits just outside Standard's detail window at this bend.
        if (name == "gullrock-approach") return Shot{coast_waypoints()[3], -1.42F, -.14F};
        if (name == "gullrock") return Shot{coast_waypoints()[9], -1.02F, -.33F};
        if (name == "snowcap") return Shot{alpine_waypoints()[9], 1.68F, -.09F};
        if (name == "rogues-den") return Shot{den_waypoints()[7], 0.F, .04F};
        if (name == "flume") return Shot{flume_waypoints()[6], -2.2F, -.36F};
        if (name == "bell") return Shot{bell_waypoints()[6], .10F, -.48F};
        if (name == "tarn-ice") return Shot{bell_waypoints()[5], 1.23F, -.23F};
        if (name == "ridge") {
            const auto feet = ridge_lookout();
            const auto valley = world()->spawn() - feet;
            return Shot{feet + birch::Vec3{0.F, .15F, 0.F}, std::atan2(valley.x, valley.z)-.38F, .075F};
        }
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
        if (name=="bank") return Shot{trail_waypoints()[trail_waypoints().size()-2U]+birch::Vec3{0,.15F,0},1.35F,-.045F};
        if (name=="bend") return Shot{trail_waypoints()[trail_waypoints().size()-3U]+birch::Vec3{0,.15F,0},1.49F,-.16F};
        const auto feet = birch::Vec3{1837.5F,237.F,1562.1F}*(1.F/3.F);
        return Shot{feet + birch::Vec3{0.F, .2F, 0.F},
                    1.55F, -.102F};
    }

};
} // namespace dangerous_cavern
