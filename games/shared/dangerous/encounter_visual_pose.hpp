#pragma once

#include "birch/math.hpp"

#include <cstdint>

namespace birch_demo {

// Compact visual sample. World positions stay authoritative in the entity
// snapshot. The model builder consumes this read-only animation pose.
enum class EnemyModel : std::uint8_t {
    none, nightShade, realmGiant, realmLanternShade, realmGlassback, realmSporeBell, realmPrismShade,
    realmCinderback, highwayman, cavernGiant, cavernLanternShade, cavernGlassback, cavernSporeBell,
    cavernPrismShade, seamCrab, brambleback, woodTroll
};

struct EnemyPose {
    EnemyModel model{};
    birch::Vec3 origin{}, committed{};
    float yaw{}, seconds{}, phase{}, walkPhase{}, walkWeight{}, charge{}, load{}, strike{}, recovery{}, aura{};
    bool superior{}, frozen{}, windingUp{}, attacking{}, swarm{};
};

} // namespace birch_demo
