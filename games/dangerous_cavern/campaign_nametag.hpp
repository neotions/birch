#pragma once

#include "campaign_name.hpp"
#include "campaign_protocol.hpp"
#include "birch/column_runtime.hpp"

#include <optional>

namespace dangerous_cavern::campaign {

// Test sight to the visible head, not the space above it. A low cavern
// ceiling must not hide a player, and a wall cannot expose a floating name.
[[nodiscard]] inline std::optional<birch::Vec3> player_nametag_anchor(
    const birch::ColumnRuntime &terrain, const PlayerView &player, std::uint64_t self, birch::Vec3 eye) {
    if (player.actor == self || !player.connected || !valid_player_name(player.name)) return {};
    const auto offset = player.feet + birch::Vec3{0, 1.43F, 0} - eye;
    const auto distance = length(offset);
    if (!(distance > .01F && distance <= 22.F)) return {};
    const auto sight = terrain.solid_ray(eye, offset / distance, distance);
    if (sight.status != birch::QueryStatus::complete || sight.hit || sight.outsideWorld) return {};
    return player.feet + birch::Vec3{0, 1.72F, 0};
}

} // namespace dangerous_cavern::campaign
