#pragma once

#include "campaign_protocol.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <numbers>
#include <vector>

namespace dangerous_cavern::campaign {

namespace interpolation_detail {

inline float angle_lerp(float from, float to, float t) noexcept {
    constexpr float turn = 2.F * std::numbers::pi_v<float>;
    return from + std::remainder(to - from, turn) * t;
}

// A jump this large between snapshots is a respawn or teleport, not motion.
inline constexpr float snapDistanceSquared = 4.F * 4.F;

inline EnemyPose blend(const EnemyPose &a, const EnemyPose &b, float t) noexcept {
    if (a.model != b.model || lengthSquared(b.origin - a.origin) > snapDistanceSquared)
        return b;
    auto pose = b; // Discrete flags come from the newer sample.
    pose.origin = birch::lerp(a.origin, b.origin, t);
    // A committed target is discrete even when the body is interpolated.
    pose.yaw = angle_lerp(a.yaw, b.yaw, t);
    for (auto field : {&EnemyPose::seconds, &EnemyPose::phase, &EnemyPose::walkPhase, &EnemyPose::walkWeight,
                       &EnemyPose::charge, &EnemyPose::load, &EnemyPose::strike, &EnemyPose::recovery,
                       &EnemyPose::aura})
        pose.*field = std::lerp(a.*field, b.*field, t);
    return pose;
}

inline ProjectileView ballistic(ProjectileView shot, double seconds) noexcept {
    const auto t = static_cast<float>(std::max(0.0, seconds));
    shot.position = shot.position + shot.velocity * t + shot.acceleration * (.5F * t * t);
    shot.velocity = shot.velocity + shot.acceleration * t;
    if (shot.light)
        shot.light->position = shot.position;
    return shot;
}

} // namespace interpolation_detail

// Presentation of everything the local player doesn't control. Remote actors
// are drawn a short, fixed delay behind the newest snapshot, between the two
// snapshots that bracket that time, so their motion stays continuous whatever
// the arrival jitter. Projectiles follow the host's exact ballistic path.
// Read-only: the host remains the only writer of every pose.
class SnapshotHistory {
  public:
    // About 2.5 snapshot intervals at 60 Hz: enough to bracket ordinary jitter.
    static constexpr double delayTicks = 5.0;
    static constexpr std::size_t capacity = 32;

    void reset() noexcept { samples_.clear(); }

    void push(const PublicView &view) {
        if (!samples_.empty() && view.tick <= samples_.back().tick)
            return;
        samples_.push_back(view);
        while (samples_.size() > capacity)
            samples_.pop_front();
    }

    [[nodiscard]] bool empty() const noexcept { return samples_.empty(); }

    // Players and enemies interpolated at renderTick (fractional host ticks).
    // Membership and discrete state come from the later bracketing snapshot.
    [[nodiscard]] PublicView sample(double renderTick) const {
        if (samples_.empty())
            return {};
        const auto [a, b, t] = bracket(renderTick);
        auto view = *b;
        if (a == b)
            return view;
        for (auto &player : view.players) {
            const auto before = std::ranges::find(a->players, player.actor, &PlayerView::actor);
            if (before == a->players.end() ||
                lengthSquared(player.feet - before->feet) > interpolation_detail::snapDistanceSquared)
                continue;
            player.feet = birch::lerp(before->feet, player.feet, t);
            player.aim = {interpolation_detail::angle_lerp(before->aim.yaw, player.aim.yaw, t),
                          std::lerp(before->aim.pitch, player.aim.pitch, t)};
        }
        if (a->expedition.generation == b->expedition.generation &&
            a->expedition.attempt == b->expedition.attempt) {
            if (lengthSquared(a->expedition.cage - b->expedition.cage) <= interpolation_detail::snapDistanceSquared)
                view.expedition.cage = birch::lerp(a->expedition.cage, b->expedition.cage, t);
            for (auto &enemy : view.expedition.enemies) {
                const auto before = std::ranges::find(a->expedition.enemies, enemy.id, &knockwater::Enemy::id);
                if (before == a->expedition.enemies.end() || before->species != enemy.species ||
                    before->serial != enemy.serial || before->action != enemy.action ||
                    before->phase != enemy.phase || before->phaseTick > enemy.phaseTick ||
                    lengthSquared(before->feet - enemy.feet) > interpolation_detail::snapDistanceSquared)
                    continue;
                enemy.feet = birch::lerp(before->feet, enemy.feet, t);
                enemy.yaw = interpolation_detail::angle_lerp(before->yaw, enemy.yaw, t);
                enemy.progress = std::lerp(before->progress, enemy.progress, t);
                // Lock, serial and phase tick are one host fact. No interpolation of aim.
            }
        }
        for (auto &enemy : view.enemies) {
            const auto before = std::ranges::find(a->enemies, enemy.id, &EnemyView::id);
            if (before == a->enemies.end() ||
                lengthSquared(enemy.feet - before->feet) > interpolation_detail::snapDistanceSquared)
                continue;
            enemy.feet = birch::lerp(before->feet, enemy.feet, t);
            enemy.aimPoint = birch::lerp(before->aimPoint, enemy.aimPoint, t);
            enemy.pose = interpolation_detail::blend(before->pose, enemy.pose, t);
        }
        return view;
    }

    // The local player's own shots are drawn at presentTick, extrapolated from
    // the newest snapshot, so they leave the wand without the remote delay.
    // Everyone else's are drawn at renderTick to stay consistent with the
    // interpolated actors they might hit. A shot missing from the later
    // bracketing snapshot has ended and is not drawn.
    [[nodiscard]] std::vector<ProjectileView> projectiles(double presentTick, double renderTick,
                                                          std::uint64_t self) const {
        std::vector<ProjectileView> shots;
        if (samples_.empty())
            return shots;
        const auto &newest = samples_.back();
        const auto seconds = [](double from, double to) {
            return (to - from) / static_cast<double>(birch::kWorldTicksPerSecond);
        };
        for (const auto &shot : newest.projectiles)
            if (self != 0 && shot.owner == self)
                shots.push_back(interpolation_detail::ballistic(shot, seconds(static_cast<double>(newest.tick), presentTick)));
        const auto [a, b, t] = bracket(renderTick);
        (void)t;
        for (const auto &shot : a->projectiles) {
            if ((self != 0 && shot.owner == self) ||
                std::ranges::find(b->projectiles, shot.id, &ProjectileView::id) == b->projectiles.end())
                continue;
            shots.push_back(interpolation_detail::ballistic(shot, seconds(static_cast<double>(a->tick), renderTick)));
        }
        return shots;
    }

  private:
    struct Bracket {
        const PublicView *a, *b;
        float t;
    };

    // a is the newest sample at or before renderTick, b the next one. Before
    // the oldest or after the newest sample both are that end sample.
    [[nodiscard]] Bracket bracket(double renderTick) const noexcept {
        const auto later = std::ranges::find_if(samples_, [&](const PublicView &view) {
            return static_cast<double>(view.tick) > renderTick;
        });
        if (later == samples_.begin())
            return {&*later, &*later, 0.F};
        if (later == samples_.end())
            return {&samples_.back(), &samples_.back(), 0.F};
        const auto &before = *std::prev(later);
        const auto span = static_cast<double>(later->tick - before.tick);
        const auto t = static_cast<float>((renderTick - static_cast<double>(before.tick)) / span);
        return {&before, &*later, std::clamp(t, 0.F, 1.F)};
    }

    std::deque<PublicView> samples_;
};

} // namespace dangerous_cavern::campaign
