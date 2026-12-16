#pragma once
#include "world_menu.hpp"

namespace birch::app {
// This edits the next mount. Never resize a live worker pool or tear down a
// multiplayer session behind a pause menu.
class StreamMenu {
    static constexpr int save = static_cast<int>(streamFields.size()) + 1;
    static constexpr int cancel = save + 1;
    static constexpr int rows = cancel + 1;
    StreamSettings draft_ = streamPresets.front().values;
    int row_{};
    bool active_{};

    void change(int delta) {
        if (row_ == 0)
            draft_ = cycle_preset(draft_, delta);
        else if (row_ < save)
            streamFields[static_cast<std::size_t>(row_ - 1)].adjust(draft_, delta);
    }

  public:
    bool active() const { return active_; }
    void open(StreamSettings current) {
        draft_ = current;
        row_ = 0;
        active_ = true;
    }

    void key(SDL_Scancode code, StreamSettings &target) {
        switch (code) {
        case SDL_SCANCODE_UP: row_ = (row_ + rows - 1) % rows; break;
        case SDL_SCANCODE_TAB:
        case SDL_SCANCODE_DOWN: row_ = (row_ + 1) % rows; break;
        case SDL_SCANCODE_LEFT: change(-1); break;
        case SDL_SCANCODE_RIGHT: change(1); break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
            if (row_ == save) target = draft_;
            if (row_ >= save) active_ = false;
            else change(1);
            break;
        case SDL_SCANCODE_ESCAPE: active_ = false; break;
        default: break;
        }
    }

    void event(const SDL_Event &e, const Renderer &renderer, StreamSettings &target) {
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (!e.key.repeat || e.key.scancode == SDL_SCANCODE_LEFT || e.key.scancode == SDL_SCANCODE_RIGHT)
                key(e.key.scancode, target);
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            const auto body = menu_layout(renderer, rows, 32);
            const auto point = drawable_pointer(renderer, e.button.x, e.button.y);
            const int hit = body.hit(point.x, point.y);
            if (hit < 0) return;
            row_ = hit;
            if (hit >= save) key(SDL_SCANCODE_RETURN, target);
            else change(point.x < body.right() - 79 * body.scale ? -1 : 1);
        }
    }

    void draw(DrawList &ui, const Renderer &renderer) const {
        draw(ui, static_cast<float>(renderer.width()), static_cast<float>(renderer.height()));
    }

    void draw(DrawList &ui, float width, float height) const {
        const MenuLayout body{width, height, rows, 32};
        menu_panel(ui, body, "Terrain streaming", "Saved changes take effect on the next world load.");
        const auto row = [&](int i, std::string_view label, std::string_view value) {
            menu_row(ui, body, i, label, {}, {}, {}, row_ == i);
            const float s = body.scale, y = body.rowTop(i) + 3.F * s;
            const float right = body.right();
            hud_rounded_fill(ui, right - 158 * s, y, 158 * s, 22 * s, 5 * s, panelInset);
            ui.text(right - 149 * s, y + 5 * s, "<", 1.55F * s, menuAccent);
            ui.text(right - 17 * s, y + 5 * s, ">", 1.55F * s, menuAccent);
            const float font = std::min(1.62F * s, 114 * s / std::max(1.F, ui.text_width(value, 1.F)));
            ui.text(right - 79 * s - ui.text_width(value, font) * .5F, y + 5 * s,
                    std::string(value), font, menuText);
        };
        const auto *preset = preset_for(draft_);
        row(0, preset ? "Preset   /   " + std::string(preset->target) : "Preset", stream_name(draft_));
        int i = 0;
        for (const auto &field : streamFields) {
            const auto value = draft_.*field.member;
            const bool automatic = !value && (field.member == &StreamSettings::gpuMiB ||
                                              field.member == &StreamSettings::workers);
            row(++i, field.label, automatic ? "Auto" : std::to_string(value));
        }
        menu_row(ui, body, save, "Save for next load", {}, {}, {}, row_ == save, true);
        menu_row(ui, body, cancel, "Cancel", "Esc", {}, {}, row_ == cancel);
        const bool churn = draft_.retention < draft_.cells / kColumnWidth && draft_.cells > kColumnWidth;
        menu_text(ui, body, 22, MenuLayout::header + rows * body.step + 8,
                  churn ? "Short retention can reload regions on backtracking."
                        : "Up / Down selects    Left / Right changes    Enter confirms",
                  1.3F, menuMuted);
    }
};
} // namespace birch::app
