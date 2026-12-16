#include "brawl.hpp"
#include "../dangerous_cavern/disciplines.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
namespace dc = dangerous_cavern;
namespace {
constexpr auto melee = dc::Discipline::melee;
constexpr auto special = dc::discipline_spec(melee);
constexpr auto health = birch::Attribute::health;
constexpr Vec3 extent{.29F, 0, .29F};
constexpr auto box(Vec3 p) {
    return birch::Aabb{p - extent, p + extent + Vec3{0, 1.9F, 0}};
}
bool in_lounge(Vec3 p) {
    return p.z > 6.18F && p.x > -4.8F && p.x < 1.38F;
}
} // namespace
Brawl::Brawl(birch::PhysicsWorld &physics)
    : world(physics), woman(world, box(date)), man(world, box(home)) {}
float Brawl::player_health() const {
    return actors.health(player).value_or(0);
}
float Brawl::rival_health() const {
    return actors.health(rival).value_or(0);
}
unsigned Brawl::stamina() const {
    return pool.current;
}
bool Brawl::ready() const {
    return !cooldown && stamina() >= special.cost;
}
bool Brawl::gaze(Vec3 eye, Vec3 aim) const {
    if (!in_lounge(eye))
        return false;
    const auto contact = world.raycast(eye, aim * 4.25F);
    if (!contact)
        return false;
    const auto p = contact->position - date;
    return std::abs(p.x) <= .3F && std::abs(p.z) <= .3F && p.y >= .12F && p.y <= 1.92F;
}
bool Brawl::inRange(Vec3 eye, Vec3 aim) const {
    if (length(at + Vec3{0, 1.35F, 0} - eye) > 1.85F)
        return false;
    const auto ray = world.raycast(eye, aim * 1.85F);
    if (!ray)
        return false;
    const auto p = ray->position - at;
    return std::abs(p.x) <= .30F && std::abs(p.z) <= .30F && p.y > .06F;
}
void Brawl::start(Vec3 feet) {
    if (actors.alive(player))
        actors.destroy(player);
    if (actors.alive(rival))
        actors.destroy(rival);
    player = actors.spawn({feet});
    rival = actors.spawn({at});
    actors.attachAttribute(player, health, dc::discipline_health({0, 16, 16}, melee));
    actors.attachAttribute(rival, health, {0, 27, 27});
    pool = {dc::starting_resource(melee), dc::resourceCap};
    cooldown = 0;
    incoming = {};
    outcome = End::none;
    state = State::chase;
    stare = swing = hit = timer = 0;
}
Cue Brawl::finish(End end) {
    state = State::returning;
    outcome = end;
    timer = 180;
    speech = 440;
    return end == End::lost ? Cue::loss : end == End::won ? Cue::win : Cue::push;
}
void Brawl::move(Vec3 goal, Vec3 feet) {
    const auto delta = Vec3{goal.x - at.x, 0, goal.z - at.z};
    const auto distance = length(delta);
    if (distance < .001F)
        return;
    const auto forward = delta / distance;
    const auto step = std::min(distance, 1.55F / 120.F);
    const Vec3 playerHalf{.32F, 0, .32F};
    std::array obstacles{woman.bounds(),
                         birch::Aabb{feet - playerHalf, feet + playerHalf + Vec3{0, 1.8F, 0}}};
    // These bounds end before the other guests' aisle, craps rail and
    // window patrons. Try lateral steps around the date or the player.
    for (float side : {0.F, -.63F, .63F, -1.5F, 1.5F, -4.F, 4.F}) {
        const auto dir = normalized(forward + Vec3{-forward.z, 0, forward.x} * side);
        const auto next = at + dir * step;
        if (!in_lounge(next) || next.z > 11.35F || !man.translate_to(next - extent, obstacles))
            continue;
        at = next;
        heading = dir;
        actors.setPosition(rival, at);
        walking = true;
        stride += step * 5.6F;
        angle = std::atan2(-dir.x, -dir.z);
        break;
    }
}
Cue Brawl::step(Vec3 feet, Vec3 eye, Vec3 aim, bool watching, Action action) {
    ++clock;
    if (cooldown)
        --cooldown;
    walking = false;
    if (swing)
        --swing;
    if (hit)
        --hit;
    if (timer)
        --timer;
    if (speech)
        --speech;
    if (state == State::idle) {
        stare = watching && !speech && gaze(eye, aim) ? stare + 1 : 0;
        if (stare >= warningAt)
            angle = std::atan2(at.x - feet.x, at.z - feet.z);
        else
            angle = .48F;
        if (stare == stareLimit) {
            start(feet);
            return Cue::bell;
        }
        return stare == warningAt ? Cue::click : Cue::silent;
    }
    if (state == State::returning) {
        if (!timer) {
            if (lengthSquared(at - home) < .0001F)
                state = State::idle;
            else
                move(home, feet);
        }
        return Cue::silent;
    }
    if (!in_lounge(feet))
        return finish(End::escaped);
    actors.setPosition(player, feet);
    Cue sound = Cue::silent;
    bool specialHit = action == Action::second;
    if (!swing && (action == Action::first || specialHit)) {
        const float boost = dc::keen_strike_damage(pool);
        if (!specialHit || ready()) {
            if (specialHit) {
                pool.current -= special.cost;
                cooldown = special.cooldown;
            }
            left = !left;
            power = specialHit ? boost : 1.F;
            swing = 60;
            sound = Cue::swish;
            if (inRange(eye, aim))
                actors.applyHit(player, rival, health, -5.F * power);
        }
    }
    // Dangerous Cavern's TrainingGround encounter uses WorldPlay terrain.
    // Preserve its committed heading, range, telegraph and recovery here
    // with the casino's local colliders and the same 120 Hz combat clock.
    auto flat = Vec3{feet.x - at.x, 0, feet.z - at.z};
    const auto distance = length(flat);
    const auto dir = distance > .01F ? flat / distance : heading;
    const auto from = at + dir * .45F + Vec3{0, 1.26F, 0};
    bool close = distance < 1.43F && std::abs(feet.y) < .72F &&
                 !world.raycast(from, feet + Vec3{0, 1.28F, 0} - from);
    if (rival_health() > 0 && !timer) {
        if (state == State::windup) {
            if (close && dot(dir, heading) > .52F)
                actors.applyHit(rival, player, health, -4.F);
            else {
                pool.current = std::min(pool.maximum, pool.current + dc::avoidanceGain);
                sound = Cue::swish;
            }
            state = State::recover;
            timer = 120;
        } else if (close) {
            state = State::windup;
            timer = 69;
            heading = dir;
            angle = std::atan2(-dir.x, -dir.z);
        } else {
            state = State::chase;
            move(feet, feet);
        }
    }
    facts.clear();
    actors.drainFacts(facts);
    for (const auto &fact : facts) {
        auto *confirmed = std::get_if<birch::EntityHitConfirmed>(&fact);
        if (!confirmed)
            continue;
        if (incoming.record(actors, *confirmed, player, clock)) {
            pool.current -= std::min(pool.current, dc::damageLoss);
        } else if (confirmed->target == rival)
            hit = 31;
        sound = Cue::thump;
    }
    if (player_health() <= 0)
        return finish(End::lost);
    if (rival_health() <= 0)
        return finish(End::won);
    return sound;
}
} // namespace casino
