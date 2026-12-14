#pragma once

#include "descent_interactions.hpp"
#include "dungeon_items.hpp"
#include "world.hpp"

namespace dangerous_cavern::descent {

// The mounted Descent owns its roster, water topology and rewards for as long
// as the world exists. Solo and authoritative hosts step the same composition.
class DescentRuntime {
  public:
    DescentRuntime(birch::WorldPlay &play, birch_demo::DangerousEncounters &shades, std::uint64_t seed,
                   std::function<void(birch::EntityHandle)> leave,
                   birch_demo::EncounterPlayers players = {},
                   birch_demo::PlayerAttackAvoided onAvoided = {})
        : play_(play), encounters_(play, shades, encounterLayout,
              [onAvoided, actor=play.player_handle()] { if (onAvoided) onAvoided(actor); }),
          interactions_(play, encounters_, seed, std::move(leave), players) {
        if (players)
            encounters_.set_player_targets(players, std::move(onAvoided));
        shades.set_action_inhibited([this, remote=bool(players)](const birch::WorldPlay &world,
                                                                 birch::EntityHandle enemy) {
            return actions_inhibited(world, enemy) || (!remote && encounters_.outside_guard_room(world, enemy));
        });
    }

    void pre_tick() { interactions_.step(); }
    void post_tick() { encounters_.step(play_, actions_inhibited); }

    [[nodiscard]] DungeonEncounters &encounters() noexcept { return encounters_; }
    [[nodiscard]] const DungeonEncounters &encounters() const noexcept { return encounters_; }
    [[nodiscard]] const DescentInteractions &interactions() const noexcept { return interactions_; }
  private:
    birch::WorldPlay &play_;
    DungeonEncounters encounters_;
    DescentInteractions interactions_;
};

[[nodiscard]] inline Vec3 entrance_threshold() {
    return cave_waypoints().back() + Vec3{0.F,1.23F,0.F};
}

inline void install_cavern_entrance(birch::WorldPlay &play,
                                     std::function<void(birch::EntityHandle)> enter) {
    using namespace birch;
    const auto door = entrance_threshold();
    const Vec3 half{.32F,.31F,.32F};
    if (!play.add_interaction_prop(
            {"Enter the cavern", {door-half,door+half}, {.35F,.29F,.20F,1.F}, {}}, std::move(enter)))
        throw std::logic_error("Missing Dangerous Cavern entrance");
}

} // namespace dangerous_cavern::descent
