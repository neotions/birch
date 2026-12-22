// Included in visuals.cpp. All presentation is sampled from an accepted host update.
namespace {
using Ink = birch::Color;
constexpr Ink frost{.96F, .96F, .96F, 1}, highlight{.94F, .94F, .94F, 1}, ember{1, .47F, .37F, 1},
    slateText{.72F, .72F, .72F, 1}, midnight{.04F, .04F, .04F, 1};

// Compose at a fixed height so round features stay circular on ultrawide displays.
// Put the identifying landmarks at the edges, clear of the two roster columns.
struct MapPoster {
    birch::DrawList &d;
    float width;
    static Ink rgb(unsigned code, float alpha = 1.F) {
        return {float(code >> 16) / 255, float(code >> 8 & 255) / 255, float(code & 255) / 255,
                alpha};
    }
    void gradient(float y, float bottom, Ink top, Ink base) {
        const auto start = d.vertices.size();
        d.rect(0, y, width, bottom - y, top);
        for (auto &v : std::span(d.vertices).subspan(start))
            if (v.position.y > y)
                v.color = base;
    }
    void triangle(Vec3 a, Vec3 b, Vec3 c, Ink tint) {
        constexpr Vec3 normal{0, 0, 1};
        d.vertices.insert(d.vertices.end(),
                          {{a, normal, tint}, {b, normal, tint}, {c, normal, tint}});
    }
    void stroke(Vec3 a, Vec3 b, float thickness, Ink tint) {
        Vec3 n = normalized(Vec3{a.y - b.y, b.x - a.x, 0}) * (thickness * .5F);
        triangle(a - n, a + n, b + n, tint);
        triangle(b + n, b - n, a - n, tint);
    }
    void disc(float x, float y, float r, Ink color, bool glow = false) {
        Vec3 last{x + r, y, 0};
        for (int n = 1; n <= 80; ++n) {
            const float angle = n * std::numbers::pi_v<float> / 40.F;
            Vec3 pt{x + r * std::cos(angle), y + r * std::sin(angle), 0};
            triangle({x, y, 0}, last, pt, color);
            if (glow) {
                d.vertices.back().color.a = 0;
                d.vertices[d.vertices.size() - 2].color.a = 0;
            }
            last = pt;
        }
    }
    void skyline() {
        gradient(0, 405, rgb(0x211a30), rgb(0xfa7951));
        gradient(405, 900, rgb(0xfa7951), rgb(0x281624));
        disc(105, 283, 211, rgb(0xff8240, .74F), true);
        disc(105, 283, 69, rgb(0xffdb8a));
        for (int n = 0; n < 6; ++n)
            d.rect(28, 285 + 11.F * n, 154, 1.F + n, rgb(0xdf6942));
        // Rooftop aerials, service levels and scattered illuminated windows.
        for (int layer = 0; layer < 3; ++layer) {
            const Ink wall = rgb(std::array{0x9c5050U, 0x4f3042U, 0x241c2bU}[layer]);
            const float pitch = 24.F + layer * 21;
            for (int n = 0; n * pitch < width + pitch; ++n) {
                const float x = n * pitch - layer * 13.F;
                const float y =
                    352 + 85.F * layer + 74 * std::sin(n * 2.3F + layer) + 39 * std::sin(n * .81F);
                d.rect(x, y, pitch + 1, 900 - y, wall);
                d.rect(x + 3, y - 13, pitch * .5F, 15, wall);
                d.rect(x + 6, y - 42, 2, 44, wall);
                if (!layer)
                    continue;
                d.rect(x, y, pitch * .25F, 900 - y, rgb(0x211622, .35F));
                for (int row = 0; row < 14; ++row)
                    for (int col = 0; col < 4; ++col)
                        if ((row * 7 + col * 17 + n * 5) % 13 < 4)
                            d.rect(x + 4 + col * pitch * .23F, y + 8 + row * 11.F, pitch * .13F, 3,
                                   rgb(0xffb574, .56F));
            }
        }
        const Ink night = rgb(0x15131d);
        const float tower = width - 139;
        d.rect(tower, 207, 90, 526, night);
        d.rect(tower + 15, 177, 58, 34, night);
        d.rect(tower + 25, 146, 27, 34, night);
        d.rect(tower + 35, 81, 4, 80, night);
        d.rect(tower + 60, 112, 2, 68, night);
        disc(tower + 37, 80, 22, rgb(0xff4736, .8F), true);
        disc(tower + 37, 80, 3, rgb(0xff8562));
        for (int j = 0; j < 17; ++j) {
            d.rect(tower + 8, 222 + j * 15.F, 46, 4, rgb(0xb86b57, j % 4 == 0 ? .9F : .33F));
            d.rect(tower + 64, 222 + j * 15.F, 18, 4, rgb(0xf5aa65, j % 5 == 0 ? .86F : .16F));
        }
        d.rect(tower + 5, 199, 3, 130, rgb(0xfe795c));
        // Elevated railway.
        for (float x = 0; x < width; x += 126)
            d.rect(x + 36, 563, 20, 337, night);
        d.rect(0, 555, width, 36, night);
        d.rect(0, 557, width, 3, rgb(0xc87758));
        for (float x = 0; x < width; x += 38)
            d.rect(x, 565, 19, 3, rgb(0xf0a86e));
        gradient(591, 900, rgb(0x211823), rgb(0x100e18));
    }
    void basin() {
        gradient(0, 400, rgb(0x233c3c), rgb(0xf5d59c));
        disc(width - 92, 237, 145, rgb(0xffe1a4, .64F), true);
        disc(width - 92, 237, 39, rgb(0xffefbb));
        for (int layer = 0; layer < 3; ++layer) {
            const Ink rock = rgb(std::array{0x898671U, 0x506559U, 0x2c4943U}[layer]);
            for (float x = -80; x < width + 240; x += 168) {
                const float y = 346 + 98.F * layer + 68 * std::sin(x * .033F + layer);
                triangle({x - 300, 770, 0}, {x, y, 0}, {x + 320, 770, 0}, rock);
            }
        }
        const auto peak = [&](float x, float y, float size) {
            triangle({x - size * 1.2F, y + size, 0}, {x, y, 0}, {x + size, y + size, 0},
                     rgb(0x38504a));
            triangle({x - size * .23F, y + size, 0}, {x, y, 0}, {x + size, y + size, 0},
                     rgb(0x76907a));
            const Vec3 summit{x, y, 0};
            // Different snow lines meet at the lit ridge.
            const Vec3 cap[]{{-.36F, .30F, 0}, {-.21F, .14F, 0},  {-.25F, .29F, 0},
                             {-.09F, .19F, 0}, {-.098F, .42F, 0}, {.04F, .20F, 0},
                             {.14F, .34F, 0},  {.105F, .15F, 0},  {.26F, .29F, 0},
                             {.25F, .25F, 0}};
            for (size_t i = 1; i < std::size(cap); ++i)
                triangle(summit, summit + cap[i - 1] * size, summit + cap[i] * size,
                         i < 5 ? rgb(0xb1bbae) : rgb(0xf4ecd5));
        };
        peak(97, 167, 397);
        peak(width * .58F, 122, 535);
        peak(width - 184, 285, 273);
        gradient(375, 577, rgb(0xc7c99f, 0), rgb(0xc7c99f, .85F));
        for (int layer = 0; layer < 3; ++layer) {
            const auto fir = rgb(std::array{0x50665bU, 0x243f38U, 0x102922U}[layer]);
            const auto step = 12.F + layer * 14.F;
            for (int n = 0; n * step < width + step; ++n) {
                const float x = n * step, y = 530.F + layer * 88 + 38 * std::sin(x * .01F + layer);
                const float h = (54.F + layer * 63) * (1.F + .4F * std::sin(n * 13.97F));
                d.rect(x - step, y, step * 2, 900 - y, fir);
                d.rect(x - 2, y - h * .55F, 4, h * .7F, fir);
                for (int j = 0; j < 4; ++j) {
                    const float half = h * (.09F + j * .029F), base = y - h * (.53F - j * .16F);
                    triangle({x - half, base, 0}, {x, base - h * .47F, 0}, {x + half, base, 0},
                             fir);
                }
            }
        }
    }
    void training(bool range) {
        gradient(0, 500, rgb(range ? 0x312729 : 0x2b243b), rgb(range ? 0xffaf51 : 0xe98084));
        const auto dark = rgb(0x191721);
        d.rect(0, 500, width, 400, dark);
        if (range) {
            for (int i = -3; i <= 3; ++i) {
                const float x = width * .5F + i * width / 7.F;
                const float y = 262.F + 49.F * std::abs(i);
                d.rect(x - 7, y, 14, 506 - y, dark);
                for (int ring = 4; ring > 0; --ring)
                    disc(x, y, ring * (26.F - 4 * std::abs(i)), ring % 2 ? rgb(0xffcb77) : dark);
                stroke({x, 500, 0}, {width * .5F + i * width * .32F, 900, 0}, 3, rgb(0xd4743a));
            }
        } else {
            disc(width * .67F, 286, 114, rgb(0xffca81));
            for (int i = 0; i < 13; ++i) {
                const float x = width * i / 13.F, y = 326.F + 109 * std::cos(i * 1.1F);
                d.rect(x, y, width / 17.F, 515 - y, dark);
                d.rect(x, y, width / 17.F, 7, rgb(0xffae61));
                for (int j = 0; j < 3; ++j) {
                    const float dx = x + 10 + j * 16.F;
                    stroke({dx, y + 17, 0}, {dx + 10, y + 27, 0}, 4, rgb(0xffae61));
                    stroke({dx + 10, y + 27, 0}, {dx, y + 37, 0}, 4, rgb(0xffae61));
                }
            }
        }
    }
    void eden() {
        gradient(0, 431, rgb(0x301b2a), rgb(0xfa905b));
        gradient(431, 900, rgb(0xfa905b), rgb(0x572827));
        for (int i = 1; i < 190; ++i)
            d.rect(std::fmod(i * 151.7F, width), float(i * i * 17 % 263), 2, 2,
                   rgb(0xffe1bf, .54F));
        disc(89, 182, 149, rgb(0xffb47c, .54F), true);
        disc(89, 182, 82, rgb(0xf2aa80));
        disc(66, 157, 65, rgb(0xd68770));
        stroke({-40, 240, 0}, {233, 121, 0}, 5, rgb(0xf9c797));
        stroke({-40, 248, 0}, {233, 129, 0}, 1, rgb(0xf9c797));
        for (int layer = 0; layer < 3; ++layer) {
            const auto wall = rgb(std::array{0xb55540U, 0x813d34U, 0x522b2bU}[layer]);
            const float step = 94.F + layer * 32;
            for (int i = 0; i * step < width + step; ++i) {
                const float x = i * step - layer * 37.F;
                const float y = 333 + 107.F * layer + 68 * std::sin(i * 1.93F + layer);
                d.rect(x, y + 41, step + 1, 800 - y, wall);
                d.rect(x + 9, y + 17, step - 17, 34, wall);
                d.rect(x + 18, y, step * .58F, 22, wall);
                d.rect(x + 18, y, step * .58F, 3, rgb(0xffab6d, .52F));
                d.rect(x + 9, y + 17, step * .48F, 14, rgb(0x371b24, .18F));
                d.rect(x, y + 42, step * .34F, 245, rgb(0x371b24, .24F));
            }
        }
        // The suspended ore line crosses the valley above the Garden.
        const auto frame = rgb(0x2e2027);
        stroke({width - 860, 553, 0}, {width, 212, 0}, 4, frame);
        stroke({width - 860, 563, 0}, {width, 222, 0}, 2, frame);
        for (int i = 0; i < 6; ++i) {
            const float x = width - 89 - i * 125.F, y = 212 + (width - x) * 341 / 860;
            d.rect(x - 2, y, 4, 39, frame);
            d.rect(x - 23, y + 34, 46, 31, frame);
            d.rect(x - 19, y + 39, 38, 9, rgb(0xfac388));
            d.rect(x - 2, y + 38, 4, 12, frame);
        }
        const float cx = width - 95, cy = 542, r = 90;
        disc(cx, cy, r, rgb(0x415752));
        disc(cx, cy - 17, 73, rgb(0x9ecea3, .44F), true);
        const auto node = [&](int ring, int n) {
            const float a = std::numbers::pi_v<float> * (n + (ring % 2) * .5F) / 10;
            return Vec3{cx + (r - 24 * ring) * std::cos(a), cy - (r - 24 * ring) * std::sin(a), 0};
        };
        for (int k = 0; k < 4; ++k)
            for (int j = 0; j < 10; ++j) {
                const auto p = node(k, j), q = node(k, j + 1);
                const Vec3 t = k == 3 ? Vec3{cx, cy, 0} : node(k + 1, j + k % 2);
                stroke(p, q, 1.5F, rgb(0xffe7bc));
                stroke(p, t, 1.F, rgb(0xd3d8b0));
                stroke(q, t, 1.F, rgb(0xd3d8b0));
            }
        d.rect(cx - r - 6, cy, 2 * r + 12, 45, frame);
        d.rect(cx - r - 6, cy + 4, 2 * r + 12, 5, rgb(0xf7a353));
        for (int j = 0; j < 8; ++j)
            d.rect(cx - r + j * 23.F, cy + 17, 14, 5, rgb(0xffd995));
        for (int i = 0; i < 3; ++i) {
            const float x = 41.F + i * 45, y = 430.F + i * 15;
            d.rect(x, y, 26, 218, frame);
            d.rect(x + 5, y - 14, 16, 17, frame);
            d.rect(x, y + 9, 26, 7, rgb(0xe79b5f));
            d.rect(x + 4, y + 30, 4, 105, rgb(0xaf6144));
        }
        d.rect(0, 580, width, 320, frame);
    }
};

void landscape(birch::DrawList &d, float w, float h, std::string_view map) {
    if (w <= 0 || h <= 0)
        return;
    const float scale = h / 900.F;
    const auto begin = d.vertices.size();
    MapPoster art{d, w / scale};
    if (map == "Downtown" || map == "City Roam")
        art.skyline();
    else if (map == "New Eden" || map == "New Eden 24/7")
        art.eden();
    else if (map == "Firing Range" || map == "Pilot's Gauntlet")
        art.training(map == "Firing Range");
    else
        art.basin();
    const auto dark = MapPoster::rgb(0x090909, .91F), clear = MapPoster::rgb(0x090909, 0);
    art.gradient(0, 295, dark, clear);
    art.gradient(528, 701, clear, dark);
    d.rect(0, 701, art.width, 199, dark);
    for (auto &v : std::span(d.vertices).subspan(begin))
        v.position *= scale;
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
    d.rect(x, y + 93 * s, w - 2 * x, 3 * s, {.24F, .24F, .24F, 1});
    const float motion = .5F - .5F * std::cos(seconds * 3.8F);
    d.rect(x + motion * (w - 2 * x - 97 * s), y + 92 * s, 97 * s, 5 * s, highlight);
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
    landscape(d, float(r.width()), float(r.height()), Match::map_name(result ? m.map : next));
    d.rect(0, 0, float(r.width()), float(r.height()), {0, 0, 0, .32F});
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
    label(768, 34, timing, 1.85F, highlight, 320, true);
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
    box(0, 76, 768, 2, {.25F, .25F, .25F, 1});
    if (m.remaining)
        box(0, 76, 768.F * m.remaining / Match::lobbyTicks, 2, highlight);
    for (int t = 0; t < 2; ++t) {
        const float x = 391.F * t;
        const auto team = t ? ember : highlight;
        box(x, 94, 377, 333, {.088F, .088F, .088F, .97F});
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
                    id == m.local ? Ink{team.r, team.g, team.b, .19F}
                                  : Ink{.121F, .121F, .121F, 1});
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
        box(i * step, 486, step - 12, 44, focus == i ? highlight : Ink{.185F, .185F, .185F, 1});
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
    ui.rect(x - 40 * s, y + 38 * s, 80 * s * u, 3 * s, highlight);
    ui.text(x - ui.text_width(digit, size) * .5F, y - 3.5F * size, digit, size, frost);
}
