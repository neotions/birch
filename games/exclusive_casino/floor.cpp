#include "floor.hpp"
#include "birch/content.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
void Goon::step(float target, bool watching) {
    // Look first, then turn the shoulders. Track across the yaw wrap without
    // unwinding a full turn when somebody walks behind the desk.
    auto turn = [](float current, float desired, float speed) {
        return std::remainder(
            current + std::clamp(std::remainder(desired - current, tau), -speed, speed), tau);
    };
    attention = std::clamp(attention + (watching ? .035F : -.023F), 0.F, 1.F);
    float goal = watching ? target : rest;
    body = turn(body, goal, .022F);
    head = turn(head, goal, .055F);
    head = body + std::clamp(std::remainder(head - body, tau), -1.04F, 1.04F);
}
void CasinoGoons::step(const birch::PhysicsWorld &physics, Vec3 eye, unsigned tick, int debt) {
    watching = 0;
    constexpr unsigned cycle = 6 * 120;
    for (unsigned i = 0; i < guards.size(); ++i) {
        auto &g = guards[i];
        auto delta = g.position + Vec3{0, 1.74F, 0} - eye;
        if (!debt)
            g.sight = false;
        else if (tick % 12 == 3 * i) {
            auto hit = physics.raycast(eye, delta);
            g.sight = hit && lengthSquared(hit->position - (eye + delta)) < .55F * .55F;
        }
        const unsigned phase = (tick + i * cycle / guards.size()) % cycle;
        const bool looking =
            g.sight && phase * Game::creditLimit < cycle * static_cast<unsigned>(debt);
        g.step(std::atan2(delta.x, delta.z), looking);
        if (looking)
            ++watching;
    }
}
Vec3 Station::local(Vec3 p) const {
    const float s = std::sin(angle), c = std::cos(angle);
    return position + Vec3{c * p.x + s * p.z, p.y, -s * p.x + c * p.z};
}
const char *name(Place kind) {
    switch (kind) {
    case Place::slots:
        return "Severance Slots";
    case Place::blackjack:
        return "Blackjack";
    case Place::roulette:
        return "Roulette";
    case Place::craps:
        return "Craps";
    case Place::bar:
        return "Liquid Assets";
    case Place::club:
        return "VIP Lounge";
    case Place::lift:
        return "Check out";
    case Place::credit:
        return "House Credit";
    case Place::tycoon:
        return "Talk to Chip";
    case Place::influencer:
        return "Talk to Brandi";
    case Place::valet:
        return "Talk to the valet";
    default:
        return "Exclusive Casino";
    }
}
Floor::Floor() {
    auto solid = [&](Vec3 base, float width, float depth, float height = 2.2F) {
        Vec3 half{width * .5F, 0, depth * .5F};
        solids.emplace_back(std::make_unique<birch::SolidBox>(
            physics, birch::Aabb{base - half, base + half + Vec3{0, height, 0}}));
    };
    solid({0, -.5F, 1}, 26, 24, .5F);
    solid({0, 0, -10.2F}, 26, .6F);
    solid({0, 0, -9.78F}, 3.5F, .4F);
    solid({0, 0, 12.1F}, 26, .8F);
    for (float side : {-1.F, 1.F}) {
        solid({side * 12.15F, 0, 1}, .8F, 24);
        for (int i = 0; i < 3; i++) {
            const Station cabinet{
                Place::slots, {side * (3.53F + i * 1.23F), 0, -2.03F - i * 1.12F}, side * .74F};
            stations.push_back(cabinet);
            for (float x : {-.42F, 0.F, .42F})
                solid(cabinet.local({x, 0, 0}), .88F, .89F);
            solid(cabinet.local({0, 0, -1.1F}), .56F, .56F, .82F);
        }
        for (float z : {-7.F, -2.F, 8.F})
            solid({side * 11.6F, 0, z}, 1, 1);
        for (float x : {4.F, 8.F})
            solid({side * x, 0, 11.75F}, .78F, .78F);
        solid({side * 8.5F, 0, -9.36F}, 5.8F, 1.25F);
        for (float x : {7.F, 10.F})
            solid({side * x, 0, -7.65F}, 1.12F, 1.1F, .7F);
    }
    for (auto station : tables) {
        stations.push_back(station);
        solid(station.position, 3.5F, 1.86F, 1.04F);
        for (float x : {-stoolOffset, stoolOffset})
            solid(station.local({x, 0, -stoolDepth}), .58F, .58F, .82F);
    }
    for (Vec3 p : palms)
        solid(p, .92F, .92F);
    stations.push_back(creditDesk);
    solid(creditDesk.position, 1.05F, 3.38F, 1.1F);
    for (const auto &g : goons.guards)
        solid(g.position, .67F, .59F, 2.03F);
    for (auto guest : guests) {
        solid(guest.position, .56F, .48F);
        if (guest.talk != Place::floor)
            stations.push_back({guest.talk, guest.position, guest.angle});
    }
    stations.push_back({Place::bar, {9.63F, 0, 3.9F}, pi / 2});
    solid({9.63F, 0, 3.9F}, 1.14F, 6.4F);
    solid({11.64F, 0, 3.9F}, 1, 6.4F);
    for (float z : {1.7F, 3.15F, 4.6F, 6.05F})
        solid({8.62F, 0, z}, .6F, .6F, .82F);
    stations.push_back({Place::club, {-8.8F, 0, 3.9F}, -pi / 2});
    solid({-8.85F, 0, 3.9F}, .38F, 5.9F);
    solid({-10.6F, 0, 4}, 2.8F, 6.2F);
    stations.push_back({Place::lift, {0, 0, -9.86F}, pi});
    birch::MotorConfig config;
    config.max_speed = 3.9F;
    config.radius = .31F;
    config.step_height = .15F;
    config.jump_height = .5F;
    motor = std::make_unique<birch::CharacterMotor>(physics, config, spawn, birch::SlideConfig{});
}
Place Floor::nearby(Vec3 facing) const {
    const auto feet = motor->position();
    Place closest = Place::floor;
    float best = 0;
    for (auto &station : stations) {
        Vec3 delta = station.position - feet;
        delta.y = 0;
        if (station.kind == Place::club || station.kind == Place::bar)
            delta.z -= std::clamp(delta.z, -2.74F, 2.74F);
        if (station.kind == Place::credit) {
            if (delta.x <= 0)
                continue;
            delta.x -= .51F;
            delta.z -= std::clamp(delta.z, -1.36F, 1.36F);
        }
        if (station.kind == Place::roulette || station.kind == Place::blackjack ||
            station.kind == Place::craps) {
            delta.x -= std::clamp(delta.x, -1.25F, 1.25F);
            delta.z -= std::clamp(delta.z, -.48F, .48F);
        }
        const float dist = length(delta);
        const float alignment = dot(birch::normalized(delta), facing);
        if (dist > 2.65F || alignment < .32F)
            continue;
        if (station.kind == Place::slots &&
            dot(delta, station.local({0, 0, 1}) - station.position) < .05F)
            continue;
        // Two people can share the same window. Favor the one under the
        // crosshair even when the other is half a step closer.
        const float sideways = std::abs(delta.x * facing.z - delta.z * facing.x);
        const float score = alignment + .22F * (2.65F - dist) - .25F * sideways;
        if (score > best) {
            best = score;
            closest = station.kind;
        }
    }
    return closest;
}
} // namespace casino
