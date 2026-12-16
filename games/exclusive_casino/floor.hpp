#pragma once
#include "birch/physics.hpp"
#include "game.hpp"

namespace casino {
using birch::Vec3;
inline constexpr float pi = 3.14159265F, tau = 2 * pi;
inline constexpr Vec3 spawn{0, .03F, -8.65F};
struct Station {
    Place kind;
    Vec3 position;
    float angle{};
    Vec3 local(Vec3 p) const;
};
struct Guest {
    Vec3 position;
    float angle;
    int outfit;
    Place talk = Place::floor;
};
inline constexpr std::array tables{Station{Place::blackjack, {-3.35F, 0, 3.35F}},
                                   Station{Place::roulette, {3.35F, 0, 3.35F}},
                                   Station{Place::craps, {3.95F, 0, 8.25F}}};
inline constexpr float stoolOffset = 1.14F, stoolDepth = 1.32F;
inline constexpr Station creditDesk{Place::credit, {9.92F, 0, -3.66F}, pi / 2};
struct Goon {
    Vec3 position;
    float rest;
    float body = rest, head = rest, attention{};
    bool sight{};
    void step(float target, bool watching);
};
struct CasinoGoons {
    std::array<Goon, 4> guards{{{{9.83F, 0, -5.88F}, pi * .98F},
                                {{9.83F, 0, -1.44F}, pi * .02F},
                                {{-7.84F, 0, -1.52F}, -pi * .44F},
                                {{6.86F, 0, 9.83F}, pi * .26F}}};
    unsigned watching{};
    void step(const birch::PhysicsWorld &physics, Vec3 eye, unsigned tick, int debt);
};
inline constexpr std::array guests{Guest{{-3.35F, 0, 4.73F}, 0, 0},
                                   Guest{{3.35F, 0, 4.73F}, 0, 1},
                                   Guest{{3.95F, 0, 9.63F}, 0, 0},
                                   Guest{{10.88F, 0, 3.9F}, pi / 2, 0},
                                   Guest{{10.91F, 0, -3.66F}, pi / 2, 1},
                                   Guest{{-9.6F, 0, 2.35F}, -pi / 2, 2},
                                   Guest{{-6.6F, 0, 10.6F}, -.65F, 5, Place::influencer},
                                   Guest{{-5.6F, 0, 10.7F}, .75F, 4, Place::tycoon},
                                   Guest{{7.88F, 0, 5.9F}, -1.3F, 5},
                                   Guest{{-7.86F, 0, -5.6F}, 2.5F, 2, Place::valet}};
inline constexpr std::array palms{Vec3{-7, 0, .35F}, Vec3{7, 0, .35F},   Vec3{-10, 0, 9},
                                  Vec3{10, 0, 9},    Vec3{-3.5F, 0, -9}, Vec3{3.5F, 0, -9}};
const char *name(Place kind);
struct Floor {
    Floor();
    birch::PhysicsWorld physics;
    CasinoGoons goons;
    std::vector<std::unique_ptr<birch::SolidBox>> solids;
    std::vector<Station> stations;
    std::unique_ptr<birch::CharacterMotor> motor;
    Place nearby(Vec3 facing) const;
};
} // namespace casino
