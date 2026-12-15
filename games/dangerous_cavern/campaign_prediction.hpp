#pragma once

#include "campaign_protocol.hpp"
#include "birch/world_camera_motion.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>

namespace dangerous_cavern::campaign {

[[nodiscard]] inline birch::ActorMotion actor_motion(const MotionView &view) noexcept {
    return {{view.feet, view.velocity, view.slideRemaining, view.coyoteRemaining, view.bufferRemaining,
             view.lowered, view.slideArmed, view.grounded},
            static_cast<birch::WaterMovement>(view.water)};
}

// Use committed motor samples so reconciliation and lost or replayed inputs
// cannot play a second step. A long gap or discontinuity establishes a baseline.
class CampaignFootsteps {
  public:
    void observe(birch::WorldPlay &world, birch::GrowthTick tick, const std::optional<MotionView> &motion,
                 bool rebase, bool active) {
        auto *sound = world.sound_facts();
        if (!sound || !motion || !active) {
            sample_.reset();
            return;
        }
        if (sample_ && tick <= sample_->tick && !rebase)
            return;
        const auto previous = std::exchange(sample_, Sample{tick, *motion});
        if (rebase || !previous || tick - previous->tick > 24U)
            return;
        const auto ticks = static_cast<unsigned>(tick - previous->tick);
        const auto travel = motion->feet - previous->motion.feet;
        const float longestStep = 14.F * birch::kWorldFixedStep * ticks + .15F;
        if (std::hypot(travel.x, travel.z) > longestStep)
            return;
        using birch::WaterMovement;
        const auto oldWater = static_cast<WaterMovement>(previous->motion.water);
        const auto newWater = static_cast<WaterMovement>(motion->water);
        sound->movement(tick, motion->feet, travel, motion->grounded, previous->motion.grounded,
            oldWater != WaterMovement::dry, newWater != WaterMovement::dry, newWater == WaterMovement::swimming,
            previous->motion.velocity.y, motion->grounded ? world.ground_step_sound(motion->feet) : birch::SoundCue::none,
            ticks);
    }

  private:
    struct Sample { birch::GrowthTick tick; MotionView motion; };
    std::optional<Sample> sample_;
};

// Client-side prediction of the local player's own movement. Each input frame
// is applied at once to a local stand-in actor with the same Birch motor and
// collision the host uses, so the camera moves on the frame the key goes down.
// Inputs the host hasn't applied yet are kept. When an authoritative sample
// disagrees with what was predicted for the same input, the sample is restored
// and those inputs are replayed; the visible difference eases out briefly.
// The host stays the only authority; this changes only what the camera shows.
class LocalMotionPrediction {
  public:
    static constexpr std::size_t maxPending = 240; // Two seconds of unacknowledged input.
    static constexpr double correctionSeconds = .08; // Time constant for easing out a correction.
    static constexpr float snapDistanceSquared = 2.F * 2.F; // Larger errors are teleports.

    // Do not let an old prediction block an authoritative terrain edit or
    // replay a pre-death input into the next life.
    void discard(birch::WorldPlay &view) {
        if (actor_) (void)view.despawn_game_actor(*actor_);
        actor_.reset();
        pending_.clear();
        active_ = false;
        lastServer_.reset();
        correction_ = {};
        camera_ = acknowledgedCamera_ = {};
        previousOffset_ = 0.F;
        grounded_ = false;
    }

    // Call with every newly accepted owner snapshot. rebase marks arrival, a
    // resumed controller or a new visit: the authoritative pose is taken as is.
    void reconcile(birch::WorldPlay &view, const OwnerView &owner, bool rebase) {
        if (!owner.motion || owner.dead || owner.mounted || owner.travelPending || !view.ready()) {
            active_ = false;
            return;
        }
        const auto server = actor_motion(*owner.motion);
        if (!actor_ || !view.entities().get(*actor_)) {
            actor_ = view.spawn_passive_entity(server.motor.feet);
            if (!actor_)
                return;
            rebase = true;
        }
        const bool restart = rebase || !active_;
        std::optional<birch::ActorMotion> predictedAtAck;
        while (!pending_.empty() && pending_.front().input.sequence <= owner.inputAck) {
            if (pending_.front().input.sequence == owner.inputAck) {
                predictedAtAck = pending_.front().motion;
                acknowledgedCamera_ = pending_.front().camera;
            }
            pending_.pop_front();
        }
        // Decide whether the host disagrees with what we predicted. Prediction is
        // deterministic, so for the input the host just acknowledged we compare its
        // pose with the pose we computed for that same input; they match unless the
        // host knows something we don't (a wall we haven't streamed, a knockback).
        // With an unchanged ack the host may have moved the actor without
        // input (knockback, idle gravity, respawn).
        const auto &expected = owner.inputAck != lastAck_ ? predictedAtAck : lastServer_;
        const bool mismatch = restart || !expected || !close(*expected, server);
        const bool snap = restart || !expected ||
                          lengthSquared(expected->motor.feet - server.motor.feet) >= snapDistanceSquared;
        lastAck_ = owner.inputAck;
        lastServer_ = server;
        if (!mismatch)
            return;
        // Remember where the camera is *drawn* now, so after replaying we can ease
        // from there instead of snapping.
        const auto before = render_camera_base(lastPhase_);
        if (!view.restore_actor_motion(*actor_, server)) {
            active_ = false;
            return;
        }
        active_ = true;
        previous_ = current_ = server.motor.feet;
        grounded_ = server.motor.grounded;
        // Rewind the visual state alongside the motor. Replaying a pending
        // stair or landing must never add its camera impulse a second time.
        if (snap)
            acknowledgedCamera_ = {};
        camera_ = acknowledgedCamera_;
        previousOffset_ = camera_.offset();
        // Re-apply every input the host hasn't seen yet on top of its pose. Each
        // step also refreshes that input's recorded prediction for the next check.
        for (auto &entry : pending_)
            step(view, entry);
        correction_ = {};
        if (!restart) {
            ++corrections_;
            if (!snap) {
                // The visible jump we are hiding. A huge one is a teleport or respawn,
                // which should snap, not slide across the map.
                const auto offset = before - render_camera_base(lastPhase_);
                if (lengthSquared(offset) < snapDistanceSquared)
                    correction_ = offset;
            }
        }
    }

    // Applies frames in the order the client generated and sent them.
    void apply(birch::WorldPlay &view, std::span<const InputFrame> frames) {
        for (const auto &frame : frames) {
            Pending entry{frame, {}};
            if (active_)
                step(view, entry);
            pending_.push_back(entry);
            while (pending_.size() > maxPending)
                pending_.pop_front();
        }
    }

    // phase is the fraction of the next input tick already elapsed.
    void advance_presentation(double seconds, double phase) noexcept {
        if (std::isfinite(seconds) && seconds > 0.0)
            correction_ = correction_ * static_cast<float>(std::exp(-seconds / correctionSeconds));
        lastPhase_ = std::isfinite(phase) ? std::clamp(phase, 0.0, 1.0) : 1.0;
    }

    // Camera eye between the last two predicted steps, with any correction.
    [[nodiscard]] std::optional<birch::Vec3> eye(const birch::WorldPlay &view) const {
        if (!active_ || !actor_)
            return {};
        const auto *body = view.entities().get(*actor_);
        const auto eye = view.actor_eye(*actor_);
        if (!body || !eye)
            return {};
        return render_camera_base(lastPhase_) + (*eye - body->position);
    }

    [[nodiscard]] std::optional<birch::Vec3> feet() const noexcept {
        return active_ ? std::optional{current_} : std::nullopt;
    }
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] float walking_stride() const noexcept {
        return active_ && onFoot_ ? camera_.walking_stride() : 0.F;
    }
    [[nodiscard]] std::uint64_t corrections() const noexcept { return corrections_; }
    [[nodiscard]] std::size_t pending() const noexcept { return pending_.size(); }

  private:
    struct Pending {
        InputFrame input;
        std::optional<birch::ActorMotion> motion; // Predicted state after this input.
        birch::WorldCameraMotion camera{};
    };

    // Tolerances are far below anything visible (2 mm, 2 cm/s). Prediction and the
    // host run the same motor on the same collision, so a real match is exact; this
    // only absorbs float noise, not genuine disagreement.
    [[nodiscard]] static bool close(const birch::ActorMotion &a, const birch::ActorMotion &b) noexcept {
        return lengthSquared(a.motor.feet - b.motor.feet) <= 2e-3F * 2e-3F &&
               lengthSquared(a.motor.velocity - b.motor.velocity) <= 2e-2F * 2e-2F &&
               a.motor.lowered == b.motor.lowered && a.motor.grounded == b.motor.grounded;
    }

    void step(birch::WorldPlay &view, Pending &entry) {
        previous_ = current_;
        previousOffset_ = camera_.offset();
        const auto input = motor_input(entry.input);
        (void)view.step_actor_motor(*actor_, input);
        entry.motion = view.actor_motion(*actor_);
        if (entry.motion) {
            const auto &motor = entry.motion->motor;
            current_ = motor.feet;
            camera_.advance(current_ - previous_, grounded_, motor.grounded, input,
                            motor.velocity.y, birch::kWorldFixedStep);
            grounded_ = motor.grounded;
            onFoot_ = entry.motion->water == birch::WaterMovement::dry && !motor.lowered;
        }
        entry.camera = camera_;
    }

    // Interpolate feet and camera together. The motor and its aim reference
    // stay at the resolved pose, independent of the displayed frame rate.
    [[nodiscard]] birch::Vec3 render_camera_base(double phase) const noexcept {
        const auto t = static_cast<float>(phase);
        return birch::lerp(previous_, current_, t) +
               birch::Vec3{0, std::lerp(previousOffset_, camera_.offset(), t), 0} + correction_;
    }

    std::optional<birch::EntityHandle> actor_;
    std::deque<Pending> pending_;
    std::optional<birch::ActorMotion> lastServer_;
    std::uint32_t lastAck_{};
    birch::Vec3 previous_{}, current_{}, correction_{};
    birch::WorldCameraMotion camera_{}, acknowledgedCamera_{};
    float previousOffset_{};
    bool grounded_{};
    double lastPhase_{1.0};
    bool active_{};
    bool onFoot_{};
    std::uint64_t corrections_{};
};

} // namespace dangerous_cavern::campaign
