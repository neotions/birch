#pragma once
#include "../../app/world_menu.hpp"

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
    title,
    quit
};

// Keep the visible order independent of the pause menu's order. Each row is also its hit target.
struct StartMenu {
    struct Row {
        SoloAction action;
        float top;
        std::string_view label, detail;
    };
    static constexpr std::array<Row, 9> rows{{
        {SoloAction::onlineDomination, 88, "Online", "16v16 Discord"},
        {SoloAction::domination, 132, "Play vs AI", "16v16 Domination"},
        {SoloAction::heavenfall, 176, "Heavenfall", "8v8 Team Deathmatch"},
        {SoloAction::multiplayer, 252, "Multiplayer", "Discord / LAN"},
        {SoloAction::gauntlet, 332, "Pilot's Gauntlet", {}},
        {SoloAction::range, 376, "Firing Range", {}},
        {SoloAction::featured, 443, "Olympus 24/7", "Discord"},
        {SoloAction::settings, 510, "Settings", "K   Key bindings"},
        {SoloAction::quit, 554, "Quit", {}},
    }};
    static constexpr float width = 306, rowHeight = 40;
    float w, h, s, x, y;
    explicit StartMenu(const birch::Renderer &r)
        : w(float(r.width())), h(float(r.height())), s(std::min(w / 780.F, h / 719.F)),
          x(.064F * w), y((h - 615 * s) * .5F) {}

    int hit(float px, float py) const {
        if (px < x || px >= x + width * s)
            return -1;
        for (int i = 0; i < int(rows.size()); ++i) {
            const float top = y + rows[i].top * s;
            if (py >= top && py < top + rowHeight * s)
                return i;
        }
        return -1;
    }

    void draw(birch::DrawList &ui, int focus, std::string_view message,
              std::string_view featured = "Olympus 24/7") const {
        constexpr birch::Color ink{.025F, .066F, .096F, 1}, ice{.34F, .85F, 1, 1};
        constexpr birch::Color white{.96F, .98F, 1, 1}, muted{.73F, .81F, .87F, 1};
        // Fade the left edge across the scene, keeping the menu legible over the sky.
        const float edge = x + width * s, fade = std::min(w - edge, .32F * w);
        const auto gradient = [&](float left, float span, float from, float to) {
            const auto first = ui.vertices.size();
            ui.rect(left, 0, span, h, {.018F, .045F, .078F, from});
            for (auto i = first; i < ui.vertices.size(); ++i)
                if (ui.vertices[i].position.x > left)
                    ui.vertices[i].color.a = to;
        };
        gradient(0, edge, .97F, .86F);
        gradient(edge, fade, .86F, 0.F);

        ui.text_style = birch::DrawList::TextStyle::legacy;
        const float title = width * s / ui.text_width("BIT TITANS", 1);
        ui.text(x, y, "BIT", title, white);
        ui.text(x + ui.text_width("BIT ", title), y, "TITANS", title, ice);
        ui.text_style = birch::DrawList::TextStyle::nunito;
        const auto section = [&](float top, const std::string &name) {
            const float start = ui.text_width(name, 1.54F * s) + 13 * s;
            ui.text(x, y + top * s, name, 1.54F * s, ice);
            ui.rect(x + start, y + (top + 6) * s, width * s - start, s, {.7F, .84F, 1, .24F});
        };
        section(64, "BATTLES");
        section(228, "SERVERS");
        section(308, "TRAINING");
        ui.rect(x, y + 429 * s, width * s, s, {.7F, .84F, 1, .24F});
        ui.rect(x, y + 496 * s, width * s, s, {.7F, .84F, 1, .24F});
        for (int i = 0; i < int(rows.size()); ++i) {
            const auto &row = rows[i];
            const bool selected = focus == i;
            const float top = y + row.top * s;
            if (selected) {
                ui.rect(x, top, width * s, rowHeight * s, ice);
                if (row.detail.empty()) {
                    for (int j = -3; j <= 3; ++j)
                        ui.rect(edge - (18 + std::abs(j) * 2) * s, top + (19 + j * 2) * s, 4 * s,
                                2 * s, ink);
                }
            }
            ui.text(x + 12 * s, top + 11 * s,
                    std::string(row.action == SoloAction::featured ? featured : row.label),
                    2.12F * s, selected ? ink : white);
            if (!row.detail.empty()) {
                const float size = 1.58F * s;
                ui.text(edge - 12 * s - ui.text_width(row.detail, size), top + 14 * s,
                        std::string(row.detail), size, selected ? ink : muted);
            }
        }
        const std::string footer = message.empty() ? "v" BITTITAN_VERSION : std::string(message);
        const float size = std::min(1.45F * s, width * s / ui.text_width(footer, 1));
        ui.text(x, y + 610 * s, footer, size, muted);
    }
};
} // namespace bittitan
