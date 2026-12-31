// Included in visuals.cpp. All presentation is sampled from an accepted host update.
namespace {
using Ink = birch::Color;
constexpr Ink frost{.98F, .98F, .96F, 1}, highlight{.94F, .94F, .94F, 1};
constexpr Ink sand{1, .78F, .43F, 1}, slateText{.76F, .79F, .82F, 1},
    midnight{.04F, .055F, .075F, 1};
constexpr Ink blueTeam{.39F, .8F, 1, 1}, redTeam{1, .51F, .43F, 1};

std::string_view map_title(std::string_view name) {
    const auto view = std::ranges::find(mapViews, name, &MapView::name);
    return view == mapViews.end() ? name : view->title;
}

void map_background(DrawList &d, const birch::Renderer &r, std::string_view name) {
    d.backdrop = map_image(name);
    if (!d.backdrop)
        d.rect(0, 0, float(r.width()), float(r.height()), midnight);
}

void veil(DrawList &d, float width, float top, float bottom, float from, float to) {
    const auto start = d.vertices.size();
    d.rect(0, top, width, bottom - top, {.018F, .026F, .04F, from});
    for (auto &v : std::span(d.vertices).subspan(start))
        if (v.position.y > top)
            v.color.a = to;
}

void stripes(DrawList &d, float x, float y, float s, Ink color) {
    for (int i = 0; i < 3; ++i) {
        const Vec3 base{x + i * 8 * s, y + 14 * s, 0};
        const Vec3 edge{5 * s, 0, 0}, slant{6 * s, -14 * s, 0};
        tri(d, base, base + slant, base + edge, color);
        tri(d, base + slant, base + edge + slant, base + edge, color);
    }
}

std::string round_time(int ticks) {
    const int seconds = (ticks + 59) / 60;
    return std::string(seconds < 10 ? "0:0" : "0:") + std::to_string(seconds);
}
} // namespace

void draw_loading_screen(birch::Renderer &r, std::string_view map, std::string_view stage,
                         float seconds, std::optional<float> upload) {
    DrawList d;
    const float w = float(r.width()), h = float(r.height()), s = std::min(w / 840.F, h / 540.F);
    map_background(d, r, map);
    const std::string title(map_title(map));
    if (!d.backdrop) {
        // A remote host may not have identified its arena yet. Use the title
        // Titan until we know the map, regardless of speculative terrain work.
        const auto &model = portrait(Chassis::ion);
        const float unit = 295 * s / frame(Chassis::ion).height;
        for (const auto &v : model.vertices)
            d.vertices.push_back(
                {v.position * unit + Vec3{.58F * w, .72F * h, 0}, v.normal, v.color});
    }
    const float x = .045F * w, right = w - x, track = right - x;
    veil(d, w, h - 196 * s, h - 58 * s, 0, .82F);
    veil(d, w, h - 58 * s, h, .82F, .94F);

    d.text_style = DrawList::TextStyle::nunito;
    const float titleSize = std::min(2.45F * s, track / std::max(1.F, d.text_width(title, 1)));
    d.text(x, h - 85 * s, title, titleSize, {.94F, .94F, .92F, .94F});

    const float y = h - 53 * s;
    const std::string cancel = "Esc   Cancel";
    const float key = right - d.text_width(cancel, 1.55F * s);
    d.text(key, y, cancel, 1.55F * s, slateText);
    const float fraction = std::clamp(upload.value_or(0.F), 0.F, 1.F);
    std::string status(stage);
    if (upload)
        status += "    " + std::to_string(int(fraction * 100)) + "%";
    const float font =
        std::min(1.6F * s, (key - x - 16 * s) / std::max(1.F, d.text_width(status, 1)));
    d.text(x, y, status, font, slateText);
    const float bar = h - 24 * s, thickness = std::max(1.F, 1.5F * s);
    constexpr Ink progress{.95F, .8F, .57F, .86F};
    d.rect(x, bar, track, thickness, {.85F, .88F, .93F, .19F});
    if (upload) {
        d.rect(x, bar, track * fraction, thickness, progress);
    } else {
        const float u = std::fmod(seconds * .62F, 1.F);
        const float start = std::max(0.F, u * 1.22F - .22F);
        const float end = std::min(1.F, u * 1.22F);
        d.rect(x + start * track, bar, (end - start) * track, thickness, progress);
    }
    r.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, d);
}

bool RoundPanel::switch_hit(float x, float y) const {
    return can_switch() && x >= left + 568 * scale && x < left + 768 * scale &&
           y >= top + 436 * scale && y < top + 472 * scale;
}

int RoundPanel::hit(float x, float y) const {
    x = (x - left) / scale;
    y = (y - top) / scale;
    const float step = 780.F / buttons();
    if (y < 486 || y >= 530 || x < 0 || x >= 768 || std::fmod(x, step) >= step - 12)
        return -1;
    return int(x / step);
}

void RoundPanel::draw(birch::DrawList &d, const birch::Renderer &r, int focus, bool roster) const {
    using Match = DominationMatch;
    const auto &m = match;
    const auto &seat = m.roster[m.local];
    const bool result = can_switch() && !roster;
    const auto next = m.results() ? m.upcoming_map() : m.map;
    const auto displayed = Match::map_name(result ? m.map : next);
    map_background(d, r, displayed);
    const auto location = map_title(displayed);
    const float w = float(r.width()), h = float(r.height());
    veil(d, w, 0, h * .35F, .86F, .28F);
    veil(d, w, h * .35F, h, .28F, .94F);

    d.text_style = DrawList::TextStyle::nunito;
    const auto box = [&](float x, float y, float width, float height, Ink c, float radius = 0) {
        birch::ui::hud_rounded_fill(d, left + x * scale, top + y * scale, width * scale,
                                    height * scale, radius * scale, c);
    };
    const auto label = [&](float x, float y, std::string_view text, float size, Ink c,
                           float max = 768.F, bool right = false) {
        float font = std::min(size, max / std::max(1.F, d.text_width(text, 1.F))) * scale;
        d.text(left + x * scale - (right ? d.text_width(text, font) : 0), top + y * scale,
               std::string(text), font, c);
    };

    const bool win = m.winner == Match::team(m.local);
    const auto mode = m.mode_name(m.results() && !result);
    stripes(d, left, top + 3 * scale, .82F * scale, sand);
    label(32, 0,
          std::string(mode) + "    /    " +
              (result               ? std::string(location)
               : m.results()        ? "Next round"
               : m.mini_deathmatch() ? "150 points in 10 minutes"
               : m.station()        ? "400 points in 12 minutes"
               : m.online           ? "Online"
                                    : "Solo match"),
          1.65F, slateText, 405);
    const bool tied = m.demolition() && m.winner == -1;
    const std::string_view heading = result ? (tied ? "Draw" : win ? "Victory" : "Defeat") : location;
    label(0, 27, heading, 2.45F, frost, 420);
    if (result) {
        const auto &me = m.standings[m.local];
        label(768, 1,
              std::to_string(me.kills) + " kills     " + std::to_string(me.deaths) + " deaths" +
                  (m.deathmatch ? "" : "     " + std::to_string(me.captures) + " captures"),
              1.85F, frost, 320, true);
    } else {
        const int humans = int(std::ranges::count(m.roster, true, &Match::Seat::human));
        label(768, 1,
              std::to_string(humans) + (humans == 1 ? " pilot" : " pilots") + "    /    " +
                  std::to_string(m.active_seats() - humans) + " bots",
              1.85F, frost, 320, true);
    }
    const std::string timing = m.remaining ? "Opening in   " + round_time(m.remaining)
                               : replay()  ? "Private match"
                                           : "Waiting for a loadout";
    label(768, 29, timing, 2.F, m.remaining ? sand : frost, 321, true);
    box(0, 70, 768, 2, {1, 1, 1, .2F});
    if (m.remaining)
        box(0, 70, 768.F * std::min(1.F, float(m.remaining) / Match::lobbyTicks), 2, sand);

    for (int t = 0; t < 2; ++t) {
        const float x = 391.F * t;
        const auto team = t ? redTeam : blueTeam;
        const bool localTeam = Match::team(m.local) == t;
        box(x, 85, 377, 344, {.029F, .042F, .062F, .92F}, 8);
        box(x + 6, 91, 365, 36, {team.r, team.g, team.b, .12F}, 4);
        box(x + 6, 97, 3, 24, team);
        const auto faction = m.ground_only() ? (t ? "Mars" : "Earth")
                                             : (t ? "Red team" : "Blue team");
        label(x + 18, 99, faction, 2.22F, team);
        if (result) {
            label(x + 139, 96, std::to_string(m.score[t]), 2.72F, frost, 60);
            label(x + 250, 102, "K", 1.62F, slateText, 40, true);
            label(x + (m.deathmatch ? 358 : 301), 102, "D", 1.62F, slateText, 40, true);
            if (!m.deathmatch)
                label(x + 358, 102, "CAP", 1.62F, slateText, 45, true);
        } else {
            if (localTeam)
                label(x + 140, 102, "Your team", 1.55F, slateText);
            label(x + 358, 102, "Status", 1.72F, slateText, 110, true);
        }
        const int rows = m.active_seats() / 2;
        const float rowHeight = 288.F / rows;
        const float stripe = std::min(24.F, rowHeight);
        for (int row = 0; row < rows; ++row) {
            const int id = 2 * row + t + 1;
            const auto &now = m.roster[id];
            const auto &then = m.standings[id];
            const float y = 136.F + row * rowHeight;
            const bool me = id == m.local;
            if (me) {
                box(x + 6, y - 4, 365, stripe, {team.r, team.g, team.b, .21F}, 3);
                box(x + 6, y - 2, 3, stripe - 4, team);
            } else if (row % 2)
                box(x + 6, y - 4, 365, stripe, {1, 1, 1, .037F}, 3);
            label(x + 18, y, result ? then.name : now.name, 1.75F, me ? team : frost, 186);
            if (result) {
                label(x + 250, y, std::to_string(then.kills), 1.7F, frost, 43, true);
                label(x + (m.deathmatch ? 358 : 301), y, std::to_string(then.deaths), 1.7F, frost,
                      43, true);
                if (!m.deathmatch)
                    label(x + 358, y, std::to_string(then.captures), 1.7F, frost, 43, true);
            } else {
                const auto status = !now.human         ? "Bot"
                                    : now.disconnected ? "Reconnecting"
                                    : now.ready        ? "Ready"
                                                       : "Choosing gear";
                const Ink tint = !now.human                       ? slateText
                                 : now.disconnected || !now.ready ? sand
                                                                  : Ink{.52F, .95F, .75F, 1};
                label(x + 358, y, status, 1.62F, tint, 144, true);
            }
        }
    }

    if (result) {
        const auto nextTitle = map_title(Match::map_name(next));
        label(0, 446,
              "Next    /    " + std::string(nextTitle) + "    /    " +
                  std::string(m.mode_name(true)),
              1.85F, frost, 540);
    } else {
        label(0, 446,
              seat.ready ? std::string(pilot_gun(seat.next.primary).shot.name) + "    /    " +
                               std::string(pilot_gun(seat.next.anti).shot.name)
                         : "Choose a loadout to join",
              1.85F, frost, 540);
    }
    if (can_switch()) {
        box(568, 436, 200, 36, {1, 1, 1, .1F}, 5);
        box(578, 443, 37, 22, {1, 1, 1, .16F}, 3);
        label(584, 446, "Tab", 1.65F, frost);
        label(754, 446, roster ? "Final standings" : "Next roster", 1.74F, frost, 132, true);
    }
    const float step = 780.F / buttons();
    for (int i = 0; i < buttons(); ++i) {
        const auto text = i == buttons() - 1   ? "Main Menu"
                          : replay() && i == 0 ? "Play Again"
                          : seat.ready         ? "Edit loadout"
                                               : "Choose loadout";
        const auto x = i * step;
        box(x, 486, step - 12, 44, focus == i ? sand : Ink{.14F, .16F, .19F, .98F}, 6);
        label(x + 16, 498, text, 2.05F, focus == i ? midnight : frost, step - 68);
        if (focus == i)
            for (int j = -3; j <= 3; ++j)
                box(x + step - 34 - std::abs(j) * 2, 507.F + j * 2, 4, 2, midnight);
    }
}

bool opening_camera(const DominationMatch &m, birch::CameraView &camera) {
    if (!m.opening() || m.remaining <= 180)
        return false;
    const float t =
        float(DominationMatch::openingTicks - m.remaining) / DominationMatch::flyoverTicks;
    if (m.mini_deathmatch()) {
        // Pass inside the southern treeline. Start on the receiver and finish
        // looking across the service walk toward the two levels of the hall.
        camera.eye = {-22.F + 3.F * t, 16.F - 7.F * t, 44.F - 17.F * t};
        camera.target = {4.F - 5.F * t, 7.F - 1.6F * t, 19.F - 14.F * t};
    } else if (m.station()) {
        camera.eye = {-32.F + 18 * t, 14.F - 12 * t, -15.F + 3 * t};
        camera.target = {7, 8, 2};
    } else if (m.map == DominationMatch::Map::olympus) {
        camera.eye = {215.F - 44 * t, 1127.F - 31 * t, -198.F + 61 * t};
        camera.target = {92, 1075, -44};
    } else if (m.map == DominationMatch::Map::fissure) {
        camera.eye = {-38.F + 84 * t, 132.F - 40 * t, 284.F - 105 * t};
        camera.target = {0.F, 102.F, -36.F};
    } else if (m.map == DominationMatch::Map::eden) {
        camera.eye = {-258.F + 127 * t, 96.F - 68 * t, 71.F - 117 * t};
        camera.target = {0, 18, 0};
    } else if (m.map == DominationMatch::Map::mountain) {
        camera.eye = {-67.F + 54 * t, 106.F - 44 * t, 148.F - 61 * t};
        camera.target = {8.F, 32.F, -93.F - 28 * t};
    } else {
        camera.eye = {-217.F + 100 * t, 190.F - 56 * t, -258.F + 61 * t};
        camera.target = {16.F, 55.F, 12.F + 49 * t};
    }
    camera.fov_deg = 70;
    camera.far_distance = 1350;
    return true;
}

void draw_countdown(birch::DrawList &ui, const DominationMatch &m, int width, int height) {
    if (!m.opening() || m.remaining > 180)
        return;
    const float u = ((m.remaining - 1) % 60 + 1) / 60.F;
    const float s = std::min(width / 900.F, height / 600.F);
    const std::string digit = std::to_string((m.remaining + 59) / 60);
    ui.text_style = birch::DrawList::TextStyle::legacy;
    const float size = s * (5.F + 1.7F * u * u * u);
    const float x = width * .5F, y = height * .29F;
    ui.rect(x - 40 * s, y - 38 * s, 80 * s, 76 * s, {.018F, .052F, .083F, .85F});
    ui.rect(x - 40 * s, y + 38 * s, 80 * s * u, 3 * s, highlight);
    ui.text(x - ui.text_width(digit, size) * .5F, y - 3.5F * size, digit, size, frost);
}
