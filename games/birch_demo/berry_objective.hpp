#pragma once

#include "birch/world_play.hpp"

#include <cmath>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>

namespace birch_demo {

inline constexpr std::string_view kSurveyBerryId = "hazardous:survey_berry";
inline constexpr std::string_view kSurveyBerryName = "Survey Berry";
inline constexpr birch::CellCoord kBerryPickupCell{488, 0, 96};
inline constexpr birch::CellCoord kBerryFinishCell{498, 0, 928};

// North to south; these positions follow world-space floor heights, not canopy heights.
[[nodiscard]] std::span<const birch::CellCoord> hazardous_berry_route() noexcept;

class BerryObjective {
  public:
    explicit BerryObjective(birch::WorldPlay &play)
        : pickup_(at_ground(play.definition(), kBerryPickupCell) + birch::Vec3{0, .22F, 0}),
          finish_(at_ground(play.definition(), kBerryFinishCell)) {
        using namespace birch;
        static const auto schema = ItemAttributeSchema::create({});
        if (!play.register_world_item({
                .id = std::string{kSurveyBerryId},
                .name = std::string{kSurveyBerryName},
                .schema = schema,
                // Carry it for delivery; the unrelated Moonberry remains the cure.
                .action = [](ItemInstanceAttributes &, WorldItemAction) noexcept { return false; },
                .emitter = {},
                .pickupHalf = {.15F, .13F, .15F},
                .pickupColor = {.90F, .40F, .70F, 1.F},
            }))
            throw std::logic_error("Could not register the Hazardous Realm Survey Berry");

        const auto berry = play.spawn_world_item(kSurveyBerryId, pickup_);
        if (!berry)
            throw std::logic_error("Survey Berry pickup is outside Hazardous Realm");
        const auto objective = play.create_objective(
            "Carry a berry across Hazardous Realm", ObjectiveState::active, pickup_marker());
        if (!objective) {
            (void)play.destroy_world_item(*berry);
            throw std::logic_error("Could not create the Hazardous Realm berry objective");
        }
        berry_ = *berry;
        objective_ = *objective;
    }

    void update(birch::WorldPlay &play) {
        using namespace birch;
        if (!play.ready() || play.player_dead())
            return;

        if (phase_ == Phase::complete) {
            // Keep the completion visible long enough to read and allow the event
            // to dispatch before reopening. Never reset the player or the world.
            if (play.time() - completedAt_ < kWorldTicksPerSecond * 3U / 2U)
                return;
            const auto next = play.spawn_world_item(kSurveyBerryId, pickup_);
            if (!next)
                return; // Stay complete if the replacement could not be spawned.
            if (!play.set_objective_marker(objective_, pickup_marker()) ||
                !play.set_objective_state(objective_, ObjectiveState::active)) {
                (void)play.destroy_world_item(*next);
                return;
            }
            berry_ = *next;
            phase_ = Phase::pickup;
            return;
        }

        // Match the exact current item instance. Arriving empty-handed or
        // carrying a normal Moonberry can never complete/re-complete this run.
        if (!play.owns_world_item(berry_))
            return;
        if (phase_ == Phase::pickup) {
            if (play.set_objective_marker(
                    objective_, ObjectiveMarker{finish_, "Deliver to the south trailhead"}))
                phase_ = Phase::deliver;
            return;
        }

        const auto offset = play.position() - finish_;
        constexpr float finishRadius = 1.65F;
        if (offset.x * offset.x + offset.z * offset.z > finishRadius * finishRadius ||
            std::abs(offset.y) > 1.F)
            return;
        if (!play.set_objective_state(objective_, ObjectiveState::completed))
            return;
        // The possession check and the consume share this simulation phase;
        // only this instance is removed, not any other items or statuses.
        const bool turnedIn = play.destroy_world_item(berry_);
        if (!turnedIn)
            throw std::logic_error("Survey Berry was lost during turn-in");
        phase_ = Phase::complete;
        completedAt_ = play.time();
        ++completedCount_;
    }

    [[nodiscard]] birch::Vec3 pickup_position() const noexcept { return pickup_; }
    [[nodiscard]] birch::Vec3 finish_position() const noexcept { return finish_; }
    [[nodiscard]] birch::EntityHandle berry() const noexcept { return berry_; }
    [[nodiscard]] birch::ObjectiveHandle handle() const noexcept { return objective_; }
    [[nodiscard]] std::uint64_t completion_count() const noexcept { return completedCount_; }

  private:
    enum class Phase { pickup, deliver, complete };

    [[nodiscard]] static birch::Vec3 at_ground(
        const birch::WorldDefinition &world, birch::CellCoord cell) {
        constexpr float scale = birch::kWorldVoxelSize;
        return {(static_cast<float>(cell.x) + .5F) * scale,
                static_cast<float>(world.ground_height(cell.x, cell.z)) * scale,
                (static_cast<float>(cell.z) + .5F) * scale};
    }
    [[nodiscard]] birch::ObjectiveMarker pickup_marker() const {
        return {pickup_, "Pick up the Survey Berry (F)"};
    }

    birch::Vec3 pickup_, finish_;
    birch::EntityHandle berry_{};
    birch::ObjectiveHandle objective_{};
    birch::GrowthTick completedAt_{};
    std::uint64_t completedCount_{};
    Phase phase_{Phase::pickup};
};

} // namespace birch_demo
