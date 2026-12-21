#pragma once

#include <algorithm>
#include <cmath>

namespace bittitan::city_layout {
// Keep the original architectural grid in the builder. Compress only the
// horizontal axes, leaving floor heights and all player physics in metres.
inline constexpr float scale = .70F, extent = 330.5F;
inline constexpr float spacing = (4096.F / 27.F) * scale;
inline constexpr float canalZ = 2.F * spacing;
inline constexpr float lobby = -6.F, roof = lobby + 200.F, deck = roof - 10.F;
inline constexpr float bridgeHalf = 52.F; // architectural units
inline constexpr float shaftX = 36.F * scale, halfCab = 4.F * scale;
inline constexpr float shaft_z(float side) {
    return canalZ + side * 10.F * scale;
}
inline constexpr float lowerDoor = shaftX + halfCab, upperDoor = shaftX - halfCab;
inline constexpr float padDepth = 4.F * scale;

// Both cars run off the replicated match clock. Each stop includes time to
// walk off the platform and a boarding interval for the next group.
struct Lift {
    static constexpr int transfer = 24, dwell = 84, travel = 180, leg = dwell + travel;
    int time;
    bool up;
    explicit Lift(int elapsed, float side)
        : time(elapsed % leg), up(((elapsed / leg) % 2 == 0) == (side > 0)) {}
    float height() const {
        const float t = time < dwell ? 0.F : float(time - dwell) / travel;
        const float u = t * t * (3.F - 2.F * t);
        return up ? lobby + u * (deck - lobby) : deck - u * (deck - lobby);
    }
    static bool in_shaft(float x, float z, float radius) {
        return std::abs(std::abs(x) - shaftX) < halfCab + radius &&
               std::abs(z - shaft_z(x < 0 ? -1.F : 1.F)) < halfCab + radius;
    }
};

// C: the two express cars flank the station concourse above the subway.
namespace hq {
inline constexpr float center = 0.F, shaft = 46.F;
inline constexpr float z = center * scale, carX = shaft * scale, door = carX - halfCab;
inline constexpr float ground = 6.F, rooftop = ground + 150.F, executive = rooftop - 6.F;
inline constexpr float opening = 2.5F * scale;
struct Car {
    static constexpr int slide = 12, transfer = 30, dwell = 168, travel = 8 * 60;
    static constexpr int board = dwell - slide - transfer, exit = slide + transfer;
    static constexpr int leg = dwell + travel;
    int time;
    bool up;
    explicit Car(int elapsed, float side)
        : time(elapsed % leg), up(((elapsed / leg) % 2 == 0) == (side > 0)) {}
    float height() const {
        const float t = std::max(0.F, float(time - dwell) / travel);
        const float progress = t * t * (3.F - 2.F * t);
        return std::lerp(ground, executive, up ? progress : 1.F - progress);
    }
    float door_fraction() const {
        return std::clamp(float(std::min(time, dwell - time)) / slide, 0.F, 1.F);
    }
};
inline bool at_station_lift(float at) {
    return std::abs(at - z) <= halfCab;
}
inline bool in_shaft(float x, float y, float at, float radius) {
    return y >= ground - .5F && y < rooftop - .1F &&
           std::abs(std::abs(x) - carX) < halfCab + radius && std::abs(at - z) < halfCab + radius;
}
} // namespace hq
} // namespace bittitan::city_layout
