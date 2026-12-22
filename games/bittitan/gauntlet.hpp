#pragma once
#include "birch/entities.hpp"
#include <array>
namespace bittitan::course {
inline constexpr float origin = 600.F;
constexpr birch::Vec3 point(float x, float y, float z) {
    return {origin + x, y, z};
}
inline constexpr auto spawn = point(0, .12F, 12);
// Kilnworks runs down -Z. Each cross section gives the centre and usable
// half-width of the continuous low line. The troughs leave the air line open.
struct Section {
    float z, x, y, halfWidth;
};
inline constexpr std::array<Section, 38> deck{
    {{17, 0, 0, 7},     {3, 0, 0, 7},       {-13, 0, 0, 7},     {-23, 0, -3, 6},
     {-28, 0, -3, 6},   {-39, 0, 0, 8},     {-58, 0, 0, 9},     {-82, 14, -4, 9},
     {-102, 26, -4, 8}, {-123, 26, 1, 8},   {-139, 26, 1, 8},   {-156, 26, -4, 6},
     {-164, 26, -4, 6}, {-182, 26, 1, 8},   {-205, 19, 2, 10},  {-232, -4, 4, 10},
     {-257, -24, 4, 9}, {-279, -24, 4, 8},  {-302, -24, -3, 7}, {-319, -24, -3, 7},
     {-345, -24, 3, 9}, {-366, -14, 3, 10}, {-390, 8, 0, 10},   {-409, 20, 0, 8},
     {-429, 20, 0, 8},  {-447, 20, -5, 6},  {-454, 20, -5, 6},  {-472, 20, 0, 8},
     {-498, 6, 3, 10},  {-523, -14, 6, 10}, {-543, -20, 6, 9},  {-560, -20, 6, 8},
     {-588, -6, 0, 9},  {-610, 6, 0, 8},    {-626, 6, -5, 7},   {-641, 6, -5, 7},
     {-663, 6, 1, 10},  {-689, 6, 1, 10}}};
inline constexpr auto start = deck[1];
inline constexpr Section finish{-676, 6, 1, 10};
inline constexpr float fallLimit = -12;
inline constexpr std::array vents{point(-9, 1, -12),   point(12, 0, -46),   point(-3, -1, -76),
                                  point(38, 1, -101),  point(7, 2, -200),   point(-31, 4, -248),
                                  point(-11, 1, -297), point(-35, 3, -346), point(2, 3, -365),
                                  point(7, 0, -413),   point(20, 2, -502),  point(-32, 6, -532),
                                  point(6, 3, -585),   point(-6, 0, -628)};
struct Hall {
    float x, nearZ, farZ, roof;
};
inline constexpr std::array halls{Hall{26, -109, -189, 19}, Hall{20, -396, -477, 18},
                                  Hall{6, -606, -699, 21}};
inline constexpr std::array splits{-39.F,  -102.F, -182.F, -257.F, -345.F,
                                   -409.F, -472.F, -543.F, -610.F};

// The last plate is for practice. Keep the timed targets along the outside
// of the line, in view on approach to the next banking or launch.
inline constexpr std::array plates{
    point(3.7F, 0, -3),  point(-5, 0, -47), point(19, -4, -102), point(31, 1, -131),
    point(12, 2, -205),  point(2, 4, -232), point(-30, 4, -270), point(-18, -3, -303),
    point(-30, 3, -345), point(2, 0, -390), point(26, 0, -422),  point(14, 0, -472),
    point(-26, 6, -548), point(0, 0, -610), point(0, 1, -669),   point(-4.4F, 0, 6)};

inline constexpr std::array anchors{point(0, 7, -10),    point(13, 10, -85),   point(26, 13, -176),
                                    point(-8, 15, -239), point(-24, 16, -328), point(10, 13, -396),
                                    point(20, 12, -466), point(-18, 17, -536), point(5, 12, -606),
                                    point(6, 13, -652)};
inline constexpr int count = 15, penaltyTicks = 120;
struct Score {
    int started{-1}, raw{}, hits{}, best{}, gate{};
    std::array<bool, plates.size()> down{};
    int adjusted() const {
        return raw + (count - hits) * penaltyTicks;
    }
};
} // namespace bittitan::course
