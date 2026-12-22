// Included in visuals.cpp. All presentation is sampled from an accepted host update.
namespace {
using Ink = birch::Color;
constexpr Ink frost{.93F, .98F, 1, 1}, iceBlue{.31F, .86F, 1, 1}, ember{1, .47F, .37F, 1},
    slateText{.64F, .76F, .82F, 1}, midnight{.018F, .052F, .083F, 1};

void landscape(birch::DrawList &d, float w, float h, std::string_view map) {
    const bool city = map == "Downtown" || map == "City Roam";
    const bool summit = map == "Cinder Basin";
    const auto first = d.vertices.size();
    d.rect(0, 0, w, h, {.053F, .19F, .30F, 1});
    for (auto i = first; i < d.vertices.size(); ++i)
        if (d.vertices[i].position.y > 0)
            d.vertices[i].color = {.92F, .65F, .42F, 1};
    const float r = .136F * h;
    for (int i = -52; i < 52; ++i) {
        const float dx = r * std::sqrt(1.F - std::pow((i + .5F) / 52.F, 2.F));
        d.rect(.735F * w - dx, .34F * h + i * r / 52, dx * 2, r / 52 + .6F, {1, .86F, .62F, 1});
    }
    // Each silhouette is a strip of trapezoids. Vary the summit and city skyline independently.
    const auto slope = [&](float l, float high, float right, float low, Ink tint) {
        const auto start = d.vertices.size();
        d.rect(l * w, 0, (right - l) * w, h, tint);
        for (auto i = start; i < d.vertices.size(); ++i) {
            auto &v = d.vertices[i].position;
            if (v.y == 0)
                v.y = (v.x < (l + right) * w * .5F ? high : low) * h;
        }
    };
    for (int i = 0; i < 26; ++i) {
        const auto peak = [](int n) {
            return .435F + .051F * std::sin(n * 1.81F) + .04F * std::cos(n * .56F);
        };
        slope(i / 26.F, peak(i), (i + 1) / 26.F, peak(i + 1), {.25F, .4F, .48F, 1});
    }
    if (summit || !city) {
        const float tip = summit ? .57F : .32F, y = summit ? .21F : .31F;
        slope(0, .64F, tip, y, {.13F, .30F, .39F, 1});
        slope(tip, y, 1, .64F, {.065F, .19F, .28F, 1});
        slope(tip - .09F, y + .068F, tip, y, {.73F, .84F, .83F, 1});
        slope(tip, y, tip + .075F, y + .075F, {.40F, .60F, .69F, 1});
        slope(0, .67F, tip - .026F, y + .046F, {.13F, .30F, .39F, 1});
        slope(tip - .026F, y + .046F, tip + .01F, y + .091F, {.13F, .30F, .39F, 1});
        slope(tip + .01F, y + .091F, tip + .055F, y + .07F, {.065F, .19F, .28F, 1});
        slope(tip + .055F, y + .07F, 1, .59F, {.065F, .19F, .28F, 1});
    }
    if (!summit) {
        for (int i = city ? 0 : 14; i < 32; ++i) {
            const float x = i * w / 32,
                        y = h * (.61F - ((i * 17) % 23) * .01F - (i == 20 || i == 22 ? .19F : 0.F));
            d.rect(x, y, w * .032F, h - y, {.065F, .17F, .23F, 1});
            d.rect(x, y, w * .006F, h - y, {.21F, .35F, .39F, 1});
            for (int j = 1; j <= 6; ++j)
                d.rect(x + w * .012F, y + j * h * .014F, w * .012F, h * .0026F,
                       (i + j) % 4 ? Ink{.20F, .36F, .43F, 1} : Ink{1, .73F, .48F, 1});
        }
    }
    for (int i = 0; i < 14; ++i) {
        const auto ridge = [](int n) { return .62F + .04F * std::sin(n * 1.52F); };
        slope(i / 14.F, ridge(i), (i + 1) / 14.F, ridge(i + 1), midnight);
    }
}

std::string round_time(int ticks) {
    const int seconds = (ticks + 59) / 60;
    return std::string(seconds < 10 ? "0:0" : "0:") + std::to_string(seconds);
}
} // namespace

void draw_loading_screen(birch::Renderer &r, std::string_view map, std::string_view stage,
                         float seconds) {
    birch::DrawList d;
    const float w = float(r.width()), h = float(r.height()), s = std::min(w / 850.F, h / 560.F);
    landscape(d, w, h, map);
    const float x = .076F * w, y = h * .706F;
    d.text(x, y, std::string(map), 4.55F * s, frost);
    d.text_style = birch::DrawList::TextStyle::nunito;
    d.text(x, y + 56 * s, std::string(stage), 2.F * s, slateText);
    const std::string back = "Esc   Cancel";
    d.text(w - x - d.text_width(back, 1.75F * s), y + 56 * s, back, 1.75F * s, slateText);
    d.rect(x, y + 93 * s, w - 2 * x, 3 * s, {.1F, .23F, .29F, 1});
    const float motion = .5F - .5F * std::cos(seconds * 3.8F);
    d.rect(x + motion * (w - 2 * x - 97 * s), y + 92 * s, 97 * s, 5 * s, iceBlue);
    r.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, d);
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
    const bool result = m.results() && seat.participated && !roster;
    const auto next = m.results() ? m.upcoming_map() : m.map;
    const int humans = int(std::ranges::count(m.roster, true, &Match::Seat::human));
    landscape(d, float(r.width()), float(r.height()), Match::map_name(next));
    d.rect(0, 0, float(r.width()), float(r.height()), {.012F, .037F, .06F, .76F});
    const auto box = [&](float x, float y, float w, float h, Ink c) {
        d.rect(left + x * scale, top + y * scale, w * scale, h * scale, c);
    };
    const auto label = [&](float x, float y, std::string text, float size, Ink c, float max = 768.F,
                           bool right = false) {
        float font = std::min(size, max / std::max(1.F, d.text_width(text, 1.F))) * scale;
        d.text(left + x * scale - (right ? d.text_width(text, font) : 0), top + y * scale, text,
               font, c);
    };
    const bool win = m.winner == Match::team(m.local);
    d.text_style = birch::DrawList::TextStyle::legacy;
    label(0, 2,
          result           ? (win ? "VICTORY" : "DEFEAT")
          : m.edenPlaylist ? "NEW EDEN 24/7"
                           : "DOMINATION",
          3.7F, frost);
    d.text_style = birch::DrawList::TextStyle::nunito;
    const std::string heading =
        (m.results() ? "Next   /   " : "") +
        std::string(m.edenPlaylist ? m.mode_name(m.results()) : Match::map_name(next));
    label(768, 2, heading, 2.4F, frost, 350, true);
    const std::string timing = m.remaining ? "Opening in   " + round_time(m.remaining)
                               : replay()  ? "Private match"
                                           : "Waiting for a loadout";
    label(768, 34, timing, 1.85F, iceBlue, 320, true);
    if (result) {
        const auto &me = m.standings[m.local];
        label(0, 46,
              std::string(Match::map_name(m.map)) + "    /    " + std::to_string(me.kills) +
                  " kills     " + std::to_string(me.deaths) + " deaths     " +
                  (m.deathmatch ? "" : std::to_string(me.captures) + " captures"),
              1.75F, slateText, 430);
    } else {
        label(0, 46,
              m.online ? std::to_string(humans) + " pilots    /    " + std::to_string(24 - humans) +
                             " open seats with bots"
                       : "Private match    /    23 bots",
              1.8F, slateText);
    }
    box(0, 76, 768, 2, {.14F, .25F, .30F, 1});
    if (m.remaining)
        box(0, 76, 768.F * m.remaining / Match::lobbyTicks, 2, iceBlue);
    for (int t = 0; t < 2; ++t) {
        const float x = 391.F * t;
        const auto team = t ? ember : iceBlue;
        box(x, 94, 377, 333, {.022F, .061F, .092F, .97F});
        box(x, 94, 377, 3, team);
        label(x + 13, 108, t ? "RED" : "BLUE", 2.05F, team);
        if (result) {
            label(x + 88, 106, std::to_string(m.score[t]), 2.35F, frost);
            label(x + 244, 110, "K", 1.55F, slateText, 40, true);
            label(x + 299, 110, "D", 1.55F, slateText, 40, true);
            if (!m.deathmatch)
                label(x + 361, 110, "CAP", 1.55F, slateText, 45, true);
        } else
            label(x + 361, 110, "STATUS", 1.52F, slateText, 110, true);
        for (int row = 0; row < 12; ++row) {
            const int id = 2 * row + t + 1;
            const auto &now = m.roster[id];
            const auto &then = m.standings[id];
            const float y = 137.F + row * 23.65F;
            if (id == m.local || row % 2 == 0)
                box(x + 1, y - 3, 375, 23,
                    id == m.local ? Ink{team.r, team.g, team.b, .21F} : Ink{.055F, .101F, .14F, 1});
            if (id == m.local)
                box(x + 1, y - 3, 3, 23, team);
            label(x + 13, y, result ? then.name : now.name, 1.69F, id == m.local ? team : frost,
                  194);
            if (result) {
                label(x + 244, y, std::to_string(then.kills), 1.63F, frost, 43, true);
                label(x + 299, y, std::to_string(then.deaths), 1.63F, frost, 43, true);
                if (!m.deathmatch)
                    label(x + 361, y, std::to_string(then.captures), 1.63F, frost, 43, true);
            } else
                label(x + 361, y,
                      !now.human         ? "Bot"
                      : now.disconnected ? "Reconnecting"
                      : now.ready        ? "Ready"
                                         : "Choosing gear",
                      1.55F, now.human ? team : slateText, 139, true);
        }
    }
    label(0, 447,
          seat.ready ? std::string(pilot_gun(seat.next.primary).shot.name) + "    /    " +
                           std::string(pilot_gun(seat.next.anti).shot.name)
                     : "Choose a loadout to join",
          1.81F, frost, 410);
    if (m.results() && seat.participated)
        label(768, 447, roster ? "Tab    Final standings" : "Tab    Next roster", 1.62F, slateText,
              220, true);
    const float step = 780.F / buttons();
    for (int i = 0; i < buttons(); ++i) {
        const auto text = i == buttons() - 1   ? "Main Menu"
                          : replay() && i == 0 ? "Play Again"
                          : seat.ready         ? "Edit loadout"
                                               : "Choose loadout";
        box(i * step, 486, step - 12, 44, focus == i ? iceBlue : Ink{.07F, .15F, .21F, 1});
        label(i * step + 16, 498, text, 2.F, focus == i ? midnight : frost, step - 45);
    }
}

bool opening_camera(const DominationMatch &m, birch::CameraView &camera) {
    if (!m.opening() || m.remaining <= 180)
        return false;
    const float t =
        float(DominationMatch::openingTicks - m.remaining) / DominationMatch::flyoverTicks;
    if (m.map == DominationMatch::Map::eden) {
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
    ui.rect(x - 40 * s, y + 38 * s, 80 * s * u, 3 * s, iceBlue);
    ui.text(x - ui.text_width(digit, size) * .5F, y - 3.5F * size, digit, size, frost);
}
