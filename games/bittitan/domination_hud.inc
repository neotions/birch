// Use the same neutral pose for the loadout and the side-on kill feed.
void pilot_item_model(DrawList &model, const Game &game, int slot) {
    Player pose{};
    pose.chassis = Chassis::pilot;
    pose.selected = slot;
    pose.ammo = pilot_gun(slot).magazine;
    Vec3 socket{}, tip{};
    cockpit(model, game, 0, 0, 0, 1, 1, 73, socket, tip, &pose);
}

struct FeedIcon {
    static constexpr int width = 68, height = 16;
    struct Run {
        int x, y, length;
    };
    std::vector<Run> runs;

    // Union triangle scanlines once per model. Keep gaps such as trigger guards.
    void project(const DrawList &model) {
        float left = 100, right = -100, top = -100, bottom = 100;
        for (const auto &v : model.vertices) {
            left = std::min(left, v.position.z);
            right = std::max(right, v.position.z);
            top = std::max(top, v.position.y);
            bottom = std::min(bottom, v.position.y);
        }
        if (right <= left || top <= bottom)
            return;
        const float scale = std::min(width / (right - left), height / (top - bottom));
        const auto pixel = [&](float z) {
            return std::clamp(int(std::round(width * .5F + (z - (left + right) * .5F) * scale)),
                              0, width);
        };
        for (int y = 0; y < height; ++y) {
            const float row = (top + bottom) * .5F + (height * .5F - float(y) - .5F) / scale;
            std::array<bool, width> mask{};
            for (size_t i = 0; i + 2 < model.vertices.size(); i += 3) {
                int first = width, last = 0;
                for (size_t j = 0; j < 3; ++j) {
                    const auto a = model.vertices[i + j].position;
                    const auto b = model.vertices[i + (j + 1) % 3].position;
                    if ((a.y > row) == (b.y > row))
                        continue;
                    const int x = pixel(std::lerp(a.z, b.z, (row - a.y) / (b.y - a.y)));
                    first = std::min(first, x);
                    last = std::max(last, x);
                }
                for (int x = first; x < last; ++x)
                    mask[x] = true;
            }
            for (int x = 0; x < width;) {
                if (!mask[x]) {
                    ++x;
                    continue;
                }
                const int start = x;
                while (x < width && mask[x])
                    ++x;
                runs.push_back({start, y, x - start});
            }
        }
    }
};

const FeedIcon *feed_icon(const Game &game, WeaponId weapon) {
    static std::array<FeedIcon, pilotSlots> icons;
    for (int slot = 0; slot < pilotSlots; ++slot) {
        if (pilot_gun(slot).shot.id != weapon)
            continue;
        auto &icon = icons[slot];
        if (icon.runs.empty()) {
            DrawList model;
            pilot_item_model(model, game, slot);
            icon.project(model);
        }
        return icon.runs.empty() ? nullptr : &icon;
    }
    return nullptr;
}

constexpr Color teamBlue{.22F, .76F, 1}, teamRed{1, .32F, .2F}, neutral{.91F, .90F, .78F};
constexpr Color side_color(int local, int team) {
    const int friendly = local > 0 ? DominationMatch::team(local) : 0;
    return team < 0 ? neutral : team == friendly ? teamBlue : teamRed;
}
static_assert(side_color(1, 0) == teamBlue && side_color(1, 1) == teamRed);
static_assert(side_color(2, 1) == teamBlue && side_color(2, 0) == teamRed);
static_assert(side_color(1, -1) == neutral && side_color(2, -1) == neutral);

Color team_color(const DominationMatch &m, int team) {
    return side_color(m.local, team);
}
// Follow the rider's vault to the hatch. This affects presentation only.
// Hit tests and ownership stay with the pilot until the host transfers control.
bool boarding_pose(const Game &g, const Player &pilot, Player &rider,
                   birch::CameraView *camera = nullptr) {
    if (!g.team_match() || pilot.chassis != Chassis::pilot || pilot.armor <= 0 || pilot.actor < 1 ||
        pilot.actor > DominationMatch::seats)
        return false;
    const auto &seat = g.match().roster[pilot.actor];
    if (!seat.board)
        return false;
    auto parked = g.allies().find(pilot.actor + DominationMatch::seats);
    if (parked == g.allies().end() || parked->second.armor <= 0)
        return false;
    const auto &walker = parked->second;
    const auto &spec = frame(walker.chassis);
    const float t = std::clamp(seat.board / 48.F, 0.F, 1.F);
    const float ease = t * t * (3 - 2 * t);
    const auto cabin = walker.feet + Vec3{0, spec.height * .73F, 0};
    const Vec3 dir{std::sin(walker.hullYaw), 0, -std::cos(walker.hullYaw)};
    rider = pilot;
    rider.feet = lerp(pilot.feet, cabin + dir * (spec.radius * .65F), ease) +
                 Vec3{0, 5.F * t * (1.F - t), 0};
    rider.traversal.stance = ease;
    rider.yaw = walker.hullYaw;
    rider.jetTicks = t < .7F ? 4 : 0;
    if (camera) {
        // Ride up to the cockpit from eye level, retaining the pilot's aim.
        const auto aim = camera->target - camera->eye;
        const auto seatEye = walker.feet + Vec3{0, spec.height * .84F, 0};
        const auto path = lerp(camera->eye, seatEye, ease) + Vec3{0, 5.F * t * (1.F - t), 0};
        camera->eye = g.mission().physics().camera_sweep(camera->eye, path, .15F);
        camera->target = camera->eye + aim;
    }
    return true;
}

void objective_ring(DrawList &scene, const Arena &arena, Vec3 at, float radius, Color c) {
    for (int i = 0; i < 48; ++i) {
        const float a = float(i) * std::numbers::pi_v<float> / 24;
        const auto point = [&](float angle) {
            const float px = at.x + std::cos(angle) * radius;
            const float pz = at.z + std::sin(angle) * radius;
            const float py = arena.mountain() ? arena.ground(px, pz) + .18F : at.y + .14F;
            return Vec3{px, py, pz};
        };
        strut(scene, point(a), point(a + .115F), .23F, .09F, c, true);
    }
}
// Ownership still uses the team's color and the standard 12 m ring.
// The physical pennants pick up the local machinery's silhouette.
void colony_beacon(DrawList &scene, Vec3 base, int k, float side, Color team) {
    constexpr Color ceramic{.93F, .93F, .86F};
    auto point = [&](float x, float h) { return base + Vec3{x * side, h, 0}; };
    auto beam = [&](float x, float h, float u, float y, Color c, float w, bool lit = false) {
        strut(scene, point(x, h), point(u, y), w, w, c, lit);
    };
    brick(scene, point(0, .44F), {.82F, .88F, .71F}, iron);
    brick(scene, point(0, .86F), {.88F, .16F, .75F}, team, true);
    beam(0, .9F, 0, 4.8F, ceramic, .24F);
    if (k == 0) {
        // A folding crane jib with a suspended double pennant.
        beam(0, 3, 1.7F, 4.72F, iron, .23F);
        beam(-.44F, 4.8F, 2.6F, 4.8F, ceramic, .24F);
        for (float x : {1.8F, 2.32F})
            beam(x, 4.65F, x, 3.15F, team, .39F, true);
    } else if (k == 1) {
        for (float s : {-1.F, 1.F}) {
            beam(0, 3, s * .63F, 3.62F, iron, .26F);
            beam(s * .63F, 3.62F, s * .63F, 5.46F, team, .38F, true);
        }
        beam(0, 4.8F, 0, 6.15F, team, .22F, true);
    } else if (k == 3) {
        constexpr float turn = std::numbers::pi_v<float> / 4;
        for (int i = 0; i < 8; ++i)
            beam(.94F * std::cos(turn * i), 4.76F + .94F * std::sin(turn * i),
                 .94F * std::cos(turn * (i + 1)), 4.76F + .94F * std::sin(turn * (i + 1)), team,
                 .24F, true);
        brick(scene, point(0, 4.76F), {.63F, .63F, .48F}, team, true);
    } else {
        for (float s : {-1.F, 1.F}) {
            beam(0, 3.6F, s * 1.6F, 5.16F, team, .37F, true);
            beam(0, 2.65F, s * 1.6F, 4.21F, team, .23F, true);
        }
    }
}
// The streamers are world geometry. The mast lamps climb with the same
// signed progress the host sends to the score strip.
void olympus_pennant(DrawList &scene, Vec3 at, const DominationMatch &m, int k, int tick) {
    const auto &flag = m.flags[k];
    const Color owner = team_color(m, flag.owner);
    const Color leading = team_color(m, flag.progress < 0 ? 1 : 0);
    const auto storm = olympus::weather(tick, at);
    const float phase = storm.seconds * (4.F + 4.F * storm.gale) + at.z;
    brick(scene, at + Vec3{0, .42F, 0}, {.86F, .84F, .86F}, iron);
    brick(scene, at + Vec3{0, .84F, 0}, {.93F, .16F, .93F}, owner, true);
    brick(scene, at + Vec3{0, 3.62F, 0}, {.22F, 5.46F, .22F}, iron);
    for (int i = 0; i < 12; ++i) {
        const bool lit = std::abs(flag.progress) * 12 >= (i + 1) * DominationMatch::full;
        brick(scene, at + Vec3{0, 1.25F + .26F * i, 0}, {.32F, .17F, .32F}, lit ? leading : neutral,
              lit);
    }
    brick(scene, at + Vec3{0, 6.43F, 0}, {.38F, .32F, .38F},
          flag.contested ? Color{1, .56F, .08F} : owner, true);
    Vec3 last = at + Vec3{0, 5.49F, 0};
    for (int i = 1; i <= 12; ++i) {
        const float t = i / 12.F;
        const float flutter = t * .37F * std::sin(phase - t * 7);
        const auto next = at + Vec3{-2.56F * t + flutter * .55F,
                                    5.49F + t * (.2F * storm.gale - .21F) + .14F * flutter,
                                    1.7F * t + flutter * .82F};
        strut(scene, last, next, .125F, 1.32F, i == 2 ? iron : owner, true);
        last = next;
    }
}
void match_world(DrawList &scene, const Game &g, const Prompts &keys) {
    const auto &m = g.match();
    const auto &arena = g.mission();
    if (arena.downtown()) {
        using namespace city_layout;
        constexpr Color ready{.21F, .98F, .88F}, waiting{1.F, .62F, .12F};
        for (float side : {-1.F, 1.F}) {
            const Lift car(m.elapsed, side);
            const Vec3 at{side * shaftX, car.height(), shaft_z(side)};
            brick(scene, at - Vec3{0, .15F, 0}, {5.55F, .3F, 5.55F}, iron);
            for (float s : {-1.F, 1.F})
                brick(scene, at + Vec3{s * 2.42F, .02F, 0}, {.13F, .04F, 5.1F}, ready, true);
            for (bool top : {false, true}) {
                const float y = top ? deck : lobby;
                const bool open = car.up != top && car.time < Lift::dwell;
                const float x = side * (top ? upperDoor : lowerDoor);
                if (!open)
                    brick(scene, {x, y + 2.F, shaft_z(side)}, {.12F, 4.F, 5.6F}, iron);
                brick(scene, {x + side * (top ? -1.5F : .15F), y + 3.8F, shaft_z(side)},
                      {.1F, .18F, 5.5F}, open ? ready : waiting, true);
            }
        }
    }
    if ((g.domination() || arena.olympus()) && !m.deathmatch)
        for (int k = 0; k < DominationMatch::flagCount; ++k) {
            const auto tint = team_color(m, m.flags[k].owner);
            const auto center = m.flag_pos(k);
            objective_ring(scene, arena, center, 12, tint);
            for (float side : {-1.F, 1.F}) {
                auto base = center + Vec3{0, 0, side * 11.8F};
                if (arena.olympus()) {
                    // Keep the lower pair clear of the train and the open cliff edge.
                    if (k == 2)
                        base = center + Vec3{11.8F * side, 0, 0};
                    olympus_pennant(scene, base, m, k, g.tick());
                    continue;
                }
                if (arena.mountain())
                    base.y = arena.ground(base.x, base.z);
                if (arena.eden() && k != 2) {
                    colony_beacon(scene, base, k, side, tint);
                    continue;
                }
                brick(scene, base + Vec3{0, 2, 0}, {.26F, 4, .26F}, iron);
                brick(scene, base + Vec3{0, 4.65F, 0}, {.33F, 1.4F, .33F}, tint, true);
                brick(scene, base + Vec3{.75F, 4.8F, 0}, {1.5F, .84F, .13F}, tint, true);
            }
        }
    if (keys.preview >= 0 && !is_aircraft(Chassis(keys.preview)))
        if (const auto at = g.drop_site(Chassis(keys.preview), g.player()))
            objective_ring(scene, arena, *at, frame(Chassis(keys.preview)).radius + 1.F,
                           teamBlue);
    for (int id = 1; id <= m.active_seats(); ++id) {
        const auto &s = m.roster[id];
        if (!s.drop)
            continue;
        const float t = float(s.drop) / 150.F;
        const bool gantry = m.ground_only() && !g.assault_state();
        const float height = (gantry ? orbital::dropHeight : 240.F) * t * (1.28F - .28F * t);
        const auto tint = team_color(m, DominationMatch::team(id));
        objective_ring(scene, arena, s.landing, 4, tint);
        const auto at = s.landing + Vec3{0, height, 0};
        mech(scene, s.vehicle, at, DominationMatch::team(id) ? -1.57F : 1.57F, {}, 0, 0, .7F);
        for (float side : {-1.F, 1.F})
            strut(scene, at + Vec3{side, 3, 0}, at + Vec3{side, 11, 0}, .32F, .32F, tint, true);
    }
}
// A single emblem links each objective on the score strip, radar and world view.
void flag_badge(DrawList &d, Vec3 at, int k, const DominationMatch &m, float radius) {
    const auto &flag = m.flags[k];
    const auto color = team_color(m, flag.owner);
    const auto diamond = [&](float r, Color ink) {
        Vec3 x{r, 0, 0}, y{0, r, 0};
        tri(d, at - y, at + x, at + y, ink);
        tri(d, at - y, at - x, at + y, ink);
    };
    diamond(radius + 1.5F, {.025F, .044F, .065F, .92F});
    diamond(radius, color);
    diamond(radius * .83F, {.035F, .075F, .104F, 1});
    const float size = radius * .123F;
    centered(d, at.x, at.y - size * 4.8F, std::string(1, char('A' + k)), size,
             blend(color, paper, .58F));
    if (flag.contested) {
        for (float side : {-1.F, 1.F}) {
            const Vec3 x{side * radius, 0, 0}, y{0, radius * .56F, 0};
            tri(d, at + x * 1.16F, at + x * .61F - y, at + x * .61F + y, {1.F, .69F, .13F, 1.F});
        }
    }
}

void air_symbol(DrawList &d, Vec3 center, float radius, Color color) {
    const auto at = [&](float x, float y) { return center + Vec3{x, y, 0} * radius; };
    tri(d, at(0, -1.1F), at(-.26F, .8F), at(.26F, .8F), color);
    for (float side : {-1.F, 1.F}) {
        tri(d, at(0, -.45F), at(side, .28F), at(0, .25F), color);
        tri(d, at(side, .28F), at(side, .53F), at(0, .25F), color);
        tri(d, at(0, .38F), at(side * .47F, .9F), at(0, .77F), color);
    }
}

void radar_contact(DrawList &d, Vec3 at, Color color, Chassis chassis, bool grunt, int firing) {
    if (firing) {
        const float t = float(firing) / Player::radarLifetime;
        const float radius = 8.F - 2.F * t;
        for (int i = 0; i < 16; ++i) {
            const float a = float(i) * std::numbers::pi_v<float> / 8.F;
            d.rect(at.x + std::cos(a) * radius - .6F, at.y + std::sin(a) * radius - .6F, 1.2F, 1.2F,
                   {color.r, color.g, color.b, t});
        }
    }
    for (float pad : {1.F, 0.F}) {
        const Color ink = pad ? Color{.02F, .04F, .07F, .96F} : color;
        if (grunt) {
            const float r = 1.65F + pad;
            birch::ui::hud_rounded_fill(d, at.x - r, at.y - r, 2 * r, 2 * r, r, ink);
        } else if (is_aircraft(chassis)) {
            air_symbol(d, at, 5.6F + 1.5F * pad, ink);
        } else if (chassis == Chassis::pilot) {
            const float r = 3.4F + 1.5F * pad;
            tri(d, at + Vec3{0, -r, 0}, at + Vec3{-r, r * .75F, 0}, at + Vec3{r, r * .75F, 0}, ink);
        } else {
            const float r = 3.7F + pad;
            d.rect(at.x - r, at.y - r, 2 * r, 2 * r, ink);
            d.rect(at.x - 1.6F, at.y - 1.6F, 3.2F, 3.2F, inset);
        }
    }
}

// Radar symbols share the same limited map border when flags line up.
struct RadarLayout {
    std::array<Vec3, DominationMatch::flagCount> placed{};
    int count{};
    Vec3 place(Vec3 anchor, float dx, float dy, Vec3 low, Vec3 high, auto reserved) {
        Vec3 best = anchor;
        float cost = 1.e12F;
        constexpr int reach = DominationMatch::flagCount;
        for (int y = -reach; y <= reach && cost > 0.F; ++y)
            for (int x = -reach; x <= reach; ++x) {
                Vec3 p{std::clamp(anchor.x + x * dx, low.x, high.x),
                       std::clamp(anchor.y + y * dy, low.y, high.y), 0};
                const float dist = lengthSquared(p - anchor);
                // Subpixel roundoff must not change the winner of a tie.
                if (dist >= cost - .05F || reserved(p))
                    continue;
                bool free = true;
                for (int j = 0; j < count; ++j)
                    if (std::abs(p.x - placed[j].x) < dx - .1F &&
                        std::abs(p.y - placed[j].y) < dy - .1F)
                        free = false;
                if (free) {
                    best = p;
                    cost = dist;
                }
            }
        placed[count++] = best;
        return best;
    }
};

// The floor rings, radar and score strip share the west/east equipment colors.
constexpr std::array siteColors{Color{1.F, .65F, .12F}, Color{.14F, 1.F, .86F},
                                Color{.96F, .94F, .86F}};

void site_symbol(DrawList &d, Vec3 point, int index, const breakers::Site &site, float radius) {
    const auto diamond = [&](float r, Color ink) {
        const Vec3 x{r, 0, 0}, y{0, r, 0};
        tri(d, point - x, point - y, point + x, ink);
        tri(d, point + x, point + y, point - x, ink);
    };
    diamond(radius + 1.5F, rubber);
    diamond(radius, site.destroyed ? steel : siteColors[index]);
    diamond(radius - 2.5F, rubber);
    if (site.destroyed) {
        d.rect(point.x - radius, point.y - 1, radius * 2, 2, steel);
    } else if (site.fuse) {
        if (site.fuse % 30 < 15)
            diamond(radius - 3.F, teamRed);
        else
            diamond(radius - 4.F, paper);
    } else {
        for (int bar = 0; bar <= index; ++bar)
            d.rect(point.x + float(bar * 3) - float(index) * 1.5F - .8F, point.y - 2.F, 1.6F, 4.F,
                   siteColors[index]);
    }
}

void breakers_radar(DrawList &d, const DominationMatch &m, Vec3 feet, Vec3 right, Vec3 forward,
                    Vec3 center, float scale) {
    RadarLayout layout;
    constexpr Vec3 extent{60, 60, 0};
    for (int i = 0; i < int(breakers::sites.size()); ++i) {
        if (!m.bombs.active(i) || m.bombs.sites[i].destroyed)
            continue;
        const auto delta = breakers::sites[i] - feet;
        const Vec3 v = Vec3{dot(delta, right), -dot(delta, forward), 0} * scale;
        const float limit = std::max(std::abs(v.x), std::abs(v.y)) / extent.x;
        // Keep the direction true all the way into the ring, clear of the self glyph.
        const auto bearing = lengthSquared(v) > .01F ? birch::normalized(v) : Vec3{0, -1, 0};
        const auto offset = lengthSquared(v) < 17 * 17 ? bearing * 17.F : v / std::max(1.F, limit);
        const auto point =
            layout.place(center + offset, 18.F, 18.F, center - extent, center + extent,
                         [&](Vec3 p) { return lengthSquared(p - center) < 15 * 15; });
        if (limit > 1.F) {
            const Vec3 side{-bearing.y, bearing.x, 0};
            const auto base = point + bearing * 8.F;
            tri(d, base - side * 4.F, base + side * 4.F, base + bearing * 5.F, siteColors[i]);
        }
        site_symbol(d, point, i, m.bombs.sites[i], 8.F);
    }
}

void radar_flags(DrawList &d, const DominationMatch &m, Vec3 feet, Vec3 right, Vec3 forward,
                 Vec3 center) {
    RadarLayout layout;
    constexpr Vec3 extent{65, 65, 0};
    for (int k = 0; !m.deathmatch && k < DominationMatch::flagCount; ++k) {
        const Vec3 offset = m.flag_pos(k) - feet;
        Vec3 v = Vec3{dot(offset, right), -dot(offset, forward), 0} * radarScale;
        v = v / std::max(1.F, std::max(std::abs(v.x), std::abs(v.y)) / extent.x);
        const auto point =
            layout.place(center + v, 21.F, 21.F, center - extent, center + extent,
                         [&](Vec3 p) { return lengthSquared(p - center) < 17 * 17; });
        flag_badge(d, point, k, m, 10.5F);
    }
}

void flag_navigation(DrawList &d, float w, float h, const Game &g, const birch::CameraView &view) {
    constexpr Color dark{.025F, .044F, .065F, .91F};
    const auto pins = navigation::project(g, view, w, h);
    if (g.match().deathmatch)
        return;
    // Draw distant indicators first so the nearer flag remains legible.
    for (auto it = pins.rbegin(); it != pins.rend(); ++it) {
        const auto &pin = *it;
        if (pin.opacity <= 0.F)
            continue;
        const auto &m = g.match();
        const auto &flag = m.flags[pin.flag];
        const auto tint = team_color(m, flag.owner);
        const auto pos = pin.position();
        const auto fade_since = [&](size_t first, float alpha) {
            for (auto j = first; j < d.vertices.size(); ++j)
                d.vertices[j].color.a *= alpha;
        };
        if (pin.edge > 0.F) {
            const auto first = d.vertices.size();
            const auto dir = pin.direction;
            const Vec3 side{-dir.y, dir.x, 0};
            const auto base = pos + dir * 15.F;
            const auto arrow = [&](float size, Color ink) {
                tri(d, base + side * size, base - side * size, base + dir * (1.2F * size), ink);
            };
            arrow(7.F, dark);
            arrow(5.F, tint);
            fade_since(first, pin.opacity * pin.edge);
        }
        if (pin.detail > 0.F) {
            const auto first = d.vertices.size();
            const bool vertical = std::abs(pin.height) > 15.F;
            const auto range = std::to_string(std::lround(pin.range)) + " m";
            const float width = d.text_width(range, 1.2F) + (vertical ? 17.F : 9.F);
            const auto foot = pin.badge + Vec3{0, navigation::lift, 0};
            const float tip = navigation::fade(length(foot - Vec3{w * .5F, h * .5F, 0}), 13, 25);
            const auto end = foot - Vec3{0, 9, 0};
            const auto stem = [&](float halfWidth, Color color) {
                const Vec3 side{halfWidth, 0, 0};
                const auto start = pos + Vec3{0, 26, 0};
                tri(d, start - side, start + side, end + side, color);
                tri(d, start - side, end - side, end + side, color);
            };
            stem(1.2F, dark);
            stem(.56F, tint);
            tri(d, foot + Vec3{-5, -10, 0}, foot + Vec3{5, -10, 0}, foot, dark);
            tri(d, foot + Vec3{-3, -9, 0}, foot + Vec3{3, -9, 0}, foot - Vec3{0, 3, 0}, tint);
            fade_since(first, tip);
            birch::ui::hud_rounded_fill(d, pos.x - width * .5F, pos.y + 12, width, 14, 3, dark);
            centered(d, pos.x + (vertical ? 4.F : 0.F), pos.y + 13.3F, range, 1.2F, paper);
            if (vertical) {
                const float sign = pin.height > 0 ? -1.F : 1.F;
                const Vec3 mid{pos.x - width * .5F + 7.F, pos.y + 19, 0};
                tri(d, mid + Vec3{-3.4F, -2.F * sign, 0}, mid + Vec3{3.4F, -2.F * sign, 0},
                    mid + Vec3{0, 3.F * sign, 0}, tint);
            }
            fade_since(first, pin.opacity * pin.detail);
        }
        const auto first = d.vertices.size();
        flag_badge(d, pos, pin.flag, m, 12.5F);
        fade_since(first, pin.opacity);
    }
}

// The three Pilot cards share outer dimensions and a common inset. Fit the
// longest weapon once so changing selection never shifts the other labels.
constexpr float pilotCardHeight = 68.F, pilotPadding = 9.F;
void pilot_weapons(DrawList &d, float x, float y, float width,
                   std::span<const birch::ui::ActionSlotView> slots, size_t selected) {
    constexpr float gap = 6.F;
    const float cell = (width - 2 * pilotPadding + gap) / float(slots.size()) - gap;
    float nameScale = 1.62F, keyScale = 2.F;
    for (const auto &slot : slots) {
        nameScale = std::min(nameScale, (cell - 10) / std::max(1.F, d.text_width(slot.name, 1)));
        keyScale = std::min(keyScale, (cell - 10) / std::max(1.F, d.text_width(slot.keyLabel, 1)));
    }
    birch::ui::glass_card(d, x, y, width, pilotCardHeight);
    for (size_t i = 0; i < slots.size(); ++i) {
        const float left = x + pilotPadding + float(i) * (cell + gap);
        const auto ink = i == selected ? birch::ui::ui_neutral(.08F, 1.F) : paper;
        const auto fill =
            i == selected ? birch::ui::ui_neutral(.85F, .92F) : birch::ui::ui_neutral(.92F, .16F);
        birch::ui::hud_rounded_fill(d, left, y + pilotPadding, cell,
                                    pilotCardHeight - 2 * pilotPadding, 4, fill);
        centered(d, left + cell * .5F, y + 14, slots[i].keyLabel, keyScale, ink);
        centered(d, left + cell * .5F, y + 35, slots[i].name, nameScale, ink);
    }
}

void pilot_status(DrawList &d, float left, float right, float rowTop, const Game &g) {
    const auto &p = g.player();
    const auto &m = g.match();
    const auto &seat = m.roster[m.local];
    const auto tint = teamBlue;
    const auto name = frame(p.chassis).name;
    const float pilotX = right - d.text_width(name, 1.5F);
    const float end = pilotX - 14.F, y = rowTop - 26.F;
    card_caption(d, pilotX, y + 1, name, 1.5F);
    const auto info = "L   Loadout      " + std::to_string(p.points) + " pts";
    constexpr float textSize = 1.32F;
    if (m.pilot_only()) {
        const float chipW = d.text_width(info, textSize) + 18.F;
        birch::ui::hud_rounded_fill(d, end - chipW, y, chipW, 18, 4, {.025F, .045F, .06F, .61F});
        card_caption(d, end - chipW + 9.F, y + 3, info, textSize);
        return;
    }
    const auto label = seat.owns()       ? "Titan deployed"
                       : seat.can_call() ? "T   Titan ready   20 / 20"
                                         : "T   Titan   " + std::to_string(seat.meter) + " / 20";
    const float infoX = end - 9 - d.text_width(info, textSize);
    const float track = left + 20 + d.text_width(label, textSize);
    const float width = infoX - 12 - track;
    birch::ui::hud_rounded_fill(d, left, y, end - left, 18, 4, {.025F, .045F, .06F, .61F});
    card_caption(d, left + 9, y + 3, label, textSize);
    card_caption(d, infoX, y + 3, info, textSize);
    if (m.demolition()) {
        // Four five-point actions per life. Keep the existing drop prompt and loadout row.
        constexpr int actions = 4;
        constexpr float gap = 4.F;
        const float cell = (width - (actions - 1) * gap) / float(actions);
        const float earned = float(seat.meter * actions) / float(DominationMatch::cost);
        for (int i = 0; i < actions; ++i) {
            const float x = track + float(i) * (cell + gap);
            d.rect(x, y + 6, cell, 6, {.48F, .60F, .68F, .27F});
            d.rect(x, y + 6, cell * std::clamp(earned - float(i), 0.F, 1.F), 6, tint);
        }
        return;
    }
    d.rect(track, y + 7, width, 4, {.48F, .60F, .68F, .27F});
    d.rect(track, y + 7, width * seat.meter / DominationMatch::cost, 4, tint);
}

void breakers_strip(DrawList &d, float cx, const Game &game) {
    const auto &m = game.match();
    const auto &round = m.bombs;
    const int local = DominationMatch::team(m.local);
    for (int t = 0; t < 2; ++t) {
        const bool attacking =
            round.overtime() ? !round.armed() || round.sites[2].team == t : round.attacker == t;
        const auto icon = attacking ? birch::ui::UiIcon::sword : birch::ui::UiIcon::shield;
        birch::ui::draw_icon(d, icon, cx + (t == local ? -118.F : 118.F) - 11, 30, 22);
    }
    const int seconds = ((round.intermission ? round.intermission : round.remaining) + 59) / 60;
    char time[16];
    std::snprintf(time, sizeof(time), "%d:%02d", seconds / 60, seconds % 60);
    const auto ink = round.intermission ? team_color(m, round.roundWinner)
                     : seconds <= 15    ? teamRed
                                        : paper;
    centered(d, cx, 30, time, 2.2F, ink);
    if (round.armed() && !round.intermission) {
        d.rect(cx - 4.F, 54, 3, 7, ink);
        d.rect(cx + 1.F, 54, 3, 7, ink);
    }
    for (int i = 0; i < int(breakers::sites.size()); ++i) {
        if (!round.active(i))
            continue;
        const auto &site = round.sites[i];
        const float x = cx + (i == 1 ? 71.F : -71.F);
        site_symbol(d, {x, site.fuse ? 30.F : 40.F, 0}, i, site, 12.F);
        if (site.fuse)
            centered(d, x, 46, std::to_string((site.fuse + 59) / 60), 1.72F,
                     team_color(m, site.team));
        if (game.player().chassis == Chassis::pilot && (!site.user || site.user == m.local) &&
            round.can_use(i, local) &&
            lengthSquared(game.player().feet - breakers::sites[i]) <=
                breakers::useRadius * breakers::useRadius &&
            game.player().armor > 0)
            tri(d, {x - 6, 72, 0}, {x + 6, 72, 0}, {x, 79, 0}, siteColors[i]);
        if (site.user == m.local && site.hold) {
            const int duration = site.fuse ? breakers::defuseTicks : breakers::plantTicks;
            d.rect(cx - 100, 81, 200, 6, rubber);
            d.rect(cx - 100, 81, 200.F * float(site.hold) / float(duration), 6, siteColors[i]);
        }
    }
}

void domination_strip(DrawList &d, float w, const Game &g) {
    const auto &m = g.match();
    const auto &p = g.player();
    const int team = DominationMatch::team(m.local);
    const float cx = w * .5F;
    birch::ui::hud_card(d, cx - 234, 12, 468, 59);
    for (int j = 0; j < 2; ++j) {
        const float side = j == team ? -1.F : 1.F;
        const auto tint = team_color(m, j);
        const float x = cx + side * 182;
        if (team == j)
            birch::ui::hud_rounded_fill(d, x - 45, 16, 90, 49, 5, {tint.r, tint.g, tint.b, .17F});
        centered(d, x, 21, std::to_string(m.score[j]), 2.5F, tint);
        d.rect(x - 39, 49, 78, 4, rubber);
        d.rect(x - 39, 49, 78 * std::min(1.F, float(m.score[j]) / m.score_limit()), 4,
               tint);
    }
    if (m.demolition()) {
        breakers_strip(d, cx, g);
        return;
    }
    for (int k = 0; !m.deathmatch && k < DominationMatch::flagCount; ++k) {
        const float x = cx + (k - 2) * 53;
        const auto &flag = m.flags[k];
        if (g.in_capture_ring(p, k)) {
            const auto ally = teamBlue;
            birch::ui::hud_rounded_fill(d, x - 23, 15, 46, 52, 6, blend(inset, ally, .3F));
            tri(d, {x - 6, 72, 0}, {x + 6, 72, 0}, {x, 79, 0}, ally);
        }
        flag_badge(d, {x, 30, 0}, k, m, 14.F);
        const float progress = float(flag.progress) / DominationMatch::full;
        d.rect(x - 20, 49, 40, 4, rubber);
        d.rect(x - 20, 49, 40 * std::abs(progress), 4, team_color(m, progress < 0 ? 1 : 0));
        if (flag.boost >= 0)
            d.rect(x - 20, 45, 40, 2, team_color(m, flag.boost));
        const bool air = flag.airLead >= 0;
        if (air)
            air_symbol(d, {x + (flag.contested ? 17.F : 0.F), 61, 0}, 6.2F,
                       team_color(m, flag.airLead));
        if (flag.contested)
            centered(d, x - (air ? 7.F : 0.F), 55, "CONTEST", .95F, neutral);
    }
    if (m.timed_match()) {
        const float timeLeft =
            std::max(0.F, 1.F - float(m.elapsed) / float(m.match_duration()));
        d.rect(cx - 102, 39, 204, 5, rubber);
        d.rect(cx - 102, 39, 204 * timeLeft, 5, timeLeft > .1F ? paper : teamRed);
    }
}

void team_feedback(DrawList &d, float w, float h, const Game &g, const Prompts &keys) {
    const auto &m = g.match();
    const auto &p = g.player();
    const auto &s = m.roster[m.local];
    const float cx = w * .5F;
    if (m.demolition() && m.bombs.intermission) {
        const int local = DominationMatch::team(m.local);
        const float y = h * .34F;
        birch::ui::hud_card(d, cx - 120, y, 240, 65);
        d.rect(cx - 120, y, 240, 4, team_color(m, m.bombs.roundWinner));
        centered(d, cx - 53, y + 16, std::to_string(m.score[local]), 3.6F, teamBlue);
        centered(d, cx + 53, y + 16, std::to_string(m.score[1 - local]), 3.6F, teamRed);
        d.rect(cx - 7, y + 32, 14, 3, paper);
        return;
    }
    const auto banner = [&](float y, std::string text, Color ink) {
        const float size = d.text_width(text, 1.8F) + 28;
        birch::ui::hud_card(d, cx - size * .5F, y - 6, size, 28);
        centered(d, cx, y, text, 1.8F, ink);
    };
    const auto who = [&](int id) {
        if (id == DominationMatch::pistonKill)
            return std::string("Piston");
        if (id == DominationMatch::harpoonKill)
            return std::string("Harpoon");
        if (id == DominationMatch::hornetKill || id == DominationMatch::locustKill)
            return std::string(id == DominationMatch::hornetKill ? "Hornet" : "Locust");
        return DominationMatch::grunt(id) ? std::string("Grunt")
                                          : m.roster[DominationMatch::owner(id)].name;
    };
    float y = 85;
    for (const auto &kill : m.feed) {
        const int age = g.tick() - kill.tick;
        if (!kill.source || age < 0 || age >= 300)
            continue;
        const float alpha = std::min(1.F, float(300 - age) / 45.F);
        const Color shadow{0, 0, 0, .85F * alpha};
        const Color white{1, 1, 1, alpha};
        float x = w - 16;
        const auto write = [&](std::string_view text, float scale, Color color) {
            color.a = alpha;
            x -= d.text_width(text, scale);
            caption(d, x + 1, y + 1, text, scale, shadow);
            caption(d, x, y, text, scale, color);
            x -= 8;
        };
        const auto player = [&](int id) {
            write(who(id), 1.75F, team_color(m, DominationMatch::team(id)));
        };
        if (kill.destroyed != Chassis::pilot)
            write("[" + std::string(frame(kill.destroyed).name) + "]", 1.42F, paper);
        player(kill.victim);
        if (const auto *icon = feed_icon(g, kill.weapon)) {
            x -= FeedIcon::width;
            for (int offset : {1, 0})
                for (const auto &run : icon->runs)
                    d.rect(x + float(run.x + offset), y + float(run.y + offset) - 2.F,
                           float(run.length), 1.F, offset ? shadow : white);
            x -= 8;
        } else {
            const auto name = weapon_name(kill.weapon);
            write(name.empty() ? ">" : name, 1.42F, white);
        }
        player(kill.source);
        y += 26;
    }
    if (!s.ready)
        banner(h * .5F, "L    Choose your loadout to enter", paper);
    else if (p.armor <= 0) {
        if (const auto *a = g.assault_state()) {
            const int death = a->brains[m.local].death;
            const float delay = float(a->respawn_delay(DominationMatch::team(m.local)));
            const float respawn = death ? std::clamp((g.tick() - death) / delay, 0.F, 1.F) : 0.F;
            d.rect(cx - 100, h * .68F, 200, 5, rubber);
            d.rect(cx - 100, h * .68F, 200 * respawn, 5, teamBlue);
        } else
            banner(h * .5F,
                   "Pilot lost     /     Respawn in " + decimal_tenth(s.respawn) +
                       "     /     L   Loadout",
                   teamRed);
    } else if (p.critical) {
        banner(h * .5F - 68, "X     EJECT     /     " + decimal_tenth(p.critical), teamRed);
        const auto &spec = frame(p.chassis);
        const float hp = p.armor / ((spec.armor - spec.shield) * .2F);
        d.rect(cx - 130, h * .5F - 42, 260, 10, rubber);
        d.rect(cx - 130, h * .5F - 42, 260 * std::clamp(hp, 0.F, 1.F), 10, teamRed);
    } else if (keys.preview >= 0 && !is_aircraft(Chassis(keys.preview))) {
        const bool clear = g.drop_site(Chassis(keys.preview), p).has_value();
        banner(h * .5F + 68,
               clear ? "Fire   Confirm drop      Aim   Cancel"
                     : "Landing blocked      Aim   Cancel",
               clear ? teamBlue : teamRed);
    } else if (s.rejected)
        banner(h * .5F + 68, "Deployment unavailable", teamRed);
    else if (s.drop)
        banner(h * .5F + 68, "Titan inbound    /    " + decimal_tenth(s.drop), teamBlue);
    else if (s.board) {
        banner(h * .5F + 68, p.chassis == Chassis::pilot ? "Boarding" : "Disembarking", paper);
        d.rect(cx - 55, h * .5F + 93, 110.F * s.board / 48.F, 4, teamBlue);
    } else if (s.owns() && p.chassis == Chassis::pilot) {
        const auto parked = g.allies().find(m.local + DominationMatch::seats);
        if (parked != g.allies().end() && lengthSquared(parked->second.feet - p.feet) < 36)
            banner(h * .5F + 68, "Hold F    Board Titan", teamBlue);
    }
}

void team_scoreboard(DrawList &d, float w, float h, const Game &g) {
    const auto &m = g.match();
    const int team = DominationMatch::team(m.local);
    const float cx = w * .5F;
    birch::ui::hud_card(d, cx - 392, h * .5F - 202, 784, 404);
    centered(d, cx, h * .5F - 184,
             g.assault_state()     ? "OLYMPUS ASSAULT"
             : m.demolition()      ? "DEMOLITION"
             : m.mini_deathmatch() ? "DEATH MATCH MINI"
             : m.deathmatch        ? "TEAM DEATHMATCH"
                                   : "DOMINATION",
             2.55F, paper);
    for (int t = 0; t < 2; ++t) {
        const float x = cx - 365 + (t == team ? 0 : 380);
        caption(d, x, h * .5F - 148, t == team ? "ALLIES" : "ENEMIES", 1.75F, team_color(m, t));
        caption(d, x + 195, h * .5F - 148,
                m.deathmatch ? "K          D" : "K          D          CAP", 1.45F, muted);
        const int rows = g.pilot_capacity() / 2;
        const float rowHeight = std::min(24.F, 288.F / rows);
        for (int row = 0; row < rows; ++row) {
            const int id = row * 2 + t + 1;
            const auto &a = m.roster[id];
            const float line = h * .5F - 120 + row * rowHeight;
            if (id == m.local)
                d.rect(x - 6, line - 3, 337, rowHeight - 2, {.36F, .55F, .72F, .33F});
            caption(d, x, line, a.name, 1.55F, paper);
            centered(d, x + 201, line, std::to_string(a.kills), 1.55F, paper);
            centered(d, x + 254, line, std::to_string(a.deaths), 1.55F, paper);
            if (!m.deathmatch)
                centered(d, x + 308, line, std::to_string(a.captures), 1.55F, paper);
        }
    }
    if (!g.assault_state())
        centered(d, cx, h * .5F + 170,
                 std::string(DominationMatch::map_name(m.map)) + "    /    First to " +
                     std::to_string(m.score_limit()),
                 1.6F, muted);
}
