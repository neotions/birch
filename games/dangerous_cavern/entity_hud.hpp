#pragma once

#include "knockwater_hit_regions.hpp"
#include "birch/ui_components.hpp"
#include "birch/world_play.hpp"

namespace dangerous_cavern {

struct MonsterStats {
    std::uint64_t id;
    std::string_view name;
    float health, maximum;
    std::optional<knockwater::Species> species;
};

inline std::optional<knockwater::Species> inspect_species(std::string_view name) {
    using enum knockwater::Species;
    for (const auto species : {skipper, creelback, shade, hart, knock})
        if (knockwater::enemy_name(species) == name)
            return species;
    return {};
}

// A click opens the current target. Losing the target discards the selection,
// even if it happens to return to the reticle on the next frame.
class MonsterInspection {
  public:
    bool update(bool pressed, std::optional<MonsterStats> target) {
        if (!target || target->name.empty() || target->health <= 0.F || target->maximum <= 0.F) {
            clear();
            return false;
        }
        if (pressed)
            selected_ = target->id;
        else if (selected_ != target->id)
            clear();
        return selected_.has_value();
    }

    void clear() noexcept { selected_.reset(); }
    [[nodiscard]] bool open() const noexcept { return selected_.has_value(); }

  private:
    std::optional<std::uint64_t> selected_;
};

[[nodiscard]] inline std::optional<birch::EntityHandle> inspection_target(
    birch::Vec3 from, birch::Vec3 to, const birch::RayQuery &sight, std::span<const birch::HitBox> targets) {
    const auto hit = birch::cast_point(from, to, birch::HitTime::snapshot, sight, targets);
    // A creature's own guard regions still visibly belong to the creature.
    if (hit.status == birch::HitStatus::target || hit.status == birch::HitStatus::blocked)
        return hit.entity;
    return {};
}

inline void draw_monster_stats(birch::DrawList &draw, birch::ui::Viewport viewport,
                               birch::ui::HeldItemPanelArea area, const MonsterStats &target) {
    using namespace birch;
    using enum knockwater::Species;
    const auto role = target.species ? knockwater::enemy_role(*target.species) : knockwater::EnemyRole{};
    const bool boss = target.species == hart || target.species == knock;
    const float height = 56.F + (role.name.empty() ? 0.F : 36.F) + (boss ? 18.F : 0.F);
    const float x = viewport.width - area.rightInset - area.width;
    if (x < 0.F || area.top + height > area.bottomLimit)
        return;
    const auto previous = draw.text_style;
    draw.text_style = DrawList::TextStyle::modern;
    const auto ink = ui::ui_neutral(.95F, 1.F);
    const auto muted = ui::ui_neutral(.78F, 1.F);
    ui::hud_card(draw, x, area.top, area.width, height);
    const auto line = [&](std::string_view value, float y, float scale, Color color) {
        const float size = draw.text_width(value, scale);
        draw.text(x + 11.F, area.top + y, std::string(value),
                  size > area.width - 22.F ? scale * (area.width - 22.F) / size : scale, color);
    };
    line(target.name, 8.F, 2.F, ink);
    draw.rect(x + 11.F, area.top + 26.F, area.width - 22.F, 1.F, ui::ui_neutral(.59F, .70F));
    line("Health  " + std::to_string(static_cast<int>(std::ceil(target.health))) + " / " +
         std::to_string(static_cast<int>(std::ceil(target.maximum))), 33.F, 1.58F, ink);
    if (!role.name.empty()) {
        line(role.name, 52.F, 1.65F, ink);
        line(role.clue, 70.F, 1.38F, muted);
    }
    if (boss)
        line("Boss", height - 23.F, 1.45F, {.98F, .77F, .47F, 1.F});
    draw.text_style = previous;
}

inline std::span<const birch::ui::TimedStatusView> enemy_statuses(
    const birch::WorldPlay &play,birch::EntityHandle entity,
    std::span<birch::ui::TimedStatusView> output) {
    std::size_t n=0;
    for (const auto &status : play.entities().effects(entity,play.time())) {
        if (!status.active)
            continue;
        const auto color=status.name=="Frozen" ? birch::Color{.47F,.76F,1.F,1.F}
                        :status.name=="Burning" ? birch::Color{1.F,.58F,.29F,1.F}
                                               : birch::Color{.70F,.62F,.85F,1.F};
        if (n==output.size())
            break;
        output[n++]={status.name,status.remaining,status.duration,color};
    }
    return output.first(n);
}

} // namespace dangerous_cavern
