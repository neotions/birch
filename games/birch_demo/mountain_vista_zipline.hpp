#pragma once

#include "mountain_vista_zipline_layout.hpp"
#include "birch/world_play.hpp"

#include <memory>
#include <stdexcept>

namespace birch_demo {

// One authored ride, built on the same attach/step/dismount contract a
// different game could drive with a vehicle controller.
class VistaZipline {
  public:
    static constexpr float hang = 2.4F;
    static constexpr float deckClearance = .06F;

    explicit VistaZipline(birch::WorldPlay &play) : state_(std::make_shared<State>()) {
        using namespace birch;
        const auto start = board_pose();
        const auto carrier = play.spawn_passive_entity(start);
        if (!carrier)
            throw std::logic_error("Could not create the Mountain Vista zip line trolley");
        state_->carrier = *carrier;
        state_->feet = start;
        const auto handle = start+Vec3{0.F,1.45F,0.F};
        if (!play.add_interaction_prop(
                {"Zip line", {handle-Vec3{.14F,.14F,.23F},handle+Vec3{.14F,.14F,.23F}},
                 {.69F,.45F,.18F,1.F},{}},
                [&play, weak = std::weak_ptr<State>(state_)](EntityHandle actor) {
                    const auto state = weak.lock();
                    if (!state || state->phase != Phase::idle || actor != play.player_handle() ||
                        lengthSquared(play.position()-board_pose()) > 2.25F)
                        return;
                    if (play.try_mount(state->carrier,board_pose()))
                        state->phase = Phase::depart;
                }))
            throw std::logic_error("Could not add the Mountain Vista zip line boarding grip");
    }

    void step(birch::WorldPlay &play) {
        using namespace birch;
        auto &s = *state_;
        if (s.phase == Phase::idle || !play.ready())
            return;
        if (play.mounted_on() != s.carrier) {
            if (play.try_reset_unoccupied_mount(s.carrier,board_pose())) {
                s.feet = board_pose();
                s.phase = Phase::idle;
            }
            return;
        }
        const auto target = s.phase == Phase::depart ? launch_pose()
                          : s.phase == Phase::cross ? arrival_pose() : exit_pose();
        const auto remaining = target-s.feet;
        const auto distance = length(remaining);
        const auto stepSize = kWorldFixedStep*(s.phase == Phase::cross ? 9.6F : 3.4F);
        const auto next = distance <= stepSize ? target : s.feet+remaining*(stepSize/distance);
        // Do not advance the timeline through an unloaded or obstructed cell.
        if (!play.try_step_mount(s.carrier,next))
            return;
        s.feet = next;
        if (distance > stepSize)
            return;
        if (s.phase == Phase::depart)
            s.phase = Phase::cross;
        else if (s.phase == Phase::cross)
            s.phase = Phase::arrive;
        else
            (void)play.try_dismount(s.carrier,exit_pose());
    }

    [[nodiscard]] birch::Vec3 trolley() const noexcept {
        if (state_->phase == Phase::cross)
            return state_->feet+birch::Vec3{0.F,hang,0.F};
        return state_->phase == Phase::arrive
            ? vista_zipline::world_position(vista_zipline::landingAnchor)
            : vista_zipline::world_position(vista_zipline::launchAnchor);
    }

    [[nodiscard]] static birch::Vec3 board_pose() noexcept {
        return vista_zipline::world_position(vista_zipline::boardingFeet)+
               birch::Vec3{0.F,deckClearance,0.F};
    }
    [[nodiscard]] static birch::Vec3 launch_pose() noexcept {
        return vista_zipline::world_position(vista_zipline::launchAnchor)-birch::Vec3{0.F,hang,0.F};
    }
    [[nodiscard]] static birch::Vec3 arrival_pose() noexcept {
        return vista_zipline::world_position(vista_zipline::landingAnchor)-birch::Vec3{0.F,hang,0.F};
    }
    [[nodiscard]] static birch::Vec3 exit_pose() noexcept {
        return vista_zipline::world_position(vista_zipline::exitFeet)+
               birch::Vec3{0.F,deckClearance,0.F};
    }

  private:
    enum class Phase { idle, depart, cross, arrive };
    struct State { birch::EntityHandle carrier; birch::Vec3 feet; Phase phase = Phase::idle; };
    std::shared_ptr<State> state_;
};

} // namespace birch_demo
