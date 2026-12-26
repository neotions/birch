#pragma once

#include "birch/physics.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace bittitan::olympus {
// A Tank Farm, B Launch Cradle, C Railhead, D Cold Plant, E Brake House.
// Use the playable decks, not the basalt height underneath each platform.
inline constexpr float wireDatum = 768.F;
inline constexpr std::array<birch::Vec3, 5> objectives{
    {{96, 1134.25F, 208}, {101, 1050, -24}, {104, 560, -145}, {96, 1165.25F, 368}, {96, 804, -60}}};
struct Approach {
    float west, east, lane;
};
inline constexpr std::array<Approach, 5> approaches{
    {{50, 142, 207}, {54, 170, -17}, {44, 172, -143}, {48, 144, 368}, {50, 156, -69}}};
// Distribute opposing pairs across all five terraces, including the first
// human pair at the launch cradle. Keep adjacent pilot pads distinct.
inline constexpr std::array orders{1, 0, 2, 3, 4, 1, 0, 2, 3, 4, 1, 4, 0, 2, 3, 1};
inline int assignment(int seat) {
    return orders[(seat - 1) / 2];
}
inline birch::Vec3 spawn(int seat) {
    const int k = assignment(seat);
    const auto route = approaches[k];
    // Three files per bay. The fourth Launch Cradle pair starts one row behind.
    const int file = (seat - 1) / 10;
    const float depth = file == 3 ? 19.F : 16.F;
    const float x = seat % 2 ? route.west - depth : route.east + depth;
    // Give the first pair an open view down the aisle.
    constexpr std::array offsets{0.F, -3.F, 3.F, 0.F};
    return {x, objectives[k].y + .12F, route.lane + offsets[file]};
}
inline birch::Vec3 approach(birch::Vec3 feet, int k, birch::Vec3 target) {
    const float lane = approaches[k].lane;
    const float dx = feet.x - objectives[k].x;
    // Cut through the breaks between tank supports and around the cable drums.
    if (std::abs(dx) > 9.F) {
        target.z = lane;
        target.x = objectives[k].x;
        if (k == 0 && dx > 12.F)
            target.z = 202;
    }
    return target;
}

// The two counterweights meet at the brake house. Stationary boarding
// plates end at z -116. The cages travel just outside the deck edge.
inline constexpr std::array levels{560.F, 804.F, 1050.F, 804.F};
inline constexpr std::array shafts{160.F, 176.F};
inline constexpr int dwell = 180, travel = 480, leg = dwell + travel, transfer = 30;
inline constexpr float halfWidth = 7.5F, halfLength = 8.F;
inline constexpr int floors = 3;
// The visual and physical car share these four hulls. The sill meets the
// fixed deck at z = -116, with no step or gap for the pilot capsule.
struct Part {
    birch::Vec3 center, size;
    birch::Aabb bounds() const {
        return {center - size * .5F, center + size * .5F};
    }
};
struct Car {
    int time;
    birch::Vec3 deck;
    Car(int tick, int index) : time(tick % leg) {
        const int stop = (tick / leg + 2 * index) % 4;
        const float t =
            std::clamp(float(time - dwell - transfer) / (travel - 2 * transfer), 0.F, 1.F);
        const float y = std::lerp(levels[stop], levels[(stop + 1) % 4], t * t * (3 - 2 * t));
        deck = {shafts[index], y, -124.F};
    }
    bool docked(float y) const {
        return deck.y == y;
    }
    std::array<Part, 4> hulls() const {
        return {{{deck + birch::Vec3{0, -.75F, 0}, {2 * halfWidth, 1.5F, 2 * halfLength}},
                 {deck + birch::Vec3{0, .8F, -7.75F}, {15, 1.6F, .5F}},
                 {deck + birch::Vec3{-7.25F, .8F, 0}, {.5F, 1.6F, 16}},
                 {deck + birch::Vec3{7.25F, .8F, 0}, {.5F, 1.6F, 16}}}};
    }
    Part gate(float y) const {
        // Retract into the fixed deck while the car is at this stop.
        return {{deck.x, y + (docked(y) ? -.9F : .9F), -115.7F}, {15.8F, 1.8F, .55F}};
    }
};

struct Hoist {
    std::array<std::unique_ptr<birch::SolidBox>, 4 + floors> bodies;
    void sync(birch::PhysicsWorld &world, const Car &car) {
        size_t i = 0;
        const auto place = [&](Part part) {
            auto &body = bodies[i++];
            if (!body)
                body = std::make_unique<birch::SolidBox>(world, part.bounds());
            else if (body->bounds().min != part.bounds().min)
                (void)body->translate_to(part.bounds().min);
        };
        for (const auto &part : car.hulls())
            place(part);
        for (int j = 0; j < floors; ++j)
            place(car.gate(levels[j]));
    }
};
} // namespace bittitan::olympus
