#include "patrons.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
namespace {
struct Stop {
    Vec3 aisle;
    Place table = Place::floor;
    Vec3 seat{};
};
Stop stool(const Station &station, float side, float lane) {
    const Vec3 seat = station.local({side * stoolOffset, 0, -stoolDepth});
    return {{seat.x, 0, lane}, station.kind, seat};
}
// A clockwise circuit through the open spaces between the furniture.
// The branch to a seat is kept free until its occupant has rejoined the aisle.
constexpr float nearLane = .24F, farLane = 5.4F;
const std::array circuit{stool(tables[0], -1, nearLane), stool(tables[0], 1, nearLane),
                         stool(tables[1], -1, nearLane), stool(tables[1], 1, nearLane),
                         Stop{{6.12F, 0, nearLane}},     Stop{{6.12F, 0, farLane}},
                         stool(tables[2], 1, farLane),   stool(tables[2], -1, farLane),
                         Stop{{-6.12F, 0, farLane}},     Stop{{-6.12F, 0, nearLane}}};
constexpr Vec3 halfWidth{.256F, 0, .256F};
constexpr float spacing = .85F;
constexpr Vec3 approach{0, 0, .65F};
constexpr float smooth(float t) {
    return t * t * (3 - 2 * t);
}
void advance(Patron &p) {
    p.node = (p.node + 1) % circuit.size();
    p.activity = Activity::walking;
}
void sit(Patron &p) {
    p.game.visit(circuit[p.node].table);
    p.activity = Activity::playing;
    p.lastTable = p.game.place;
    p.leaveAfter = p.game.rounds + 2 + (p.id.index + p.game.rounds) % 2;
    p.delay = 62 + p.id.index * 13;
}
} // namespace

Patrons::Patrons(birch::PhysicsWorld &world) {
    struct Arrival {
        std::size_t node;
        int outfit;
        bool seated;
    };
    constexpr std::array arrivals{Arrival{0, 3, true},  Arrival{3, 4, true},  Arrival{7, 5, true},
                                  Arrival{1, 2, false}, Arrival{5, 3, false}, Arrival{8, 4, false},
                                  Arrival{9, 5, false}};
    for (auto visitor : arrivals) {
        const auto &stop = circuit[visitor.node];
        const auto start = visitor.seated ? stop.seat : stop.aisle;
        const auto id = registry.spawn({start});
        auto body = std::make_unique<birch::SolidBox>(
            world, birch::Aabb{start - halfWidth, start + halfWidth + Vec3{0, 1.8F, 0}});
        auto &p = patrons.emplace_back(
            Patron{id, std::move(body), Game(8401 + id.index), visitor.node, visitor.outfit});
        if (visitor.seated) {
            p.seated = 1;
            p.angle = pi;
            sit(p);
        } else {
            // Start one arrival crossing the carpet; others are just approaching tables.
            if (visitor.node == 1 || visitor.node == 9)
                advance(p);
            const Vec3 delta = circuit[p.node].aisle - start;
            p.angle = std::atan2(-delta.x, -delta.z);
        }
    }
}
void Patrons::play(Patron &p) {
    auto &g = p.game;
    if (p.delay) {
        --p.delay;
        return;
    }
    Action intent = Action::none;
    if (!g.busy()) {
        if (g.phase == Phase::result && g.rounds >= p.leaveAfter) {
            g.step(Action::back);
            p.activity = Activity::standing;
            return;
        }
        intent = Action::first;
        if (g.phase == Phase::player)
            intent = total(g.player) < 17 ? Action::first : Action::second;
        else if (g.phase != Phase::point && g.chips >= 10 && g.place != Place::blackjack &&
                 (g.rounds + p.id.index) % 2 == 0)
            intent = Action::second;
        p.reach = 64;
    }
    const auto before = g.rounds;
    g.step(intent);
    if (before != g.rounds) {
        p.reaction = 145;
        p.delay = 216 + 13 * p.id.index;
    } else if (!g.busy())
        p.delay = 85;
}
void Patrons::walk(Patron &p, Vec3 player) {
    const auto &stop = circuit[p.node];
    const auto here = position(p);
    const bool sitting = p.activity == Activity::sitting;
    const bool standing = p.activity == Activity::standing;
    const float pose = std::clamp(p.seated + (sitting ? 1.F : -1.F) / 80, 0.F, 1.F);
    const auto target = (sitting || standing) ? stop.seat - approach * (1 - smooth(pose))
                        : p.activity == Activity::approaching ? stop.seat - approach
                                                              : stop.aisle;
    const auto delta = target - here;
    const float distance = length(delta);
    const float step = (sitting || standing)
                           ? distance
                           : std::min(distance, (1.24F + .06F * (p.id.index % 4)) / 120);
    const auto next = distance > step ? here + delta * (step / distance) : target;
    if (distance > .001F && !sitting && !standing) {
        const float angle = std::atan2(-delta.x, -delta.z);
        p.angle += std::clamp(std::remainder(angle - p.angle, tau), -.068F, .068F);
    }
    p.speed = 0;
    if (next != here) {
        for (const auto &other : patrons) {
            if (other.id == p.id)
                continue;
            const auto at = position(other);
            if (lengthSquared(next - at) < spacing * spacing &&
                lengthSquared(next - at) < lengthSquared(here - at))
                return;
            // Give a departing guest the junction. Without this reservation,
            // two people arriving at right angles can wait on one another.
            if (other.activity == Activity::leaving && p.activity == Activity::walking) {
                const auto junction = circuit[other.node].aisle;
                if (lengthSquared(next - junction) < spacing * spacing &&
                    lengthSquared(next - junction) < lengthSquared(here - junction))
                    return;
            }
        }
        Vec3 radius{.33F, 0, .33F};
        const birch::Aabb keepClear{player - radius, player + radius + Vec3{0, 1.8F, 0}};
        if (!p.body->translate_to(next - halfWidth, {&keepClear, 1}))
            return;
        registry.setPosition(p.id, next);
        if (!sitting && !standing) {
            p.speed = step * 120;
            p.stride = std::fmod(p.stride + step * 5.6F, tau);
        }
    }
    if (sitting || standing) {
        p.seated = pose;
        if (sitting && pose == 1)
            sit(p);
        // A passerby already inside the junction has right of way. Wait
        // clear of the through lane until we can reserve the whole turn.
        if (standing && pose == 0 && std::ranges::none_of(patrons, [&](const Patron &other) {
                return p.id != other.id &&
                       lengthSquared(position(other) - stop.aisle) < spacing * spacing;
            }))
            p.activity = Activity::leaving;
        return;
    }
    if (distance > step)
        return;
    if (p.activity == Activity::approaching) {
        p.angle = pi;
        p.activity = Activity::sitting;
    } else if (p.activity == Activity::walking && stop.table != Place::floor &&
               stop.table != p.lastTable && std::ranges::none_of(patrons, [&](const Patron &other) {
                   return other.node == p.node && other.activity != Activity::walking;
               })) {
        p.activity = Activity::approaching;
    } else
        advance(p);
}
void Patrons::step(Vec3 player) {
    for (auto &p : patrons) {
        if (p.reach)
            --p.reach;
        if (p.reaction)
            --p.reaction;
        if (p.activity == Activity::playing)
            play(p);
        else
            walk(p, player);
    }
}
} // namespace casino
