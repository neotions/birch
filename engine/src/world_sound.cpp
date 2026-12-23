#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>

namespace birch {

void WorldSoundFacts::emit(std::uint64_t tick, SoundCue cue, SoundCue surface, Vec3 at,
                           float strength, std::uint64_t source, GameSoundId gameCue) {
    if (lastTick_ != tick) {
        order_ = 0;
        lastTick_ = tick;
    }
    if (size_ == events_.size()) {
        ++dropped_;
        return;
    }
    events_[(read_ + size_++) % events_.size()] =
        {session_, tick, source, at, cue, surface, order_++, strength, gameCue};
}

std::optional<SoundEvent> WorldSoundFacts::pop() {
    if (!size_)
        return {};
    const auto result = events_[read_];
    read_ = (read_ + 1) % events_.size();
    --size_;
    return result;
}

void WorldSoundFacts::reset_contact() {
    fallSpeed_ = stepPhase_ = 0.F;
    read_ = size_ = 0;
}

void WorldSoundFacts::movement(std::uint64_t tick, Vec3 feet, Vec3 travel, bool grounded,
                               bool wasGrounded, bool wasWet, bool wet, bool swimming,
                               float preVelocity, SoundCue support, unsigned elapsedTicks) {
    if (!wasWet && wet)
        emit(tick, SoundCue::splash, SoundCue::wet, feet, .65F);
    if (!wasGrounded)
        fallSpeed_ = std::min(fallSpeed_, preVelocity);
    if (!wasGrounded && grounded && !swimming && fallSpeed_ < -2.6F && support != SoundCue::none) {
        emit(tick, SoundCue::landing, wet ? SoundCue::wet : support, feet,
             std::clamp(-fallSpeed_ / 5.F, .4F, 1.F));
        stepPhase_ = 0.F;
    }
    if (grounded)
        fallSpeed_ = 0.F;
    if (!grounded || !wasGrounded || swimming || support == SoundCue::none)
        return;
    const float horizontal = std::hypot(travel.x, travel.z);
    if (horizontal < .0015F)
        return;
    // Each tick earns a fraction of a step from actual travel. Blend spacing
    // by speed so a change of gait doesn't turn banked travel into a burst.
    constexpr float walkSpeed = 5.6F, sprintSpeed = 10.15F;
    const float speed = horizontal / (kWorldFixedStep * static_cast<float>(std::max(1U, elapsedTicks)));
    const float pace = std::clamp((speed - walkSpeed) / (sprintSpeed - walkSpeed), 0.F, 1.F);
    const float spacing = wet ? 2.60F : std::lerp(2.43F, 3.08F, pace);
    stepPhase_ += horizontal / spacing;
    if (stepPhase_ >= 1.F) {
        stepPhase_ -= 1.F;
        const auto cue = wet ? SoundCue::wet : support;
        emit(tick, cue, cue, feet, .78F);
    }
}

bool WorldSoundFacts::call_due(std::uint64_t tick) const { return tryCall_ || tick >= callAt_; }

void WorldSoundFacts::item_action(std::uint64_t tick, Vec3 position, SoundCue cue) {
    if (cue != SoundCue::none && cue < SoundCue::count)
        emit(tick, cue, SoundCue::none, position, 1.F);
}

void WorldSoundFacts::game_cue(std::uint64_t tick, Vec3 position, GameSoundId id, float strength) {
    if (id != 0 && std::isfinite(strength) && strength > 0.F)
        emit(tick, SoundCue::none, SoundCue::none, position, strength, 0, id);
}

void WorldSoundFacts::hit_confirm(std::uint64_t tick, Vec3 position, bool critical) {
    emit(tick, critical ? SoundCue::hitCritical : SoundCue::hitConfirm, SoundCue::none, position, 1.F);
}

void WorldSoundFacts::call(std::uint64_t tick, std::uint64_t source, Vec3 position) {
    emit(tick, SoundCue::loon, SoundCue::none, position, 1.F, source);
    callAt_ = tick + 7800 + (tick * 17U + source) % 3600;
    tryCall_ = false;
}

namespace {
CellCoord contact_cell(Vec3 at) {
    at = at / kWorldVoxelSize;
    return {static_cast<std::int64_t>(std::floor(at.x)), static_cast<std::int64_t>(std::floor(at.y)),
            static_cast<std::int64_t>(std::floor(at.z))};
}
}

SoundCue WorldPlay::ground_step_sound(Vec3 feet) const {
    // Edge contacts can use the flat sole's support just off the motor center.
    const auto sole = feet - Vec3{0, .065F, 0};
    constexpr std::array samples{Vec3{}, Vec3{.16F, 0, 0}, Vec3{-.16F, 0, 0},
                                 Vec3{0, 0, .16F}, Vec3{0, 0, -.16F}};
    for (const auto offset : samples) {
        const auto material = terrain_.resident_material(contact_cell(sole + offset));
        if (material && definition_.materials()[*material].solid)
            return definition_.step_sound(*material);
    }
    return SoundCue::none;
}

void WorldPlay::record_sound_contact(Vec3 current, Vec3 travel, bool wasGrounded, bool wasWet,
                                     float preVelocity) {
    if (!sound_)
        return;
    const auto surface = grounded() ? ground_step_sound(current) : SoundCue::none;
    sound_->movement(tick_, current, travel, grounded(), wasGrounded, wasWet,
                     waterMovement_ != WaterMovement::dry, waterMovement_ == WaterMovement::swimming,
                     preVelocity, surface);
    if (!sound_->call_due(tick_))
        return;
    const auto definitions = definition_.residents();
    for (std::size_t i = 0; i < definitions.size(); ++i) {
        const auto &item = definitions[i];
        if (!item.loonCall || !residentFigures_[i])
            continue;
        const auto handle = *residentFigures_[i];
        const auto origin = resident_pose(item).point + Vec3{0, .16F, 0};
        if (entities_.get(handle) && terrain_.liquid_depth(origin) <= 0.F) {
            const auto source = (std::uint64_t{handle.generation} << 32U) | handle.index;
            sound_->call(tick_, source, origin);
            break;
        }
    }
}

SoundSnapshot WorldPlay::sound_snapshot(Vec3 forward, bool paused) const {
    SoundSnapshot snapshot;
    if (!sound_ || !ready())
        return snapshot;
    snapshot.session = sound_->session();
    snapshot.tick = tick_;
    snapshot.listener = eye();
    snapshot.forward = forward;
    snapshot.submerged = underwater_;
    snapshot.paused = paused;
    for (const auto sources : {definition_.shore_sounds(), terrain_.flow_sounds()})
        for (const auto &source : sources) {
            if (snapshot.count == snapshot.sources.size())
                return snapshot;
            snapshot.sources[snapshot.count++] = source;
        }
    return snapshot;
}

} // namespace birch
