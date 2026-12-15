#pragma once

#include "knockwater_state.hpp"

#include <array>
#include <string_view>

namespace dangerous_cavern::knockwater {
enum EnemyAction : std::uint8_t {
    prowl,
    pursue,
    loadRush,
    loadBolt,
    rush,
    recover,
    loadSweep,
    sweep,
    releaseBolt
};
inline constexpr std::string_view enemy_name(Species species) noexcept {
    switch (species) {
    case Species::shade:
        return "Night Shade";
    case Species::skipper:
        return "Slate Skipper";
    case Species::creelback:
        return "Creelback";
    case Species::knock:
        return "Old Knock";
    case Species::hart:
        return "The Hollow Hart";
    case Species::echo:
        return "Echo";
    }
    return {};
}

struct EnemyRole {
    std::string_view name, clue;
};
inline constexpr EnemyRole enemy_role(Species species) noexcept {
    switch (species) {
    case Species::skipper: return {"Skirmisher", "Leaps across gaps to close in."};
    case Species::creelback: return {"Defender", "Guards its front. Sweeps up close."};
    case Species::shade: return {"Harrier", "Pressures distant players with bolts."};
    case Species::hart: return {"Charger", "Its rush can carry it into the ribs."};
    default: return {};
    }
}
struct HuntProfile {
    float health, eye, speed, reach, damage;
    unsigned load, recovery;
};
inline constexpr HuntProfile profile(Species species) noexcept {
    switch (species) {
    case Species::shade:
        return {45, 1.65F, 6.3F, 8, 13, 90, 85};
    case Species::skipper:
        return {52, .56F, 6.8F, 5.8F, 16, 57, 107};
    case Species::creelback:
        return {72, .83F, 4.9F, 2.8F, 22, 88, 148};
    case Species::knock:
        return {420, 1.03F, 4.1F, 10, 24, 106, 282};
    case Species::hart:
        return {780, 2.1F, 6.8F, 16.F, 32, 132, 117};
    case Species::echo:
        return {};
    }
    return {};
}
struct Formation {
    std::array<Species, 4> members{};
    unsigned count{};
    template <class... Types>
    constexpr explicit Formation(Types... actors) : members{actors...}, count(sizeof...(actors)) {}
};
// The last encounter is the Hart seen through the trees. It leaves no second
// health pool to farm before the Tarn. The optional pool is outside this list.
inline constexpr auto formations = [] {
    using enum Species;
    return std::array{Formation{skipper},
                      Formation{shade},
                      Formation{skipper, skipper},
                      Formation{shade},
                      Formation{creelback, shade},
                      Formation{skipper, creelback},
                      Formation{shade, shade},
                      Formation{skipper, creelback, shade},
                      Formation{skipper, skipper, skipper, creelback},
                      Formation{shade, shade},
                      Formation{creelback, skipper},
                      Formation{shade, shade, shade},
                      Formation{creelback, skipper, skipper},
                      Formation{}};
}();
inline constexpr std::array<Vec3, 4> denOffsets{Vec3{}, Vec3{2.7F, 0, 1.4F}, Vec3{-2.8F, 0, 1.2F},
                                                Vec3{.5F, 0, -3.6F}};
inline constexpr float crownWidth = 1.40F;
inline constexpr float auraRadius = 1.45F;
} // namespace dangerous_cavern::knockwater
