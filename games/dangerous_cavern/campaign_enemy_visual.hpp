#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"
#include "training_ground.hpp"
#include "wood_troll.hpp"

namespace dangerous_cavern::campaign {

inline void append_enemy_model(std::vector<birch_demo::DangerousPart> &out, const birch_demo::EnemyPose &pose) {
    using birch_demo::EnemyModel;
    if (pose.model == EnemyModel::brambleback)
        TrainingGround::append_model(out, pose);
    else if (pose.model == EnemyModel::woodTroll)
        WoodTroll::append_model(out, pose);
    else
        birch_demo::DangerousEncounters::append_model(out, pose);
}

} // namespace dangerous_cavern::campaign
