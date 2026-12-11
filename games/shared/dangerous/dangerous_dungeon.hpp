#pragma once

// Dangerous Realm authored data. Engine systems know only entity handles,
// attribute ranges, interaction props, objective state, and voxel geometry.
#include "dangerous_encounters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace birch_demo::dangerous_dungeon {
using namespace birch;

constexpr Vec3 metres(float x, float y, float z) noexcept {
    return Vec3{x, y, z} * kWorldVoxelSize;
}

enum class Mob { shade, giant, lanternShade, glassback, sporeBell, prismShade, cinderback, highwayman };

struct BoltStyle {
    float speed, lifetime, radius;
    Color color;
    Vec3 light;
};

struct EnemyProfile {
    std::string_view name;
    float health;
    float notice, lose, leash;
    std::uint32_t noticeHold;
    float reach, arc, damage;
    std::uint32_t windup, recovery;
    std::optional<BoltStyle> bolt{};
};
inline constexpr std::array enemyProfiles{
    EnemyProfile{"Night Shade", 45.F, 9.F,11.F,12.F,24U, 8.F,0.F,13.F,90U,145U,
                 BoltStyle{8.8F,1.12F,3.8F,{.77F,.44F,1.F,1.F},{1.15F,.40F,2.25F}}},
    EnemyProfile{"Cave Giant", 100.F, 7.5F,9.F,10.5F,48U, 2.8F,.63F,17.F,72U,124U},
    EnemyProfile{"Lantern Shade", 36.F, 9.F,11.F,12.F,24U, 7.8F,0.F,11.F,62U,175U,
                 BoltStyle{6.6F,1.25F,3.7F,{1.F,.57F,.22F,1.F},{2.15F,.77F,.21F}}},
    EnemyProfile{"Glassback", 54.F, 4.F,5.5F,6.5F,36U, 1.65F,.42F,13.F,86U,150U},
    EnemyProfile{"Spore Bell", 39.F, 5.F,6.F,7.F,30U, 2.4F,-1.F,8.F,64U,180U},
    EnemyProfile{"Prism Shade", 42.F, 9.5F,11.5F,13.F,28U, 8.3F,0.F,9.F,77U,146U,
                 BoltStyle{8.F,1.12F,3.2F,{.42F,.94F,1.F,1.F},{.36F,1.32F,2.12F}}},
    EnemyProfile{"Cinderback", 68.F, 5.F,6.F,7.F,42U, 2.15F,.55F,16.F,103U,166U},
    EnemyProfile{"Highwayman", 50.F, 8.F,11.F,10.F,36U, 1.9F,.56F,11.F,52U,115U},
};

[[nodiscard]] constexpr const EnemyProfile &profile(Mob kind) noexcept {
    return enemyProfiles[static_cast<std::size_t>(kind)];
}
constexpr bool shade(Mob mob) noexcept { return mob == Mob::shade; }
constexpr bool caster(Mob mob) noexcept { return profile(mob).bolt.has_value(); }
constexpr float auraRadius = 1.45F;
constexpr float auraDamage = 7.F;

// Eye color and size ramp together, from a muted tint to near-white.
inline Color casting_eye(Mob kind, float charge) noexcept {
    const auto &tint = profile(kind).bolt->color;
    return {std::lerp(tint.r*.44F,1.F,charge), std::lerp(tint.g*.44F,.95F,charge),
            std::lerp(tint.b*.44F,1.F,charge), 1.F};
}

constexpr bool shell(Mob mob) noexcept { return mob == Mob::glassback || mob == Mob::cinderback; }

struct EnemySpec {
    Mob kind;
    Vec3 feet;
    float yaw = -1.26F;
    bool superior{};
    float intensity = 1.F;
};
// Individually authored stations in deck order. There is no "all mobs in
// world" gate; group ranges below reference exactly these occupants.
inline constexpr std::array enemies{
    // Rib Vault: break the ranged line or step through the rotating gaps.
    EnemySpec{Mob::shade,        metres(116.5F,50.F,55.5F), .25F},
    EnemySpec{Mob::lanternShade, metres(127.5F,50.F,61.5F), .87F},
    EnemySpec{Mob::sporeBell,    metres(140.5F,50.F,54.5F), 2.3F},
    // Mirror Basin: bait the faster cyan bolt across the gap.
    EnemySpec{Mob::glassback,    metres(190.5F,30.F,106.5F), .1F},
    EnemySpec{Mob::prismShade,   metres(202.5F,30.F,116.5F), -1.2F},
    EnemySpec{Mob::shade,        metres(213.5F,30.F,115.5F), -2.9F},
    // Amber Orchard: use the trees to break incoming bolts between groups.
    EnemySpec{Mob::sporeBell,    metres(166.5F,36.F,190.5F), -.25F},
    EnemySpec{Mob::cinderback,   metres(175.5F,36.F,203.5F), -1.28F},
    EnemySpec{Mob::lanternShade, metres(187.5F,36.F,198.5F), -2.3F},
    // Silt Kiln: giant wind-up plus a pair of close bloom hazards.
    EnemySpec{Mob::glassback,    metres(67.5F,28.F,197.5F), .4F},
    EnemySpec{Mob::giant,        metres(82.5F,28.F,204.5F), -1.28F},
    EnemySpec{Mob::sporeBell,    metres(91.5F,28.F,194.5F), -2.8F},
    EnemySpec{Mob::sporeBell,    metres(75.5F,28.F,204.5F), -.9F},
    // The Husk: a big anchor, with a shooter and two different close threats.
    EnemySpec{Mob::shade,        metres(45.5F,43.F,112.5F), -.33F},
    EnemySpec{Mob::giant,        metres(55.5F,43.F,106.5F), -.4F},
    EnemySpec{Mob::prismShade,   metres(63.5F,43.F,99.5F), -.7F},
    EnemySpec{Mob::cinderback,   metres(52.5F,43.F,93.5F), .45F},
};

struct Reliquary {
    Vec3 feet, roomCenter, approach;
    const char *roomName;
    std::size_t firstGuard, guardCount;
};
inline constexpr std::array reliquaries{
    Reliquary{metres(128.5F,50.F,46.5F), metres(128.F,50.F,52.F), metres(128.5F,50.F,44.3F),
              "Rib Vault", 0U,3U},
    Reliquary{metres(207.5F,30.F,107.5F), metres(202.F,30.F,109.F), metres(207.5F,30.F,105.3F),
              "Mirror Basin", 3U,3U},
    Reliquary{metres(185.5F,36.F,192.5F), metres(177.F,36.F,193.F), metres(185.5F,36.F,190.3F),
              "Amber Orchard", 6U,3U},
    Reliquary{metres(75.5F,28.F,195.5F), metres(78.F,28.F,196.F), metres(75.5F,28.F,193.3F),
              "Silt Kiln", 9U,4U},
    Reliquary{metres(49.5F,43.F,103.5F), metres(53.F,43.F,103.F), metres(49.5F,43.F,101.3F),
              "The Husk", 13U,4U},
};
// Disallow overlaps, gaps, unassigned enemies, or empty unlock groups.
static_assert([] {
    std::size_t next = 0;
    for (const auto &room : reliquaries) {
        if (room.firstGuard != next || room.guardCount == 0U)
            return false;
        next += room.guardCount;
    }
    return next == enemies.size();
}());
inline constexpr Vec3 chestHalf{.43F, .21F, .29F};
inline constexpr Vec3 pageHalf{.153F, .016F, .176F};
struct BookLeaf { std::string_view id, name; };
inline constexpr std::array<BookLeaf,5> bookLeaves{{
    {"hollow_page_1", "Hollow Book Page I"}, {"hollow_page_2", "Hollow Book Page II"},
    {"hollow_page_3", "Hollow Book Page III"}, {"hollow_page_4", "Hollow Book Page IV"},
    {"hollow_page_5", "Hollow Book Page V"},
}};
static_assert(bookLeaves.size() == reliquaries.size() && bookLeaves.size() <= 8U);

constexpr std::uint8_t leaf_bit(std::size_t page) noexcept {
    return static_cast<std::uint8_t>(1U << page);
}
inline constexpr std::uint8_t allPages = static_cast<std::uint8_t>((1U << bookLeaves.size()) - 1U);

constexpr Vec3 chest_center(std::size_t room) noexcept {
    return reliquaries[room].feet + Vec3{0.F,chestHalf.y,0.F};
}
constexpr Vec3 page_in_chest(std::size_t room) noexcept {
    // One parchment exposed on the tray, toward the shared -Z approach.
    return reliquaries[room].feet + Vec3{0.F,.461F,-.054F};
}


struct ModelBody { Vec3 offset, size; };
inline ModelBody model_body(Mob mob, float seconds) noexcept {
    constexpr float tau = 2.F * std::numbers::pi_v<float>;
    switch (mob) {
    case Mob::prismShade:
    case Mob::lanternShade:
        return {{0.F, 1.37F + .09F * std::sin(seconds * tau / 1.7F), 0.F}, {.53F,1.61F,.64F}};
    case Mob::cinderback:
    case Mob::glassback:
        return {{0.F,.42F,0.F}, {1.09F,.82F,1.09F}};
    case Mob::sporeBell:
        return {{0.F,.77F,0.F}, {.87F,1.51F,.87F}};
    case Mob::highwayman:
        return {{0.F,.94F,0.F}, {.56F,1.88F,.56F}};
    default:
        return {};
    }
}

// New dungeon mobs share telegraph and liveness machinery, but their game
// silhouettes and threat patterns are independently authored.
template <class Part>
void draw_enemy(std::vector<DangerousPart> &out, Part part, Mob mob, Vec3 feet, float yaw,
                float seconds, float strike) {
    const auto middle = feet + model_body(mob, seconds).offset;
    const auto add = [&](Vec3 center, Vec3 size, Color color, float twist = 0.F) {
        part(out, middle, yaw + twist, center, size, color);
    };
    switch (mob) {
    case Mob::prismShade:
    case Mob::lanternShade: {
        constexpr Color shroud{.18F,.15F,.25F,.67F}, trim{.38F,.24F,.31F,.76F};
        const auto &bolt = *profile(mob).bolt;
        const Color ember{std::lerp(bolt.color.r,1.F,strike*.5F),
                          std::lerp(bolt.color.g,1.F,strike*.5F),
                          std::lerp(bolt.color.b,1.F,strike*.5F), 1.F};
        add({-.11F,-.34F,0.F},{.45F,.33F,.39F},shroud);
        add({-.25F,-.57F,0.F},{.30F,.21F,.32F},trim);
        add({0.F,-.06F,0.F},{.43F,.41F,.61F},shroud);
        add({-.02F,.40F,0.F},{.42F,.38F,.48F},trim);
        add({.04F,.52F,0.F},{.38F,.19F,.44F},shroud);
        // The amber lantern grows at the throat during wind-up; the eyes and
        // trailing shroud make this read as a relative of the Night Shade.
        add({.303F,.11F,0.F},{.14F+strike*.21F,.23F+strike*.18F,.19F+strike*.12F},ember);
        for (const float side : {-1.F,1.F}) {
            add({.20F,.415F,side*.105F},{.020F,.044F+.066F*strike,.072F+.048F*strike},casting_eye(mob,strike));
            const auto phase = seconds * 2.1F + side * 1.5F;
            add({-.13F,.06F+.16F*std::sin(phase),side*(.42F+.09F*std::cos(phase))},
                {.16F,.16F,.11F}, {ember.r,ember.g,ember.b,.62F}, side*.43F);
        }
        break;
    }
    case Mob::cinderback:
    case Mob::glassback: {
        const Color carapace = mob == Mob::cinderback ? Color{.37F,.21F,.175F,1.F}
                                                     : Color{.23F,.36F,.38F,1.F};
        const Color foot = mob == Mob::cinderback ? Color{.26F,.145F,.14F,1.F}
                                                 : Color{.13F,.20F,.23F,1.F};
        const Color glow = mob == Mob::cinderback ? Color{.75F+.25F*strike,.39F+.35F*strike,.17F,1.F}
                                                 : Color{.33F+.40F*strike,.76F,.71F,1.F};
        add({-.06F,-.04F,0},{.84F,.34F,.73F},foot);
        add({-.22F,.15F,0},{.75F,.43F,.81F},carapace);
        add({-.28F,.36F,0},{.46F,.135F,.42F},{.39F,.58F,.61F,.88F});
        add({.37F+.08F*strike,.05F,0},{.33F,.22F,.39F},carapace);
        for (const float side : {-1.F,1.F}) {
            add({.524F+.08F*strike,.098F,side*.12F},{.027F,.061F,.07F},glow);
            for (const float x : {-.31F,.17F})
                add({x,-.27F,side*.49F},{.21F,.29F,.26F},foot,side*.18F);
        }
        break;
    }
    case Mob::sporeBell: {
        const float flare = strike * .16F;
        constexpr Color stem{.26F,.17F,.34F,1.F};
        const Color petal{.49F+.26F*strike,.22F+.26F*strike,.54F+.20F*strike,1.F};
        add({0,-.47F,0},{.31F,.63F,.31F},stem);
        add({0,-.12F,0},{.46F,.37F,.46F},stem);
        add({0,.23F+flare,0},{.58F,.34F,.58F},petal);
        add({0,.42F+flare,0},{.33F,.17F,.33F},{.62F,.38F,.68F,1.F});
        for (const float side : {-1.F,1.F}) {
            add({side*(.30F+flare),.12F,0},{.35F,.18F,.62F},petal);
            add({0,.11F,side*(.30F+flare)},{.62F,.18F,.35F},petal);
            add({.20F,.02F,side*.17F},{.22F,.095F,.11F},{.81F,.54F,.93F,.93F});
        }
        break;
    }
    default:
        break;
    }
}

} // namespace birch_demo::dangerous_dungeon
