#pragma once

#include "world.hpp"
#include "disciplines.hpp"
#include "birch/render.hpp"
#include "birch/world_play.hpp"

namespace dangerous_cavern {

inline constexpr std::array starterTableItems{birch_demo::DangerousItem::healingPotion,
    birch_demo::DangerousItem::torch, birch_demo::DangerousItem::damagePotion};

[[nodiscard]] inline constexpr birch_demo::DangerousItem starter_weapon(Discipline discipline) noexcept {
    using enum birch_demo::DangerousItem;
    switch (discipline) {
    case Discipline::ranged: return bow;
    case Discipline::melee: return sword;
    case Discipline::magic: return wand;
    }
    return wand;
}

inline void place_starter_supplies(birch::WorldPlay &play,
                                   const birch_demo::DangerousItems::Placements &positions) {
    for (const auto item : starterTableItems) {
        if (!play.spawn_world_item(birch_demo::dangerous_item_spec(item).id,
                                   positions[static_cast<std::size_t>(item)]))
            throw std::logic_error("Could not place Cavern starter supplies");
    }
}

inline std::size_t grant_starter_weapon(birch::WorldPlay &play, birch::EntityHandle actor, Discipline discipline) {
    const auto weapon = starter_weapon(discipline);
    if (!play.grant_world_item(actor, birch_demo::dangerous_item_spec(weapon).id))
        throw std::logic_error("Could not grant Cavern starter weapon");
    return birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(weapon);
}

inline std::size_t grant_starter_weapon(birch::WorldPlay &play, Discipline discipline) {
    return grant_starter_weapon(play, play.player_handle(), discipline);
}

inline bool draw_starter_mentor(birch::DrawList &scene, const birch::WorldFigure &figure) {
    if (figure.name != starterMentorName)
        return false;
    using namespace birch;
    const auto center = (figure.bounds.min + figure.bounds.max) * .5F;
    const Vec3 feet{center.x, figure.bounds.min.y, center.z};
    const Vec3 forward = figure.facing, side{forward.z, 0.F, -forward.x};
    const auto box = [&](Vec3 offset, Vec3 localSize, Color color) {
        const auto p = feet + side * offset.x + Vec3{0.F,offset.y,0.F} + forward * offset.z;
        const Vec3 size{std::abs(side.x) * localSize.x + std::abs(forward.x) * localSize.z, localSize.y,
                        std::abs(side.z) * localSize.x + std::abs(forward.z) * localSize.z};
        scene.box(p - size * .5F, size, color);
    };
    constexpr Color robe{.22F,.32F,.36F,1.F}, trim{.48F,.37F,.22F,1.F};
    constexpr Color hair{.77F,.78F,.75F,1.F}, skin{.73F,.53F,.39F,1.F};
    box({0.F,.52F,0.F},{.49F,1.F,.33F},robe);
    box({0.F,.69F,.17F},{.45F,.08F,.05F},trim);
    box({0.F,1.33F,0.F},{.36F,.36F,.34F},skin);
    box({0.F,1.51F,-.04F},{.39F,.14F,.36F},hair);
    box({0.F,1.17F,.16F},{.30F,.25F,.11F},hair);
    box({0.F,1.04F,.20F},{.18F,.13F,.08F},hair);
    for (float x : {-.075F,.075F})
        box({x,1.39F,.174F},{.031F,.03F,.018F},{.10F,.13F,.13F,1.F});
    box({.28F,.59F,.10F},{.07F,1.18F,.07F},trim);
    box({.25F,.82F,.08F},{.12F,.12F,.12F},skin);
    return true;
}

} // namespace dangerous_cavern
