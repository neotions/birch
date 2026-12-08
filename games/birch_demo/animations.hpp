#pragma once

#include "birch/animation.hpp"
#include "flashlight_item.hpp"

namespace birch_demo {
using birch::AnimationPlayback;
using birch::AnimationTrack;
using birch::EntityHandle;
using birch::Vec3;

struct FlashlightPose {
    EntityHandle owner;
    Vec3 lens;      // View-space metres, +Z forward.
    Vec3 direction; // Also the emitter axis; the head and beam share this pose.
    float gain;

    [[nodiscard]] birch::LightAttachmentPose world(Vec3 eye, Vec3 aim) const noexcept {
        const auto f = birch::normalized(aim);
        const auto r = birch::normalized(birch::cross(Vec3{0.F, 1.F, 0.F}, f));
        const auto u = birch::cross(f, r);
        const auto orient = [&](Vec3 p) { return r * p.x + u * p.y + f * p.z; };
        return {owner, eye + orient(lens), orient(direction), u, gain};
    }
};

class AnimationPresentation {
  public:
    // Existing gameplay handlers remain authoritative. These committed state
    // edges request reusable clip endpoints, not another gameplay event.
    void update(const birch::WorldPlay &play, double seconds) noexcept {
        lever_.advance(seconds);
        lamp_.advance(seconds);
        flashlight_.advance(seconds);
        if (const auto state = play.lever_snapshot()) {
            lever_.retarget(state->leverOn);
            lamp_.retarget(state->lampOn);
        }
        const auto use = flashlight_use(play);
        const auto equipped = play.equipped_world_item();
        if (!use || use->item != equipped || play.player_dead()) {
            flashlightOwner_.reset();
            flashlight_.reset();
            return;
        }
        if (flashlightOwner_ != equipped) {
            flashlightOwner_ = equipped;
            flashlight_.reset();
        }
        const auto *values = play.world_item_attributes(*equipped);
        if (!values || values->base<birch::ItemScalar>(flashlightCharge)
                              .value_or(birch::ItemScalar{}).raw <= 0) {
            // Depletion is a hard cutoff, not an artistic tail.
            flashlight_.reset();
            return;
        }
        flashlight_.retarget(values->effective<bool>(flashlightEnabled).value_or(false));
    }

    [[nodiscard]] float lever_angle() const noexcept {
        return AnimationTrack<float>{-.65F, .65F}.sample(lever_.phase());
    }

    [[nodiscard]] float indicator() const noexcept { return lamp_.phase(); }

    [[nodiscard]] std::optional<FlashlightPose> flashlight() const noexcept {
        if (!flashlightOwner_)
            return {};
        const float phase = flashlight_.phase();
        // Small hand adjustment, not a camera movement. Aim converges toward
        // the center of the view a few metres ahead of the player's hand.
        const auto lens = AnimationTrack<Vec3>{{.29F, -.244F, .68F}, {.282F, -.232F, .69F}}.sample(phase);
        return FlashlightPose{*flashlightOwner_, lens,
            birch::normalized(Vec3{0.F, 0.F, 8.F} - lens), phase};
    }

  private:
    AnimationPlayback lever_{28.0};
    AnimationPlayback lamp_{34.0};
    AnimationPlayback flashlight_{32.0};
    std::optional<EntityHandle> flashlightOwner_;
};
} // namespace birch_demo
