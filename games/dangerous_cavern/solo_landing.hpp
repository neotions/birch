#pragma once

#include "orb_travel.hpp"

#include <chrono>
#include <optional>

namespace dangerous_cavern {

// The suspended world still has a body at the last point of departure. Only
// a normal exit to the Brook should resume it there. Walking into Knockwater
// always uses the mouth, even if the player last used Home at the Upfall.
inline bool prepare_solo_landing(birch::WorldPlay &world, bool cave,
                                 std::optional<orbs::Kind> item, auto wait) {
    if (!item && !cave) return true;
    const auto feet = !item ? knockwater::spawn :
                      cave ? orbs::ledge() : world.definition().spawn();
    const auto cell = [](float n) { return static_cast<std::int64_t>(std::floor(n / birch::kWorldVoxelSize)); };
    const birch::CellCoord at{cell(feet.x), cell(feet.y), cell(feet.z)};
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    world.stream_actor_positions(std::span{&feet, 1});
    struct ClearObserver {
        birch::WorldPlay &world;
        ~ClearObserver() { world.stream_actor_positions({}); }
    } clear{world};
    while ((!world.ready() || !world.terrain().ready_around(at)) && std::chrono::steady_clock::now() < limit) {
        world.pump();
        wait();
    }
    return world.relocate_actor(world.player_handle(), feet);
}
} // namespace dangerous_cavern
