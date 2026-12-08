#pragma once

#include "birch/world_play.hpp"

#include <stdexcept>

namespace birch_demo {

// Reuse the Environment room's real collision-backed partition. A denied move
// produces no SolidMoved fact, so pressing a blocked control cannot complete it.
class LabObjective {
  public:
    explicit LabObjective(birch::WorldPlay &world) {
        if (const auto placement = world.definition().laboratory_partition()) {
            objective_ = world.create_objective("Raise the Lab partition", birch::ObjectiveState::active,
                birch::ObjectiveMarker{placement->switches.front(), "Partition control"});
            if (!objective_)
                throw std::logic_error("Could not register the Laboratory objective");
            // Observers only propose a command. The following objective fact is
            // delivered in the next batch, never recursively inside this one.
            world.on_solid_moved([&world, id = *objective_, scene = *placement]
                (const birch::EntityRegistry &, const birch::SolidMoved &move,
                 birch::GameplayRules::Commands &commands) {
                if (move.actor != world.player_handle())
                    return;
                const bool opened = move.before.min == scene.closed.min && move.after.min == scene.raisedMinimum;
                const bool closed = move.before.min == scene.raisedMinimum && move.after.min == scene.closed.min;
                if (!opened && !closed)
                    return;
                commands.emplace_back([&world, id, next = opened ? birch::ObjectiveState::completed
                                                                : birch::ObjectiveState::active]
                    (birch::EntityRegistry &) { (void)world.set_objective_state(id, next); });
            });
        }
    }

    [[nodiscard]] std::optional<birch::ObjectiveHandle> handle() const noexcept { return objective_; }

  private:
    std::optional<birch::ObjectiveHandle> objective_;
};

} // namespace birch_demo
