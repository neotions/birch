#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"

#include <algorithm>
#include <functional>
#include <optional>
#include <span>

namespace dangerous_cavern {

// Daytime overworld enemies choose a nearby living participant. A committed
// tell keeps the chosen handle, even if another actor moves into range.
class EncounterParticipants {
  public:
    using Roster = birch_demo::EncounterPlayers;
    using Avoided = birch_demo::PlayerAttackAvoided;

    [[nodiscard]] std::optional<birch::EntityHandle> nearest(
        const birch::WorldPlay &world, birch::Vec3 origin) const {
        if (!roster) return world.player_handle();
        return birch_demo::closest_encounter_player(world, roster(), origin, [](birch::Vec3) { return true; });
    }

    [[nodiscard]] const birch::Entity *active(
        const birch::WorldPlay &world, std::optional<birch::EntityHandle> actor) const {
        if (!actor) return nullptr;
        if (roster) {
            const auto actors = roster();
            if (std::ranges::find(actors, *actor) == actors.end()) return nullptr;
        }
        return world.entities().get(*actor);
    }

    Roster roster;
    Avoided avoided;
};

} // namespace dangerous_cavern
