#pragma once

#include "../../app/world_host.hpp"
#include "birch/input_actions.hpp"

#include <charconv>

namespace dangerous_cavern {

class Controls final : public birch::app::GameControls {
    using Bindings = birch::InputActions<SDL_Scancode, 14>;
    using Action = Bindings::Action;
    Bindings bindings_{std::array{
        Action{"Forward", SDL_SCANCODE_W}, Action{"Back", SDL_SCANCODE_S},
        Action{"Left", SDL_SCANCODE_A}, Action{"Right", SDL_SCANCODE_D},
        Action{"Jump / rise", SDL_SCANCODE_SPACE}, Action{"Dive", SDL_SCANCODE_C},
        Action{"Sprint", SDL_SCANCODE_LSHIFT}, Action{"Slide", SDL_SCANCODE_LCTRL},
        Action{"Interact", SDL_SCANCODE_F}, Action{"Ability", SDL_SCANCODE_R},
        Action{"Bag", SDL_SCANCODE_B}, Action{"Map", SDL_SCANCODE_M},
        Action{"Objectives", SDL_SCANCODE_J}, Action{"Class equipment", SDL_SCANCODE_E}}};

    std::size_t row_{};
    bool open_{}, listening_{}, reserved_{};
    SDL_Scancode pending_{};

    // The hotbar, modal navigation and fixed bag actions need their own keys.
    static bool allowed(SDL_Scancode code) {
        const bool letter = code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z;
        return (letter && code != SDL_SCANCODE_Q && code != SDL_SCANCODE_G &&
                code != SDL_SCANCODE_X && code != SDL_SCANCODE_Y) || code == SDL_SCANCODE_SPACE ||
               code == SDL_SCANCODE_LCTRL || code == SDL_SCANCODE_LSHIFT;
    }
    std::string save() const {
        std::string out;
        for (auto key : bindings_.keys())
            out += std::to_string(static_cast<int>(key)) + ",";
        return out;
    }
    void cancel_edit() {
        listening_ = reserved_ = false;
        pending_ = SDL_SCANCODE_UNKNOWN;
    }
    struct Layout {
        float scale, x, y;
        explicit Layout(birch::ui::Viewport view)
            : scale(std::min({(view.height - 32.F) / 564.F, (view.width - 24.F) / 640.F, 1.3F})),
              x((view.width - 620.F * scale) * .5F), y((view.height - 556.F * scale) * .5F) {}
        static constexpr float firstRow = 76.F, step = 27.F;
    };

  public:
    explicit Controls(std::string_view data) {
        if (data.empty())
            return;
        Bindings::Map map{};
        for (std::size_t i = 0; i < map.size(); ++i) {
            if (i + 1 == map.size() && data.empty()) {
                // Preserve all legacy bindings, even if E already belongs to
                // another action. Prefer an unused key over a silent swap.
                for (const auto candidate : {SDL_SCANCODE_E, SDL_SCANCODE_U, SDL_SCANCODE_O,
                                             SDL_SCANCODE_P, SDL_SCANCODE_N, SDL_SCANCODE_Z,
                                             SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_V,
                                             SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_M,
                                             SDL_SCANCODE_F, SDL_SCANCODE_S}) {
                    if (std::ranges::find(map, candidate) == map.end()) {
                        map.back() = candidate;
                        break;
                    }
                }
                break;
            }
            const auto *end = data.data() + data.size();
            int value{};
            const auto parsed = std::from_chars(data.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr == end || *parsed.ptr != ',' ||
                value <= 0 || value >= SDL_SCANCODE_COUNT || !allowed(static_cast<SDL_Scancode>(value)))
                return;
            map[i] = static_cast<SDL_Scancode>(value);
            data.remove_prefix(static_cast<std::size_t>(parsed.ptr + 1 - data.data()));
        }
        if (data.empty())
            bindings_.restore(map);
    }

    SDL_Scancode key(SDL_Scancode original) const override { return bindings_.physical(original); }
    SDL_Scancode translate(SDL_Scancode physical) const override { return bindings_.translate(physical); }
    void reset() override { bindings_.reset(); }
    void open_menu() override {
        open_ = true;
        cancel_edit();
    }
    bool menu_open() const override { return open_; }

    void menu(const SDL_Event &event, std::string &stored, birch::ui::Viewport viewport,
              std::optional<birch::Vec3> click, bool controller) override {
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            cancel_edit();
            return;
        }
        const auto count = bindings_.keys().size();
        if (click) {
            const Layout layout(viewport);
            if (layout.scale <= 0.F)
                return;
            const float x = (click->x - layout.x) / layout.scale;
            const float y = (click->y - layout.y) / layout.scale;
            if (y >= 502 && y < 541 && x >= 24 && x < 168) {
                if (!listening_)
                    open_ = false;
                cancel_edit();
            } else if (y >= 502 && y < 541 && x >= 402 && x < 596 && !listening_) {
                reset();
                stored.clear();
            } else if (!listening_ && x >= 24 && x < 319 && y >= Layout::firstRow &&
                       y < Layout::firstRow + Layout::step * static_cast<float>(count)) {
                row_ = static_cast<std::size_t>((y - Layout::firstRow) / Layout::step);
                listening_ = true;
            } else if (pending_ && y >= 502 && y < 541 && x >= 402 && x < 596) {
                bindings_.bind(row_, pending_, true);
                stored = save();
                cancel_edit();
            }
            return;
        }

        if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
            return;
        const auto pressed = event.key.scancode;
        const bool confirm = pressed == SDL_SCANCODE_RETURN || pressed == SDL_SCANCODE_KP_ENTER;
        if (pressed == SDL_SCANCODE_ESCAPE) {
            if (!listening_)
                open_ = false;
            cancel_edit();
        } else if (listening_) {
            if (pending_ && confirm) {
                bindings_.bind(row_, pending_, true);
            } else {
                if (controller)
                    return;
                pending_ = SDL_SCANCODE_UNKNOWN;
                reserved_ = !allowed(pressed);
                if (reserved_)
                    return;
                if (!bindings_.bind(row_, pressed)) {
                    pending_ = pressed;
                    return;
                }
            }
            stored = save();
            cancel_edit();
        } else if (pressed == SDL_SCANCODE_DELETE && !controller) {
            reset();
            stored.clear();
        } else if (pressed == SDL_SCANCODE_UP || pressed == SDL_SCANCODE_DOWN) {
            row_ = (row_ + (pressed == SDL_SCANCODE_UP ? count - 1 : 1)) % count;
        } else if (confirm) {
            listening_ = true;
        }
    }

    void draw(birch::DrawList &ui, birch::ui::Viewport view, bool reversedMouse) const override {
        using namespace birch;
        const Layout layout(view);
        if (layout.scale <= 0.F)
            return;
        constexpr Color gold{1.F,.8F,.48F,1.F}, ink{.95F,.94F,.9F,1.F}, muted{.73F,.79F,.8F,1.F};
        const auto &s = layout.scale;
        const auto fill = [&](float x, float y, float w, float h, Color color) {
            ui::hud_rounded_fill(ui, layout.x+x*s, layout.y+y*s, w*s, h*s, 5.F*s, color);
        };
        const auto label = [&](float x, float y, std::string_view str, Color color, float size) {
            ui.text(layout.x+x*s, layout.y+y*s, std::string(str), size*s, color);
        };
        ui.rect(0.F, 0.F, view.width, view.height, {.008F,.013F,.02F,.64F});
        fill(0, 0, 620, 556, {.045F,.061F,.077F,.98F});
        label(24, 21, "Controls", ink, 2.75F);
        constexpr float keySize = 1.56F;
        label(24, 56, "Keyboard", gold, keySize);
        label(348, 56, "Fixed controls", gold, keySize);
        for (std::size_t i = 0; i < bindings_.keys().size(); ++i) {
            const float y = Layout::firstRow + static_cast<float>(i)*Layout::step;
            const bool selected = row_ == i;
            if (selected)
                fill(24, y, 294, 27, {.20F,.24F,.26F,1.F});
            label(34, y+6, bindings_.label(i), selected ? gold : ink, keySize);
            const std::string_view keyName = listening_ && selected ? "..." :
                                            SDL_GetScancodeName(bindings_.keys()[i]);
            label(308.F-ui.text_width(keyName, keySize*s)/s, y+6, keyName, gold, keySize);
        }
        label(348, 87, "1 to 0    Select hotbar slot", ink, keySize);
        label(348, 117, "Wheel    Cycle hotbar", ink, keySize);
        label(348, 147, reversedMouse ? "Mouse 2    Primary" : "Mouse 1    Primary", ink, keySize);
        label(348, 177, reversedMouse ? "Mouse 1    Secondary" : "Mouse 2    Secondary", ink, keySize);
        label(348, 207, "Tab    Bag pages", ink, keySize);
        label(348, 237, "Esc    Pause / cancel", ink, keySize);
        label(348, 293, "Gamepad", gold, keySize);
        label(348, 324, "Left stick    Move", ink, keySize);
        label(348, 354, "Right stick    Look", ink, keySize);
        label(348, 384, "West button    Interact", ink, keySize);
        label(348, 414, "South button    Jump / rise", ink, keySize);
        label(348, 444, "Left bumper    Class equipment", ink, keySize);

        std::string hint = "Select a row with the mouse or press Enter.";
        if (const auto conflict = bindings_.find(pending_))
            hint = "Already bound to " + std::string(bindings_.label(*conflict)) + ". Swap bindings?";
        else if (reserved_)
            hint = "That key is reserved. Try a letter, Space, Left Shift or Left Ctrl.";
        else if (listening_)
            hint = "Press the new key or cancel with Esc.";
        label(24, 477, hint, muted, 1.4F);
        fill(24, 502, 144, 39, {.15F,.19F,.22F,1.F});
        label(36, 514, listening_ ? "Cancel   Esc" : "Back   Esc", ink, 1.5F);
        if (pending_ || !listening_) {
            fill(402, 502, 194, 39, {.15F,.19F,.22F,1.F});
            label(415, 514, pending_ ? "Swap   Enter" : "Reset bindings   Del", gold, 1.5F);
        }
    }
};

} // namespace dangerous_cavern

