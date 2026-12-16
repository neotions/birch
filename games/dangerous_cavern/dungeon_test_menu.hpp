#pragma once

#include "class_picker.hpp"
#include "dungeon_test.hpp"
#include "travel_orb_art.hpp"

namespace dangerous_cavern::dungeon_test {
inline constexpr std::size_t toggleAll = 2 + weapons.size(), strangeOnly = toggleAll + 1,
                             style = strangeOnly + 1, back = style + 1, start = back + 1;

struct Layout {
    float w, h;
    float s = std::min(w / 1024.F, h / 680.F);
    float x = w * .5F - 440 * s, y = h * .5F - 312 * s;

    picker::Rect button(std::size_t i) const {
        if (i < 2)
            return {x + i * 446 * s, y + 122 * s, 434 * s, 86 * s};
        if (i == strangeOnly)
            return {x + 223 * s, y + 220 * s, 211 * s, 48 * s};
        if (i == style)
            return {x + 446 * s, y + 220 * s, 434 * s, 48 * s};
        if (i >= back)
            return {x + (i == start ? 596 : 0) * s, y + 564 * s, (i == start ? 284 : 148) * s,
                    54 * s};
        return {x + ((i - 2) % 4) * 223 * s, y + (277 + ((i - 2) / 4) * 129) * s, 211 * s, 117 * s};
    }
};

inline void draw(birch::DrawList &ui, Layout l, const Options &options, std::size_t cursor,
                 float time) {
    using namespace birch;
    picker::upfall(ui, l.w, l.h, time);
    ui.text_style = DrawList::TextStyle::modern;
    const float s = l.s;
    const Color ink{.04F, .054F, .09F, 1}, text{.97F, .96F, .92F, 1}, soft{.73F, .78F, .87F, 1},
        gold{1, .79F, .49F, 1};
    ui.rect(0, 0, l.w, l.h, {.015F, .021F, .045F, .55F});
    auto label = [&](float x, float y, std::string_view str, float size, Color tint,
                     bool center = false) {
        ui.text(x - (center ? .5F * ui.text_width(str, size * s) : 0.F), y, std::string(str),
                size * s, tint);
    };
    label(l.x, l.y, "Dungeon Test", 3.8F, text);
    label(l.x, l.y + 82 * s, "Start at", 2.F, soft);
    label(l.x, l.y + 237 * s, "Starting weapons", 2.F, soft);
    for (std::size_t i = 0; i <= start; ++i) {
        const auto r = l.button(i);
        const float cx = r.x + r.width * .5F;
        const bool on =
            i < 2 ? i == std::size_t(options.portal) : i == style ? options.strange
                                                                 : i < toggleAll && options.selected[i - 2];
        const auto fill = [&](float d, Color c) {
            ui::hud_rounded_fill(ui, r.x + d * s, r.y + d * s, r.width - 2 * d * s,
                                 r.height - 2 * d * s, (10 - d) * s, c);
        };
        fill(0, cursor == i ? text : on ? gold : Color{.36F, .4F, .48F, 1});
        fill(cursor == i ? 3.F : 1.3F, i == start ? gold
                                       : on       ? Color{.17F, .15F, .16F, .97F}
                                                  : ink);
        if (on)
            ui::hud_rounded_fill(ui, r.x + r.width - 23 * s, r.y + 12 * s, 10 * s, 10 * s, 5 * s,
                                 gold);
        if (i < 2) {
            if (i)
                travel_art::draw(ui, travel_art::matter, r.x + 18 * s, r.y + 13 * s, 60 * s);
            else
                portraits::draw(ui, starter(Item::torch).slot, r.x + 48 * s, r.y + 43 * s, 62 * s);
            label(r.x + 96 * s, r.y + 16 * s, i ? "The Upfall" : "The Swallow", 2.12F, text);
            label(r.x + 96 * s, r.y + 49 * s, i ? "Portal bank" : "Dungeon entrance", 1.5F, soft);
        } else if (i < toggleAll) {
            const auto &weapon = weapons[i - 2];
            const auto *look = options.strange ? strange_look(weapon.slot) : nullptr;
            portraits::draw(ui, weapon.slot, cx, r.y + 43 * s, 68 * s, false, options.strange);
            label(cx, r.y + 84 * s, look ? look->name : weapon.name, 1.72F, on ? gold : soft, true);
        } else if (i == strangeOnly) {
            label(cx, r.y + 12 * s, "Strange only", 1.72F, soft, true);
        } else if (i == style) {
            label(cx, r.y + 12 * s, "Strange Dimension set", 1.72F, on ? gold : soft, true);
        } else if (i == toggleAll) {
            label(cx, r.y + 46 * s, options.all() ? "Clear all" : "Select all", 1.8F, soft, true);
        } else
            label(cx, r.y + 13 * s, i == start ? "Start test" : "Back", 2.F,
                  i == start ? ink : text, true);
    }
    label(l.x + 177 * s, l.y + 582 * s, "Level 5    /    Temporary character", 1.38F, soft);
}

inline std::size_t navigate(std::size_t i, SDL_Scancode key) {
    constexpr std::array<std::size_t, start+1> down{2, style, 6, 7, 8, 9, back, back, start, start, 3, 4, 0, 1};
    constexpr std::array<std::size_t, start+1> up{back, start, 0, strangeOnly, style, style, 2, 3, 4, 5, 0, 1, 6, 8};
    if (key == SDL_SCANCODE_DOWN)
        return down[i];
    if (key == SDL_SCANCODE_UP)
        return up[i];
    if (key == SDL_SCANCODE_LEFT)
        return i ? i - 1 : start;
    if (key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_TAB)
        return (i + 1) % (start + 1);
    return i;
}

inline bool choose(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad, Options &options,
                   bool &closed) {
    auto *window = renderer.window();
    std::size_t cursor = start;
    for (;;) {
        const Layout layout{float(renderer.width()), float(renderer.height())};
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                             e.window.windowID == SDL_GetWindowID(window))) {
                closed = true;
                return false;
            }
            gamepad.translate(e, true, true);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                const auto k = e.key.scancode;
                if (k == SDL_SCANCODE_ESCAPE)
                    return false;
                if (k != SDL_SCANCODE_SPACE && k != SDL_SCANCODE_RETURN &&
                    k != SDL_SCANCODE_KP_ENTER) {
                    cursor = navigate(cursor, k);
                    continue;
                }
            } else if (e.type == SDL_EVENT_MOUSE_MOTION || (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                                                            e.button.button == SDL_BUTTON_LEFT)) {
                int w{}, h{};
                if (!SDL_GetWindowSize(window, &w, &h) || w <= 0 || h <= 0)
                    continue;
                const bool hover = e.type == SDL_EVENT_MOUSE_MOTION;
                const auto x = (hover ? e.motion.x : e.button.x) * layout.w / w;
                const auto y = (hover ? e.motion.y : e.button.y) * layout.h / h;
                std::size_t i = 0;
                while (i <= start && !layout.button(i).contains(x, y))
                    ++i;
                if (i > start)
                    continue;
                cursor = i;
                if (hover)
                    continue;
            } else
                continue;
            if (cursor == start || cursor == back)
                return cursor == start;
            if (cursor < 2)
                options.portal = cursor == 1;
            else if (cursor == strangeOnly)
                options.select_strange_only();
            else if (cursor == style)
                options.strange = !options.strange;
            else if (cursor == toggleAll)
                options.selected.fill(!options.all());
            else
                options.selected[cursor - 2] = !options.selected[cursor - 2];
        }
        birch::DrawList ui;
        draw(ui, layout, options, cursor, float(SDL_GetTicks() % 20000) * .001F);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
        SDL_Delay(16);
    }
}
} // namespace dangerous_cavern::dungeon_test
