#pragma once
#include "../../app/world_menu.hpp"
#include "birch/ui_style.hpp"
#include "round_view.hpp"

namespace bittitan {
enum class SoloAction {
    resume,
    settings,
    gauntlet,
    multiplayer,
    onlineDomination,
    heavenfall,
    domination,
    range,
    featured,
    campaign,
    title,
    classes,
    level,
    signIn,
    home,
    quit
};

struct ProfileAvatar {
    static constexpr int side = 24;
    std::array<birch::Color, side * side> pixels;
    static std::optional<ProfileAvatar> decode(std::string_view rgb);
    void draw(birch::DrawList &ui, float x, float y, float diameter) const;
};

struct StartMenu {
    static constexpr birch::Color white{1, 1, 1, 1}, muted{.78F, .78F, .78F, 1},
        dark{.065F, .065F, .065F, 1}, buttonFill{.85F, .85F, .85F, 1};

    static void card(birch::DrawList &ui, float x, float y, float w, float h, float scale,
                     bool selected, float opacity = 1) {
        using birch::ui::hud_rounded_fill;
        hud_rounded_fill(ui, x, y, w, h, 15 * scale,
                         selected ? birch::Color{.22F, .22F, .22F, .98F * opacity}
                                  : birch::Color{.06F, .06F, .06F, .92F * opacity});
        if (selected)
            hud_rounded_fill(ui, x, y + h * .23F, 3 * scale, h * .54F, 1.5F * scale,
                             {1, 1, 1, opacity});
    }

    struct Row {
        SoloAction action;
        std::string_view label, group{}, detail{}, scene{};
        float left{}, width{};
    };
    static constexpr std::array<Row, 14> rows{
        {{SoloAction::onlineDomination, "Domination", "MULTIPLAYER", "16 vs 16", "Downtown"},
         {SoloAction::domination, "Domination", "PLAY VS AI", "16 vs 16", "New Eden"},
         {SoloAction::heavenfall, "Heavenfall", "PLAY VS AI", "Team Deathmatch   /   8 vs 8",
          "Heavenfall"},
         {SoloAction::multiplayer, "Private Match", "MULTIPLAYER", "Host or join", "Fissure"},
         {SoloAction::gauntlet, "Pilot's Gauntlet", "TRAINING", "Movement course",
          "Pilot's Gauntlet"},
         {SoloAction::range, "Firing Range", "TRAINING", "Weapon practice", "Firing Range"},
         {SoloAction::featured, "Olympus 24/7", "MULTIPLAYER", "Featured", "Olympus"},
         {SoloAction::settings, "Settings", {}, {}, {}, 593, 120},
         {SoloAction::quit, "Quit", {}, {}, {}, 900, 92},
         {SoloAction::home, "Play", {}, {}, {}, 245, 88},
         {SoloAction::level, "Level", {}, {}, {}, 337, 102},
         {SoloAction::classes, "Classes", {}, {}, {}, 443, 142},
         {SoloAction::signIn, "Sign in with Discord", {}, {}, {}, 733, 259},
         {SoloAction::campaign, "Second Shift", "CAMPAIGN", "Olympus  /  F board  /  Space jump",
          "Olympus"}}};
    static constexpr int groups[][3] = {{0, 6, 3}, {1, 2, -1}, {4, 5, 13}};
    static constexpr int count = int(std::size(groups));
    static int columns(int group) {
        return groups[group][2] < 0 ? 2 : 3;
    }
    static int index(int item) {
        for (int g = 0; g < count; ++g)
            for (int c = 0; c < columns(g); ++c)
                if (groups[g][c] == item)
                    return g;
        return count;
    }
    static int column(int item) {
        int g = index(item);
        if (g < count)
            for (int c = 0; c < columns(g); ++c)
                if (groups[g][c] == item)
                    return c;
        return 0;
    }
    struct Wheel {
        int center{}, preview{};
        float offset{}, fraction{}, horizontal{};
        static constexpr float fadeSeconds = .15F;
        float fade = 1;
        std::array<float, rows.size()> fadeFrom{};
        void update(double dt) {
            offset *= std::exp(-17.F * float(dt));
            if (std::abs(offset) < .002F)
                offset = 0;
            fade = std::min(1.F, fade + float(dt) / fadeSeconds);
        }
        auto artwork_weights() const {
            const float t = fade * fade * (3 - 2 * fade);
            auto weights = fadeFrom;
            for (auto &weight : weights)
                weight *= 1 - t;
            weights[preview] += t;
            return weights;
        }
        void preview_item(int item) {
            if (item == preview)
                return;
            // A second scroll starts from the visible mix, even halfway through a fade.
            fadeFrom = artwork_weights();
            fade = 0;
            preview = item;
        }
        void select(int item) {
            int target = index(item);
            if (target == count)
                return;
            offset = std::remainder(offset + float(target - center), float(count));
            center = target;
            preview_item(item);
        }
        int scroll(float dx, float dy, int focus) {
            const bool sideways = std::abs(dx) > std::abs(dy);
            auto &pending = sideways ? horizontal : fraction;
            pending += sideways ? dx : dy;
            int steps = int(std::trunc(pending));
            pending -= steps;
            if (!steps)
                return focus;
            if (sideways) {
                int n = columns(center);
                select(groups[center][(column(preview) + n + steps % n) % n]);
                return preview;
            }
            int next = (center + count + steps % count) % count;
            select(groups[next][std::min(column(preview), columns(next) - 1)]);
            return preview;
        }
        static unsigned image(int item, std::string_view featured) {
            return map_image(item == 6 ? featured : rows[item].scene);
        }
        unsigned artwork(std::string_view featured) const {
            return image(preview, featured);
        }
        void blend_artwork(birch::DrawList &ui, std::string_view featured) const {
            if (fade >= 1)
                return;
            const auto weights = artwork_weights();
            float total = weights[preview];
            for (int item = 0; item < int(weights.size()); ++item) {
                if (item == preview || weights[item] < .001F)
                    continue;
                // Normalize each layer against the images already underneath it.
                total += weights[item];
                ui.backdropLayers.push_back({image(item, featured), weights[item] / total});
            }
        }
    };
    struct Box {
        float left, top, width, height, opacity;
    };
    const Wheel &wheel;
    float w, h, s, x, y;
    explicit StartMenu(const birch::Renderer &r, const Wheel &state)
        : wheel(state), w(float(r.width())), h(float(r.height())),
          s(std::min(w / 1090.F, h / 705.F)), x(49 * s), y((h - 663 * s) * .5F) {}
    Box box(int item) const {
        const auto &a = rows[item];
        if (a.group.empty())
            return {a.left, item == 8 ? 625.F : 0.F, a.width, item == 8 ? 38.F : 50.F, 1};
        // Project the visible arc of a drum. Both input and paint use this animated position.
        const float distance =
            std::remainder(float(index(item) - wheel.center) + wheel.offset, float(count));
        const float d = std::abs(distance);
        const float scale = 1 - .32F * std::min(d, 1.5F);
        const float gap = 16 * scale, width = 320 * scale;
        const float left = column(item) * (width + gap);
        const float middle = 350 + 224 * std::sin(1.02F * distance);
        return {left, middle - 61 * scale, width, 122 * scale,
                std::clamp((1.5F - d) * 2, 0.F, 1.F)};
    }
    int hit(float px, float py) const {
        px = (px - x) / s;
        py = (py - y) / s;
        for (int i = 0; i < int(rows.size()); ++i) {
            const auto a = box(i);
            if (a.opacity > .12F && px >= a.left && px < a.left + a.width && py >= a.top &&
                py < a.top + a.height)
                return i;
        }
        return -1;
    }
    static int navigate(int current, SDL_Scancode key, bool shift) {
        constexpr std::array order{9, 10, 11, 7, 12, 0, 6, 3, 1, 2, 4, 5, 13, 8};
        const int n = int(order.size());
        const int pos = int(std::ranges::find(order, current) - order.begin());
        if (pos == n)
            return current;
        if (key == SDL_SCANCODE_TAB)
            return order[(pos + (shift ? n - 1 : 1)) % n];
        const int group = index(current);
        if (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_UP) {
            bool up = key == SDL_SCANCODE_UP;
            if (current == 8)
                return up ? groups[count - 1][0] : 9;
            if (group == count)
                return up ? 8 : groups[0][0];
            int next = group + (up ? -1 : 1);
            if (next < 0)
                return 9;
            if (next == count)
                return 8;
            return groups[next][std::min(column(current), columns(next) - 1)];
        }
        if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) {
            int step = key == SDL_SCANCODE_LEFT ? -1 : 1;
            if (group < count) {
                int size = columns(group);
                return groups[group][(column(current) + size + step) % size];
            }
            if (current != 8)
                return order[(pos + 5 + step) % 5];
        }
        return current;
    }
    void background(birch::DrawList &ui, unsigned image, float headerFade = 55) const {
        ui.backdrop = image;
        const float fullBlur = w * .28F;
        ui.blurRegions.push_back({0, 0, fullBlur, h, 0});
        ui.blurRegions.push_back({fullBlur, 0, w - fullBlur, h, 0, true});
        shade(ui, 0, 0, w, h, {0, 0, 0, .40F});
        ui.rect(0, 0, w, y + 50 * s, {.01F, .01F, .01F, .78F});
        shade(ui, 0, y + 50 * s, w, headerFade * s, {.01F, .01F, .01F, .78F}, true);
        ui.rect(0, y + 615 * s, w, h - y - 615 * s, {.01F, .01F, .01F, .75F});
        ui.text_style = birch::DrawList::TextStyle::legacy;
        const float title = 209 * s / ui.text_width("BIT TITANS", 1);
        ui.text(x, y + 13 * s, "BIT", title, white);
        ui.text(x + ui.text_width("BIT ", title), y + 13 * s, "TITANS", title, muted);
        ui.text_style = birch::DrawList::TextStyle::nunito;
    }
    static void discord_icon(birch::DrawList &ui, float x, float y, float width);
    void draw_account(birch::DrawList &ui, Box b, std::string_view label,
                      std::string_view account, const std::optional<ProfileAvatar> &avatar) const;
    void draw(birch::DrawList &ui, int focus, std::string_view message, std::string_view featured,
              std::string_view account, const std::optional<ProfileAvatar> &avatar) const {
        background(ui, wheel.artwork(featured));
        wheel.blend_artwork(ui, featured);
        for (int i = 0; i < int(rows.size()); ++i) {
            auto &a = rows[i];
            auto b = box(i);
            if (!b.opacity)
                continue;
            float l = x + b.left * s, t = y + b.top * s;
            bool active = i == focus;
            if (a.group.empty()) {
                if (active || a.action == SoloAction::signIn)
                    birch::ui::hud_rounded_fill(ui, l, t, b.width * s, b.height * s, 9 * s,
                                                active ? birch::Color{.25F, .25F, .25F, 1} : dark);
                if (active || i == 9)
                    birch::ui::hud_rounded_fill(ui, l + 12 * s, t + (b.height - 3) * s,
                                                (b.width - 24) * s, 3 * s, 1.5F * s, white);
                if (a.action == SoloAction::signIn) {
                    draw_account(ui, b, a.label, account, avatar);
                    continue;
                }
                const auto label = a.label;
                float size = std::min(1.94F * s, (b.width - 30) * s / ui.text_width(label, 1));
                ui.text(l + (b.width * s - ui.text_width(label, size)) * .5F,
                        t + (b.height - 18) * .5F * s, std::string(label), size, white);
                continue;
            }
            const float q = b.width * s / 320;
            bool selected = i == wheel.preview;
            const float depth = std::clamp((1 - b.width / 320) * 3.125F, 0.F, 1.F);
            const float alpha = b.opacity * (selected ? 1.F : 1 - .30F * depth);
            if (column(i) == 0) {
                auto heading = i == 4 ? "TRAINING & CAMPAIGN" : std::string(a.group);
                const float font = 2.1F * q;
                const float labelWidth = ui.text_width(heading, font) + 36 * q;
                birch::ui::hud_rounded_fill(ui, l, t - 37 * q, labelWidth, 32 * q, 8 * q,
                                            {.06F, .06F, .06F, .94F * b.opacity});
                ui.text(l + 15 * q, t - 30 * q, heading, font, {1, 1, 1, b.opacity});
            }
            const float width = b.width * s, height = b.height * s;
            card(ui, l, t, width, height, q, selected, b.opacity * (1 - .18F * depth));
            const auto label = i == 6 ? std::string(featured) + " 24/7" : std::string(a.label);
            float size = std::min(3.05F * q, 282 * q / ui.text_width(label, 1));
            ui.text(l + 19 * q, t + 33 * q, label, size, {1, 1, 1, alpha});
            auto detail = std::string(a.detail);
            float sub = std::min(1.86F * q, 282 * q / ui.text_width(detail, 1));
            ui.text(l + 19 * q, t + 78 * q, detail, sub, {.82F, .82F, .82F, alpha});
        }
        std::string footer = message.empty() ? "v" BITTITAN_VERSION : std::string(message);
        ui.text(x, y + 634 * s, footer, std::min(1.65F * s, 880 * s / ui.text_width(footer, 1)),
                muted);
    }
    static void shade(birch::DrawList &ui, float l, float t, float width, float height,
                      birch::Color color, bool vertical = false) {
        auto first = ui.vertices.size();
        ui.rect(l, t, width, height, color);
        for (auto j = first; j < ui.vertices.size(); ++j)
            if (vertical ? ui.vertices[j].position.y > t : ui.vertices[j].position.x > l)
                ui.vertices[j].color.a = 0;
    }
};

struct LobbyLayout {
    struct Tile {
        float x, y, w, h;
        bool contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };
    static constexpr std::array<Tile, 7> tiles{{{0, 117, 352, 103},
                                                {0, 433, 720, 69},
                                                {0, 279, 230, 97},
                                                {245, 279, 230, 97},
                                                {490, 279, 230, 97},
                                                {368, 117, 352, 103},
                                                {0, 621, 122, 39}}};
    static constexpr Tile confirmLogin{0, 419, 302, 56}, cancelLogin{318, 419, 154, 56};
    static constexpr Tile action{480, 539, 240, 54};
    static constexpr std::array order{0, 5, 2, 3, 4, 1, 6};
    static Tile tile(int i, bool privateOnly) {
        auto b = tiles[i];
        if (privateOnly && i != 6) {
            if (i == 0 || i == 5)
                return {};
            if (i == 1)
                b.y = 368;
            else {
                b.y = 171;
                b.h = 117;
            }
        }
        return b;
    }
    static int navigate(int current, SDL_Scancode key, bool shift, bool privateOnly) {
        if (privateOnly) {
            if (key == SDL_SCANCODE_UP && current >= 2 && current <= 4)
                return 6;
            if (key == SDL_SCANCODE_DOWN && current == 6)
                return 2;
            if (key == SDL_SCANCODE_TAB && current == (shift ? 2 : 6))
                return shift ? 6 : 2;
        }
        constexpr int up[]{6, 2, 0, 5, 5, 6, 1}, down[]{2, 6, 1, 1, 1, 3, 0};
        if (key == SDL_SCANCODE_UP)
            return up[current];
        if (key == SDL_SCANCODE_DOWN)
            return down[current];
        if (key == SDL_SCANCODE_TAB) {
            int pos = int(std::ranges::find(order, current) - order.begin());
            return order[(pos + (shift ? 6 : 1)) % 7];
        }
        if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) {
            if (current == 0 || current == 5)
                return 5 - current;
            if (current >= 2 && current <= 4)
                return 2 + (current - 2 + (key == SDL_SCANCODE_LEFT ? 2 : 1)) % 3;
        }
        return current;
    }
    static int hit(const StartMenu &layout, float x, float y, bool privateOnly) {
        x = (x - layout.x) / layout.s;
        y = (y - layout.y) / layout.s;
        for (int i : order)
            if (tile(i, privateOnly).contains(x, y))
                return i;
        return action.contains(x, y) ? 7 : -1;
    }
};
} // namespace bittitan
