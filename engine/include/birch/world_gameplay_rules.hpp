#pragma once

#include "birch/gameplay_rules.hpp"

namespace birch {

inline constexpr std::uint64_t kWorldMortalTag = 1U << 2U;
inline constexpr std::uint64_t kWorldDeadTag = 1U << 3U;

struct WorldLeverLink {
    EntityHandle lever, lamp;
};

void register_world_death_rule(GameplayRules &rules);
void register_world_lever_rule(GameplayRules &rules, WorldLeverLink link);
bool world_device_on(const Entity &entity) noexcept;
bool apply_world_item(EntityRegistry &entities, EntityHandle actor, const PlayerItem &item, std::uint64_t tick);

} // namespace birch
