#pragma once

#include "birch/render.hpp"
#include "birch/ui_components.hpp"
#include "birch/world_play.hpp"

#include <cstdio>
#include <string>

namespace birch::app {

inline constexpr double hud_mib(std::size_t bytes) {
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

inline std::string hud_coordinates(Vec3 feet) {
    char text[100]{};
    std::snprintf(text, sizeof(text), "X %.1f  Y %.1f  Z %.1f m", static_cast<double>(feet.x),
                  static_cast<double>(feet.y), static_cast<double>(feet.z));
    return text;
}

inline std::string hud_date(const WorldCalendar &calendar) {
    char text[80]{};
    std::snprintf(text, sizeof(text), "Year %llu  Day %u  %02u:%02u",
                  static_cast<unsigned long long>(calendar.year), calendar.day,
                  calendar.hour, calendar.minute);
    return text;
}

inline std::string hud_gameplay_event(const WorldPlay &play) {
    const auto &last = play.latest_event();
    if (!last)
        return "Event | No facts yet";
    char text[140]{};
    const auto tick = static_cast<unsigned long long>(last->tick);
    if (const auto *press = std::get_if<EntityInteracted>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | Interact %u:%u -> %u:%u", tick,
                      press->actor.index, press->actor.generation,
                      press->target.index, press->target.generation);
    } else if (const auto *attr = std::get_if<AttributeChanged>(&last->fact)) {
        constexpr const char *names[]{"Health", "Move", "Jump", "Breath", "Wet", "Experience"};
        static_assert(std::size(names) == static_cast<std::size_t>(Attribute::count));
        std::snprintf(text, sizeof(text), "Tick %llu | %s %u:%u %.3g -> %.3g", tick,
                      names[static_cast<unsigned>(attr->attribute)], attr->entity.index, attr->entity.generation,
                      static_cast<double>(attr->before), static_cast<double>(attr->after));
    } else if (const auto *effect = std::get_if<EffectChanged>(&last->fact)) {
        constexpr const char *names[]{"Applied", "Refreshed", "Expired", "Cleared", "Suppressed", "Resumed"};
        std::snprintf(text, sizeof(text), "Tick %llu | %s %.24s %u:%u",
                      static_cast<unsigned long long>(effect->tick), names[static_cast<unsigned>(effect->change)],
                      effect->id.c_str(), effect->entity.index, effect->entity.generation);
    }
    if (const auto *used = std::get_if<ItemUsed>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | %s %.24s by %u:%u", tick,
                      used->action == WorldItemAction::secondary ? "Secondary" : "Used",
                      used->definition.c_str(), used->actor.index, used->actor.generation);
    } else if (const auto *hit = std::get_if<EntityHitConfirmed>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | %s %u:%u -> %u:%u (%+.3g)", tick,
                      hit->proc == HitProc::critical ? "Crit" : "Hit", hit->actor.index, hit->actor.generation, hit->target.index, hit->target.generation,
                      static_cast<double>(hit->appliedDelta));
    } else if (const auto *depleted = std::get_if<ItemResourceDepleted>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | Item %u:%u resource %u depleted", tick,
                      depleted->item.index, depleted->item.generation,
                      static_cast<unsigned>(depleted->resource.value));
    } else if (const auto *objective = std::get_if<ObjectiveChanged>(&last->fact)) {
        constexpr const char *states[]{"inactive", "active", "complete", "failed"};
        constexpr const char *changes[]{"added", "state", "marker", "removed"};
        const auto *state = objective->after ? states[static_cast<unsigned>(*objective->after)] : "absent";
        std::snprintf(text, sizeof(text), "Tick %llu | Objective %u:%u %s (%s)", tick,
                      objective->objective.index, objective->objective.generation,
                      changes[static_cast<unsigned>(objective->change)], state);
    } else if (const auto *picked = std::get_if<WorldItemPickedUp>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | Picked up item %u:%u", tick,
                      picked->item.index, picked->item.generation);
    } else if (const auto *moved = std::get_if<SolidMoved>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | Solid %u:%u moved by %u:%u", tick,
                      moved->entity.index, moved->entity.generation, moved->actor.index, moved->actor.generation);
    }
    return text;
}

inline std::string hud_hit_lane(const WorldPlay &play) {
    const auto last = play.lab_hit_snapshot();
    if (!last)
        return {};
    const char *status = "invalid";
    switch (last->result.status) {
    case HitStatus::clear: status = "miss"; break;
    case HitStatus::target: status = "plate hit"; break;
    case HitStatus::blocked: status = "blocked"; break;
    case HitStatus::unavailable: status = "path unavailable"; break;
    case HitStatus::outside: status = "outside world"; break;
    case HitStatus::invalid: break;
    }
    char line[160]{};
    if (last->result.entity) {
        std::snprintf(line, sizeof(line), "%s #%llu | %s | Tick %llu | %u:%u r%u @ %.3f",
                      last->item ? kLabCombatNames[static_cast<std::size_t>(*last->item)].data() :
                                   last->traveling ? "Marker" : "Pulse", static_cast<unsigned long long>(last->action),
                      status, static_cast<unsigned long long>(last->tick), last->result.entity->index,
                      last->result.entity->generation, last->result.region,
                      static_cast<double>(last->result.fraction));
    } else {
        std::snprintf(line, sizeof(line), "%s #%llu | %s | Tick %llu @ %.3f",
                      last->item ? kLabCombatNames[static_cast<std::size_t>(*last->item)].data() :
                                   last->traveling ? "Marker" : "Pulse", static_cast<unsigned long long>(last->action),
                      status, static_cast<unsigned long long>(last->tick),
                      static_cast<double>(last->result.fraction));
    }
    return line;
}
inline std::string hud_lever_state(const WorldPlay &play) {
    if (const auto lever = play.lever_snapshot())
        return std::string("Lever ") + (lever->leverOn ? "ON" : "OFF") +
               "  |  Lamp " + (lever->lampOn ? "ON" : "OFF");
    return {};
}

struct ConfirmedDamage {
    EntityHandle target;
    float amount;
    HitProc proc;
};

[[nodiscard]] inline std::optional<ConfirmedDamage>
local_confirmed_damage(std::span<const GameplayFact> facts, std::size_t i, EntityHandle player) noexcept {
    if (i >= facts.size())
        return {};
    const auto *hit = std::get_if<EntityHitConfirmed>(&facts[i]);
    if (!hit || hit->actor != player || hit->attribute != Attribute::health)
        return {};
    const auto amount = -hit->appliedDelta;
    if (!(amount > 0.F) || !std::isfinite(amount))
        return {};
    return ConfirmedDamage{hit->target, amount, hit->proc};
}

class CombatNumbers {
  public:
    void observe(const WorldPlay &play) noexcept {
        const auto tick = play.time();
        if (observed_ && tick <= *observed_)
            return;
        observed_ = tick;
        const auto facts = play.last_tick_facts();
        for (std::size_t i = 0; i < facts.size(); ++i) {
            const auto damage = local_confirmed_damage(facts, i, play.player_handle());
            if (!damage)
                continue;
            const auto *entity = play.entities().get(damage->target);
            if (!entity)
                continue;
            const auto anchor = entity->position + Vec3{0.F, 1.2F, 0.F};
            auto &note = notes_[next_];
            note = Popup{anchor, tick, damage->amount, (next_ % 2U == 0U ? 1.F : -1.F), damage->proc};
            next_ = (next_ + 1U) % notes_.size();
        }
    }

    void draw(DrawList &draw, ui::Viewport viewport, const CameraView &camera,
              const WorldPlay &play, float subTick) const {
        const auto tick = play.time();
        for (const auto &note : notes_) {
            if (!note || tick < note->tick)
                continue;
            const float elapsed = (static_cast<float>(tick - note->tick) + std::clamp(subTick, 0.F, 1.F))
                                * kWorldFixedStep;
            if (elapsed >= ui::FloatingNumber::duration)
                continue;
            auto pixel = ui::project_world_anchor(camera, viewport, note->anchor);
            if (!pixel)
                continue;
            const auto offset = note->anchor - camera.eye;
            const float distance = length(offset);
            if (!(distance > 0.F && distance <= 44.F))
                continue;
            const auto ray = play.terrain().solid_ray(camera.eye, offset, distance);
            if (ray.status != QueryStatus::complete || ray.hit || ray.outsideWorld)
                continue;
            pixel->x += note->side * 15.F * std::clamp(viewport.height / 800.F, .8F, 1.65F);
            ui::FloatingNumber style;
            if (note->proc == HitProc::critical) {
                style.textScale *= 1.32F;
                style.ink = {1.F, .72F, .54F, 1.F};
            }
            style.draw(draw, viewport, *pixel, note->amount, elapsed);
        }
    }

  private:
    struct Popup {
        Vec3 anchor;
        GrowthTick tick;
        float amount, side;
        HitProc proc;
    };
    std::array<std::optional<Popup>, 16> notes_{};
    std::size_t next_{};
    std::optional<GrowthTick> observed_;
};

template <class NameFor, class StatusFor>
void draw_enemy_health_bars(DrawList &hud, ui::Viewport viewport, const CameraView &camera,
                            const WorldPlay &play, std::span<const HitBox> boxes, NameFor nameFor,
                            StatusFor statusFor, bool compact = false) {
    if (boxes.empty())
        return;
    constexpr float maxDistance = 22.F; // Local combat readout, not a distant entity radar.
    const auto direction = normalized(camera.target - camera.eye);
    const auto &terrain = play.terrain();
    const auto aimed = cast_point(camera.eye, camera.eye + direction * maxDistance, HitTime::snapshot,
                                  terrain.solid_ray(camera.eye, direction, maxDistance), boxes);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const auto &box = boxes[i];
        if (box.blocker || std::ranges::any_of(boxes.first(i), [&](const auto &prior) {
                return !prior.blocker && prior.entity == box.entity;
            }))
            continue;
        const auto handle = box.entity;
        const auto health = play.entities().attribute(handle, Attribute::health, play.time());
        const auto range = play.entities().attributeRange(handle, Attribute::health);
        if (!health || !range || *health <= range->minimum || play.entity_dead(handle))
            continue;
        const bool targeted = aimed.status == HitStatus::target && aimed.entity == handle;
        std::array<ui::TimedStatusView,3> status{};
        const auto statuses=statusFor(handle,std::span{status});
        if (!targeted && *health >= range->maximum && statuses.empty())
            continue;
        // Keep one bar per entity. Choose its highest authored hit region for the anchor.
        const HitBox *top = &box;
        for (const auto &part : boxes.subspan(i + 1))
            if (!part.blocker && part.entity == handle && part.start.max.y > top->start.max.y)
                top = &part;
        const auto center = (top->start.min + top->start.max) * .5F;
        const auto offset = center - camera.eye;
        const float distance = length(offset);
        if (!(distance > 0.F && distance <= maxDistance))
            continue;
        const Vec3 anchor{center.x, top->start.max.y + .18F, center.z};
        const auto pixel = ui::project_world_anchor(camera, viewport, anchor);
        if (!pixel)
            continue;
        // The aimed test already proves a visible hit region. An injured off-reticle
        // entity must prove the same before it can get a floating bar.
        if (!targeted) {
            const auto sight = cast_point(camera.eye, center, HitTime::snapshot,
                                         terrain.solid_ray(camera.eye, offset, distance), boxes);
            if (sight.status != HitStatus::target || sight.entity != handle)
                continue;
        }
        // A standalone game can leave the label empty when it supplies a dedicated bar.
        const auto name = nameFor(handle);
        if (compact && name.empty())
            continue;
        ui::EntityBar bar;
        bar.thin = compact;
        if (compact)
            bar.fill = {.76F,.32F,.32F,1.F};
        bar.draw(hud, viewport, {*pixel, targeted ? name : std::string_view{},
                                *health, range->minimum, range->maximum, targeted && !compact, statuses});
    }
}

inline std::string hud_garden(const WorldPlay &play) {
    // This inspector must not settle the plot. The simulation owns catch-up.
    if (!play.plot_visible())
        return "Garden: unloaded, settles on return";
    std::string text = "Garden: fixed-point growth";
    for (unsigned half = 0; half < 2; ++half) {
        text += half == 0 ? "\nPlot A stages:" : "\nPlot B stages:";
        for (std::size_t crop = 0; crop < play.definition().plant_positions()[half].size(); ++crop)
            text += " " + std::to_string(play.garden().stage(half, crop));
    }
    return text;
}

inline std::string hud_growth_rule() {
    return "Dry " + std::to_string(kWorldCrop.dryPerTick) + " / wet " +
           std::to_string(kWorldCrop.wetPerTick) + " units per tick";
}

} // namespace birch::app
