#pragma once

#include "disciplines.hpp"
#include "../../app/player_panels.hpp"

namespace dangerous_cavern {

// The one place Cavern turns a class ability into what the player sees beside
// the action bar and paired with Health. Solo calls it with the live DisciplineActions
// view; the co-op client calls it with the view the host sent. There is no
// second copy to keep in step.
inline void draw_ability_badge(birch::DrawList &ui, const birch::ui::Viewport &viewport,
                               const birch::ui::ActionBar &bar, float bottom, const AbilityView &ability,
                               double elapsedTicks, std::optional<birch::AbilityResource> resource,
                               const std::optional<birch::Vec3> &pointer, std::string_view key = "R") {
    const auto &spec = discipline_spec(ability.discipline);
    const auto icon = ability.discipline == Discipline::magic ? birch::ui::UiIcon::shield
                    : ability.discipline == Discipline::ranged ? birch::ui::UiIcon::target
                                                               : birch::ui::UiIcon::sword;
    const std::string keycap = "(" + std::string(key) + ")";
    birch::ui::AbilityBadge{}.draw(
        ui, viewport, birch::ui::AbilityBadge::beside_action_bar(viewport, bar, bottom),
        {icon, keycap, spec.ability, spec.detail, ability_armed(ability, elapsedTicks),
         ability_cooldown_fraction(ability, elapsedTicks), !resource || resource->current < spec.cost},
        pointer);
}

inline void populate_ability_vitals(const AbilityView &ability, double elapsedTicks,
                                    std::optional<birch::AbilityResource> resource,
                                    std::array<birch::ui::TimedStatusView, 3> &statuses,
                                    std::optional<birch::app::ResourceMeter> &meter) {
    statuses = ability_timers(ability, elapsedTicks);
    if (resource) {
        const auto &spec = discipline_spec(ability.discipline);
        meter = birch::app::ResourceMeter{spec.resourceName, *resource, spec.resourceInk};
    }
}

} // namespace dangerous_cavern
