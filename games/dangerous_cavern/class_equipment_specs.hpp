#pragma once

#include "disciplines.hpp"
#include "birch/ui_icons.hpp"

namespace dangerous_cavern {

inline constexpr unsigned classEquipmentLevel = 5;
inline constexpr auto fluxChargeTicks = 5U * second;
inline constexpr auto equipmentBurstTicks = 48U;
inline constexpr auto equipmentStunTicks = 2U * second;
inline constexpr float equipmentRange = 15.F;
inline constexpr std::uint32_t equipmentProjectileTag = 0x44434500U;

struct ClassEquipmentSpec {
    std::string_view name, detail;
    birch::Color color;
    float radius, damage;
    std::uint32_t cooldown;
};

inline constexpr std::array classEquipmentSpecs{
    ClassEquipmentSpec{"Impact Bomb", "30 damage on contact within 3 m. 12 s cooldown.",
                       {.99F, .65F, .22F, 1.F}, 3.F, 30.F, 12U * second},
    ClassEquipmentSpec{"Flux Bomb", "After 5 s on the ground, burst for 40 magic damage within 3 m. 16 s cooldown.",
                       {.65F, .35F, 1.F, 1.F}, 3.F, 40.F, 16U * second},
    ClassEquipmentSpec{"Stun Bomb", "Stuns ordinary enemies within 3.5 m for 2 s. 14 s cooldown.",
                       {1.F, .88F, .57F, 1.F}, 3.5F, 0.F, 14U * second},
};

inline constexpr const ClassEquipmentSpec &class_equipment(Discipline discipline) {
    return classEquipmentSpecs[static_cast<std::size_t>(discipline) - 1];
}

struct ClassEquipmentBagView {
    Discipline discipline{};
    bool unlocked{};
    std::string_view key;
};

inline constexpr birch::ui::UiIcon class_equipment_icon(Discipline discipline) noexcept {
    using birch::ui::UiIcon;
    return discipline == Discipline::magic ? UiIcon::overlap :
           discipline == Discipline::melee ? UiIcon::target : UiIcon::flame;
}

struct EquipmentEffectView {
    birch::Vec3 point{};
    Discipline discipline{};
    std::uint16_t age{};
};

inline constexpr std::size_t maxEquipmentEffects = 5;
inline constexpr auto maxEquipmentCooldown = 16U * second;
inline constexpr std::uint32_t equipment_effect_duration(Discipline discipline) {
    return equipmentBurstTicks + (discipline == Discipline::magic ? fluxChargeTicks : 0U);
}

} // namespace dangerous_cavern
