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

struct ActiveBuff {
    std::string_view name, effect;
    birch::ui::UiIcon icon;
    birch::Color color;
    birch::GrowthTick ticks{};
};

[[nodiscard]] inline std::array<ActiveBuff, 5> active_buffs(const std::optional<AbilityView> &ability,
    double elapsedTicks, birch::GrowthTick damageBoostTicks, std::uint64_t supperSeconds) noexcept {
    using birch::ui::UiIcon;
    const auto remaining = [&](Discipline d) {
        return ability ? ability_remaining(ability->active[static_cast<std::size_t>(d) - 1U], elapsedTicks) : 0U;
    };
    return {{
        {"Bullseye", "Next arrow: 3x speed, critical", UiIcon::target,
         discipline_spec(Discipline::ranged).resourceInk, remaining(Discipline::ranged)},
        {"Flux Stun", "Block a hit and stun its source", UiIcon::shield,
         discipline_spec(Discipline::magic).resourceInk, remaining(Discipline::magic)},
        {"Special Attack", "Next sword hit: critical", UiIcon::sword,
         discipline_spec(Discipline::melee).resourceInk, remaining(Discipline::melee)},
        {"Damage Potion", "+50% weapon damage", UiIcon::flame,
         {1.F, .58F, .39F, 1.F}, ability_remaining(damageBoostTicks, elapsedTicks)},
        {"Fisher's Supper", "+15% weapon damage", UiIcon::packageOpen,
         {1.F, .79F, .39F, 1.F}, supperSeconds * birch::kWorldTicksPerSecond},
    }};
}

inline void draw_active_buffs(birch::DrawList &draw, const std::array<ActiveBuff, 5> &buffs,
                             float top, float bottom) {
    using namespace birch;
    const auto count = static_cast<unsigned>(std::ranges::count_if(buffs, [](const ActiveBuff &buff) {
        return buff.ticks > 0;
    }));
    if (!count) return;
    constexpr float inset = 14.F, gap = 4.F;
    const auto available = std::max(bottom - top, 1.F);
    const auto rows = std::min(count, static_cast<unsigned>(std::max(1.F, std::floor(available / 26.F))));
    const float height = rows < count ? 24.F : std::clamp(available / rows - gap, 22.F, 35.F);
    const float width = height < 29.F ? 186.F : 204.F;
    const float nameSize = height < 29.F ? 1.25F : 1.53F;
    const float effectSize = height < 29.F ? 1.04F : 1.24F;
    const auto previous = draw.text_style;
    draw.text_style = DrawList::TextStyle::modern;
    unsigned index = 0;
    for (const auto &buff : buffs) {
        if (!buff.ticks)
            continue;
        const float x = inset + (index / rows) * (width + gap);
        const float y = top + (index % rows) * (height + gap);
        ++index;
        const auto seconds = 1U + (buff.ticks - 1U) / kWorldTicksPerSecond;
        const auto time = seconds >= 60U ? std::to_string(seconds / 60U) + "m " + std::to_string(seconds % 60U) + "s"
                                         : std::to_string(seconds) + "s";
        ui::hud_card(draw, x, y, width, height);
        ui::draw_icon(draw, buff.icon, x + 8.F, y + (height - 16.F) * .5F, 16.F);
        draw.text(x + 31.F, y + 3.F, std::string(buff.name), nameSize, buff.color);
        draw.text(x + width - 8.F - draw.text_width(time, nameSize), y + 3.F, time, nameSize, buff.color);
        draw.text(x + 31.F, y + height * .51F, std::string(buff.effect), effectSize, ui::ui_neutral(.91F, 1.F));
    }
    draw.text_style = previous;
}

} // namespace dangerous_cavern
