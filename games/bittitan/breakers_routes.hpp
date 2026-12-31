#pragma once
#include "breakers.hpp"
#include "birch/physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace bittitan::breakers {
// Road bends, door centers and openings in the perimeter of the two yards.
// Use the same plan coordinates as the colliders so blocked connections drop
// out automatically. The first three nodes are the destinations.
struct Routes {
    static constexpr std::array bends{
        // West road and bent office
        at(72, 231), at(72, 186), at(74, 155), at(80, 135), at(91, 114),
        at(90, 152), at(90, 186), at(95, 199), at(113, 245),
        // North spawn and both sides of the central house
        at(140, 87), at(126, 110), at(111, 127), at(109, 159), at(112, 187),
        at(121, 207), at(125, 169), at(142, 142), at(146, 135), at(147, 171), at(151, 190),
        // East road follows the cliff around the rock to B
        at(157, 107), at(171, 121), at(190, 137), at(214, 140), at(225, 145), at(232, 151),
        at(241, 165), at(244, 180), at(253, 195), at(270, 196), at(280, 210),
        at(278, 230), at(290, 253),
        // South spawn, low road to A, and the passage through the eastern shed
        at(84, 245), at(101, 257), at(125, 255), at(145, 247), at(163, 253),
        at(156, 274), at(175, 272), at(193, 273), at(221, 272), at(231, 272), at(239, 259),
        at(264, 259), at(279, 259),
        // The narrow route to the neutral site goes west of the tower
        at(130, 237), at(126, 223), at(130, 211), at(159, 211), at(188, 221),
        at(208, 228), at(222, 234), at(219, 258)};

    static Vec3 road_point(Vec3 p) {
        return {p.x, ground(p.x, p.z), p.z};
    }

    static constexpr size_t nodeCount = sites.size() + bends.size();
    using Points = std::array<Vec3, nodeCount>;
    static const Points &road_nodes() {
        static const Points points = [] {
            Points result{};
            auto first = std::copy(sites.begin(), sites.end(), result.begin());
            std::transform(bends.begin(), bends.end(), first, road_point);
            return result;
        }();
        return points;
    }

    static constexpr float unreachable = 1.e5F;
    using Costs = std::array<float, nodeCount>;
    std::array<Costs, sites.size()> cost{};
    bool ready{};

    static bool clear(const birch::PhysicsWorld &world, Vec3 from, Vec3 to, bool walker,
                      bool centerline = false) {
        const auto pass = [&](Vec3 a, Vec3 b) {
            // On a slope the floor is closer to the sphere than its vertical height.
            const Vec3 lift{0, walker ? 2.52F : .98F, 0};
            const Vec3 roof{0, 6.5F, 0};
            if (centerline)
                return !world.raycast(a + lift, b - a) &&
                       (!walker || !world.raycast(a + roof, b - a));
            if (world.sweep_sphere(a + lift, b + lift, walker ? 1.9F : .46F))
                return false;
            return !walker || !world.sweep_sphere(a + roof, b + roof, 1.9F);
        };

        // Follow the metre grid over ridges and through dips. Each sample limits
        // the slope of the chord from the last turn. A constant grade needs just
        // one sweep, even on the longest road.
        constexpr float tolerance = .13F;
        const int steps = std::max(1, int(std::ceil(length(to - from))));
        Vec3 start = from, last = from;
        float low = -unreachable, high = unreachable;
        int base = 0;
        for (int i = 1; i <= steps; ++i) {
            const Vec3 point =
                i == steps ? to : road_point(lerp(from, to, float(i) / float(steps)));
            const float slope = (point.y - start.y) / float(i - base);
            if (slope < low || slope > high) {
                if (!pass(start, last))
                    return false;
                start = last;
                base = i - 1;
                low = -unreachable;
                high = unreachable;
            }
            low = std::max(low, (point.y - start.y - tolerance) / float(i - base));
            high = std::min(high, (point.y - start.y + tolerance) / float(i - base));
            last = point;
        }
        return pass(start, to);
    }

    // Fixed geometry for the entire match. Solve once per body size, keeping
    // only distance to the three sites, with no search during combat ticks.
    void build(const birch::PhysicsWorld &world, bool walker) {
        const auto &nodes = road_nodes();
        std::array<Costs, nodeCount> distance{};
        // Preserve the horizontal connection radius on ramps, while charging
        // the actual three-dimensional distance when choosing a route.
        for (size_t i = 0; i < nodes.size(); ++i)
            for (size_t j = 0; j < i; ++j) {
                const auto leg = nodes[i] - nodes[j];
                distance[i][j] = distance[j][i] =
                    leg.x * leg.x + leg.z * leg.z <= 25.F * 25.F &&
                            clear(world, nodes[i], nodes[j], walker)
                        ? length(leg)
                        : unreachable;
            }
        for (size_t k = 0; k < nodes.size(); ++k)
            for (auto &row : distance) {
                const float leg = row[k];
                for (size_t i = 0; i < nodes.size(); ++i)
                    row[i] = std::min(row[i], leg + distance[k][i]);
            }
        std::copy_n(distance.begin(), cost.size(), cost.begin());
        ready = true;
    }

    Vec3 steer(const birch::PhysicsWorld &world, Vec3 feet, int site, bool walker) {
        if (!ready)
            build(world, walker);
        const auto &nodes = road_nodes();
        feet = road_point(feet);
        // Check the most promising leg first so a clear bend ends the search.
        std::array<std::pair<float, size_t>, nodeCount> candidates;
        size_t count = 0;
        for (size_t i = 0; i < nodes.size(); ++i) {
            const auto leg = nodes[i] - feet;
            const float reach = leg.x * leg.x + leg.z * leg.z;
            if (reach < .85F * .85F || reach > 27.F * 27.F || cost[site][i] == unreachable)
                continue;
            // Bias toward the farther visible point on otherwise equal paths.
            candidates[count++] = {cost[site][i] + .97F * length(leg), i};
        }
        std::sort(candidates.begin(), candidates.begin() + count);
        for (size_t i = 0; i < count; ++i) {
            const auto next = nodes[candidates[i].second];
            if (clear(world, feet, next, walker))
                return next;
        }
        // Dodging can put the bot against a wall inside our safety margin.
        // Recover toward an unobstructed centerline before resuming full sweeps.
        Vec3 next = sites[site];
        float best = 18.F;
        for (size_t i = 0; i < count; ++i) {
            const auto point = nodes[candidates[i].second];
            const float leg = length(point - feet);
            if (leg < best && clear(world, feet, point, walker, true)) {
                next = point;
                best = leg;
            }
        }
        return next;
    }
};
} // namespace bittitan::breakers
