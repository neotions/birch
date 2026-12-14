#pragma once
#include "birch/entities.hpp"
#include <array>
namespace bittitan::course {
inline constexpr float origin = 600.F;
constexpr birch::Vec3 point(float x, float y, float z) {
    return {origin + x, y, z};
}
inline constexpr auto spawn = point(0, .12F, 12);
// Positions denote the feet of freestanding optical targets. The last is a practice plate.
inline constexpr std::array plates{
    point(3.7F, 0, -3),    point(.4F, 0, -10),      point(-.7F, 2.7F, -26), point(-3.3F, 0, -38),
    point(3.8F, 0, -59),   point(6.6F, 2, -82),     point(-4, 3.4F, -112),  point(6.5F, 3.4F, -135),
    point(-6, 3.4F, -151), point(5.5F, 3.4F, -173), point(-4, 3.4F, -200),  point(4.6F, 3.4F, -220),
    point(-5, 3.4F, -236), point(5, 4.9F, -264),    point(5, 11.F, -316),   point(-4.4F, 0, 6)};
struct Gate {
    float z, x, halfWidth, minY;
};
inline constexpr std::array splits{Gate{-32, 0, 6, -.55F},      Gate{-56, 0, 6, -.4F},
                                   Gate{-78, 2.4F, 6, 1.65F},   Gate{-116, -4, 4.2F, 3.F},
                                   Gate{-143, 4.2F, 4.4F, 3.F}, Gate{-176, 2, 7, 3.F},
                                   Gate{-203, -2, 6.6F, 3.F},   Gate{-232, -4, 5, 3.F},
                                   Gate{-262, 3, 7, 4.4F},      Gate{-298, -3, 6, 8.5F}};
inline constexpr Gate finish{-324, 3, 5, 10.6F};
// Front-facing winch pads use real solids. The same line can latch onto
// any reachable part of the course, including walls and platform edges.
inline constexpr std::array anchors{
    point(0, 7.F, -10),    point(2, 7.F, -79),    point(-4, 12.F, -117), point(4, 12.F, -146),
    point(-2, 13.F, -192), point(-4, 13.F, -235), point(-3, 17.F, -292)};
inline constexpr int count = 15, penaltyTicks = 120;
struct Score {
    int started{-1}, raw{}, hits{}, best{}, gate{};
    std::array<bool, plates.size()> down{};
    int adjusted() const {
        return raw + (count - hits) * penaltyTicks;
    }
};
} // namespace bittitan::course
