#pragma once
#include "birch/hit_query.hpp"
#include "birch/garden.hpp"

namespace birch {

struct LabHitPlacement {
    Vec3 viewer;
    std::array<Vec3, 2> buttons;
    std::array<Vec3, 2> origins;
    std::array<Vec3, 2> plates;
};

inline constexpr LabHitPlacement kLaboratoryHitLane{
    {34.65F, 4.03F, 35.96F},
    {{{34.10F, 4.45F, 33.50F}, {34.10F, 4.45F, 34.85F}}},
    {{{33.81F, 5.28F, 33.50F}, {33.81F, 5.28F, 34.85F}}},
    {{{29.30F, 5.28F, 33.50F}, {29.30F, 5.28F, 34.85F}}},
};

enum class LabCombatItem { marksman, slingshot, balloon };
struct LabCombatPlacement {
    Vec3 viewer;
    std::array<Vec3, 3> dummies;
};
inline constexpr LabCombatPlacement kLaboratoryCombat{
    {36.05F, 4.03F, 39.2F},
    {{{32.95F, 4.15F, 37.65F}, {32.95F, 4.15F, 39.15F}, {32.95F, 4.15F, 40.65F}}},
};
inline constexpr Vec3 kLabDummyAim{0.F, 1.15F, 0.F};
inline constexpr Vec3 kLabDummyReset{.31F, .21F, 0.F};
inline constexpr std::array<std::string_view, 3> kLabCombatNames{
    "Marksman Rifle", "Slingshot", "Water Balloon"
};

struct LabDummySnapshot {
    EntityHandle entity;
    float health, wet;
};

struct LabHitSnapshot {
    std::uint64_t action{};
    GrowthTick tick{};
    bool traveling{};
    PointHit result{};
    std::optional<LabCombatItem> item{};
};

} // namespace birch
