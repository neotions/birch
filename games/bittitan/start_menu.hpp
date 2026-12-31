#pragma once
#include "../../app/world_menu.hpp"
#include "birch/ui_style.hpp"
#include "round_view.hpp"

namespace bittitan {
enum class SoloAction {
    resume,
    settings,
    gauntlet,
    roam,
    miniDeathmatch,
    demolition,
    onlineDomination,
    onlineAssault,
    range,
    assault,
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
    // The same item IDs drive drawing, hit testing, focus and keyboard order.
    enum Item {
        domination,
        roam,
        gauntlet,
        range,
        assault,
        settings,
        quit,
        home,
        level,
        classes,
        signIn,
        campaign,
        miniDeathmatch,
        localAssault,
        demolition,
        itemCount
    };
    static constexpr std::array<Row, itemCount> rows{
        {{SoloAction::onlineDomination, "Domination", "MULTIPLAYER", "16 vs 16", "Downtown"},
         {SoloAction::roam, "Roam", "SOLO", "Superflat", "Roam"},
         {SoloAction::gauntlet, "Pilot's Gauntlet", "TRAINING", "Movement course",
          "Pilot's Gauntlet"},
         {SoloAction::range, "Firing Range", "TRAINING", "Weapon practice", "Firing Range"},
         {SoloAction::onlineAssault, "Olympus Assault", "MULTIPLAYER", "6 vs 6", "Olympus"},
         {SoloAction::settings, "Settings", {}, {}, {}, 593, 120},
         {SoloAction::quit, "Quit", {}, {}, {}, 900, 92},
         {SoloAction::home, "Play", {}, {}, {}, 245, 88},
         {SoloAction::level, "Level", {}, {}, {}, 337, 102},
         {SoloAction::classes, "Classes", {}, {}, {}, 443, 142},
         {SoloAction::signIn, "Sign in with Discord", {}, {}, {}, 733, 259},
         {SoloAction::campaign, "Heavenfall", "CAMPAIGN", "Central Station  /  Martian Defense",
          "Heavenfall"},
         {SoloAction::miniDeathmatch, "Death Match Mini", "SOLO", "Uplink  /  4 vs 4 bots",
          "Uplink"},
         {SoloAction::assault, "Olympus Assault", "SOLO", "6 vs 6  /  Bots", "Olympus"},
         {SoloAction::demolition, "Demolition", "SOLO", "Breakers  /  6 vs 6 bots", "Breakers"}}};
    static constexpr int groups[][4] = {{assault, domination, -1, -1},
                                        {roam, miniDeathmatch, localAssault, demolition},
                                        {gauntlet, range, campaign, -1}};
    static constexpr int count = int(std::size(groups));
    static int columns(int group) {
        return int(std::ranges::find(groups[group], -1) - std::begin(groups[group]));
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
        int center{}, preview = groups[0][0];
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
        static unsigned image(int item, std::string_view) {
            return map_image(rows[item].scene);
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
            return {a.left, item == quit ? 625.F : 0.F, a.width, item == quit ? 38.F : 50.F, 1};
        // Project the visible arc of a drum. Both input and paint use this animated position.
        const float distance =
            std::remainder(float(index(item) - wheel.center) + wheel.offset, float(count));
        const float d = std::abs(distance);
        const float scale = 1 - .32F * std::min(d, 1.5F);
        // Keep the same 992-unit span and gutter when a fourth card shares the row.
        const float gap = 16 * scale, width = (columns(index(item)) == 4 ? 236.F : 320.F) * scale;
        const float left = float(column(item)) * (width + gap);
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
        constexpr std::array<int, itemCount> order{
            home, level, classes, settings, signIn, assault, domination, roam, miniDeathmatch,
            localAssault, demolition, gauntlet, range, campaign, quit};
        const int n = int(order.size());
        const int pos = int(std::ranges::find(order, current) - order.begin());
        if (pos == n)
            return current;
        if (key == SDL_SCANCODE_TAB)
            return order[(pos + (shift ? n - 1 : 1)) % n];
        const int group = index(current);
        if (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_UP) {
            bool up = key == SDL_SCANCODE_UP;
            if (current == quit)
                return up ? groups[count - 1][0] : home;
            if (group == count)
                return up ? quit : groups[0][0];
            int next = group + (up ? -1 : 1);
            if (next < 0)
                return home;
            if (next == count)
                return quit;
            return groups[next][std::min(column(current), columns(next) - 1)];
        }
        if (key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_RIGHT) {
            int step = key == SDL_SCANCODE_LEFT ? -1 : 1;
            if (group < count) {
                int size = columns(group);
                return groups[group][(column(current) + size + step) % size];
            }
            if (current != quit)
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
                if (active || i == home)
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
            const float q = b.height * s / 122;
            bool selected = i == wheel.preview;
            const float depth = std::clamp((1 - b.height / 122) * 3.125F, 0.F, 1.F);
            const float alpha = b.opacity * (selected ? 1.F : 1 - .30F * depth);
            if (column(i) == 0) {
                auto heading = i == gauntlet ? "TRAINING & CAMPAIGN" : std::string(a.group);
                const float font = 2.1F * q;
                const float labelWidth = ui.text_width(heading, font) + 36 * q;
                birch::ui::hud_rounded_fill(ui, l, t - 37 * q, labelWidth, 32 * q, 8 * q,
                                            {.06F, .06F, .06F, .94F * b.opacity});
                ui.text(l + 15 * q, t - 30 * q, heading, font, {1, 1, 1, b.opacity});
            }
            const float width = b.width * s, height = b.height * s;
            card(ui, l, t, width, height, q, selected, b.opacity * (1 - .18F * depth));
            const auto label = std::string(a.label);
            const float available = width - 38 * q;
            float size = std::min(3.05F * q, available / ui.text_width(label, 1));
            ui.text(l + 19 * q, t + 33 * q, label, size, {1, 1, 1, alpha});
            auto detail = std::string(a.detail);
            float sub = std::min(1.86F * q, available / ui.text_width(detail, 1));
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

struct AccountLayout {
    struct Tile {
        float x, y, w, h;
        bool contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };
    static constexpr Tile career(int index) {
        return {196.F * static_cast<float>(index), 517, 182, 62};
    }
    static constexpr Tile confirmLogin{0, 419, 302, 56}, cancelLogin{318, 419, 154, 56};
};
} // namespace bittitan
