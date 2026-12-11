#pragma once

#include "campaign_protocol.hpp"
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
            if (pending_.front().input.sequence == owner.inputAck)
                predictedAtAck = pending_.front().motion;
            pending_.pop_front();
        }
        // Decide whether the host disagrees with what we predicted. Prediction is
        // deterministic, so for the input the host just acknowledged we compare its
        // pose with the pose we computed for that same input; they match unless the
        // host knows something we don't (a wall we haven't streamed, a knockback).
        bool mismatch = restart;
        if (!mismatch) {
            // A new ack is checked against what was predicted for that input.
            // An unchanged ack with a changed pose means the host moved the
            // actor without input (knockback, idle gravity, respawn).
            mismatch = owner.inputAck != lastAck_ ? !predictedAtAck || !close(*predictedAtAck, server)
                                                  : !lastServer_ || !close(*lastServer_, server);
        }
        lastAck_ = owner.inputAck;
        lastServer_ = server;
        if (!mismatch)
            return;
        // Remember where the camera is *drawn* now, so after replaying we can ease
        // from there instead of snapping.
        const auto before = active_ ? std::optional{render_feet(lastPhase_)} : std::nullopt;
        if (!view.restore_actor_motion(*actor_, server)) {
            active_ = false;
            return;
        }
        active_ = true;
        previous_ = current_ = server.motor.feet;
        // Re-apply every input the host hasn't seen yet on top of its pose. Each
        // step also refreshes that input's recorded prediction for the next check.
        for (auto &entry : pending_)
            step(view, entry);
        correction_ = {};
        if (!restart) {
            ++corrections_;
            if (before) {
                // The visible jump we are hiding. A huge one is a teleport or respawn,
                // which should snap, not slide across the map.
                const auto offset = *before - render_feet(lastPhase_);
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
        return render_feet(lastPhase_) + (*eye - body->position);
    }

    [[nodiscard]] std::optional<birch::Vec3> feet() const noexcept {
        return active_ ? std::optional{current_} : std::nullopt;
    }
    [[nodiscard]] bool active() const noexcept { return active_; }
    [[nodiscard]] std::uint64_t corrections() const noexcept { return corrections_; }
    [[nodiscard]] std::size_t pending() const noexcept { return pending_.size(); }

  private:
    struct Pending {
        InputFrame input;
        std::optional<birch::ActorMotion> motion; // Predicted state after this input.
    };

    // Tolerances are far below anything visible (2 mm, 2 cm/s). Prediction and the
    // host run the same motor on the same collision, so a real match is exact; this
    // only absorbs float noise, not genuine disagreement.
    [[nodiscard]] static bool close(const birch::ActorMotion &a, const birch::ActorMotion &b) noexcept {
        return lengthSquared(a.motor.feet - b.motor.feet) <= 2e-3F * 2e-3F &&
               lengthSquared(a.motor.velocity - b.motor.velocity) <= 2e-2F * 2e-2F &&
               a.motor.lowered == b.motor.lowered;
    }

    void step(birch::WorldPlay &view, Pending &entry) {
        previous_ = current_;
        (void)view.step_actor_motor(*actor_, motor_input(entry.input));
        entry.motion = view.actor_motion(*actor_);
        if (entry.motion)
            current_ = entry.motion->motor.feet;
    }

    // Feet drawn this frame: between the last two predicted steps by the fraction
    // of a tick elapsed (so a 240 Hz display doesn't see 120 Hz stair-steps), plus
    // whatever correction is still easing out.
    [[nodiscard]] birch::Vec3 render_feet(double phase) const noexcept {
        return birch::lerp(previous_, current_, static_cast<float>(phase)) + correction_;
    }

    std::optional<birch::EntityHandle> actor_;
    std::deque<Pending> pending_;
    std::optional<birch::ActorMotion> lastServer_;
    std::uint32_t lastAck_{};
    birch::Vec3 previous_{}, current_{}, correction_{};
    double lastPhase_{1.0};
    bool active_{};
    std::uint64_t corrections_{};
};

} // namespace dangerous_cavern::campaign
