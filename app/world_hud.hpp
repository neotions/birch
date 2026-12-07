#pragma once

#include "birch/render.hpp"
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
        constexpr const char *names[]{"Health", "Move", "Jump", "Breath"};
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
        std::snprintf(text, sizeof(text), "Tick %llu | Used %.24s by %u:%u", tick,
                      used->definition.c_str(), used->actor.index, used->actor.generation);
    } else if (const auto *moved = std::get_if<SolidMoved>(&last->fact)) {
        std::snprintf(text, sizeof(text), "Tick %llu | Solid %u:%u moved by %u:%u", tick,
                      moved->entity.index, moved->entity.generation, moved->actor.index, moved->actor.generation);
    }
    return text;
}

inline std::string hud_lever_state(const WorldPlay &play) {
    if (const auto lever = play.lever_snapshot())
        return std::string("Lever ") + (lever->leverOn ? "ON" : "OFF") +
               "  |  Lamp " + (lever->lampOn ? "ON" : "OFF");
    return {};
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
