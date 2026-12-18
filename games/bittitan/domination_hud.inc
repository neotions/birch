constexpr Color teamBlue{.22F, .76F, 1}, teamRed{1, .32F, .2F}, neutral{.91F, .90F, .78F};
Color team_color(int team) {
    return team < 0 ? neutral : team == 0 ? teamBlue : teamRed;
}
// Follow the rider's vault to the hatch. This affects presentation only.
// Hit tests and ownership stay with the pilot until the host transfers control.
bool boarding_pose(const Game &g, const Player &pilot, Player &rider,
                   birch::CameraView *camera = nullptr) {
    if (!g.domination() || pilot.chassis != Chassis::pilot || pilot.armor <= 0 || pilot.actor < 1 ||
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
    const Vec3 right{dir.z, 0, -dir.x};
    rider = pilot;
    rider.feet = lerp(pilot.feet, cabin + dir * (spec.radius * .65F), ease) +
                 Vec3{0, 5.F * t * (1.F - t), 0};
    rider.traversal.stance = ease;
    rider.yaw = walker.hullYaw;
    rider.jetTicks = t < .7F ? 4 : 0;
    if (camera) {
        const auto pivot = rider.feet + Vec3{0, 1, 0};
        const auto chase =
            pivot - dir * (3.F + 5.F * ease) + right * (2.F + 1.5F * ease) + Vec3{0, 1 + ease, 0};
        camera->eye = g.mission().physics().camera_sweep(pivot, chase, .28F);
        camera->target = lerp(pivot, cabin, .5F);
        camera->fov_deg = 72.F;
        camera->roll = 0;
    }
    return true;
}

void objective_ring(DrawList &scene, Vec3 at, float radius, Color c) {
    for (int i = 0; i < 48; ++i) {
        const float a = float(i) * std::numbers::pi_v<float> / 24;
        const auto point = [&](float angle) {
            return at + Vec3{std::cos(angle) * radius, .14F, std::sin(angle) * radius};
        };
        strut(scene, point(a), point(a + .115F), .23F, .09F, c, true);
    }
}
void domination_world(DrawList &scene, const Game &g, const Prompts &keys) {
    const auto &m = g.match();
    for (int k = 0; k < DominationMatch::flagCount; ++k) {
        const auto tint = team_color(m.flags[k].owner);
        const auto center = DominationMatch::flag(k);
        objective_ring(scene, center, 12, tint);
        for (float side : {-1.F, 1.F}) {
            const auto base = center + Vec3{0, 0, side * 11.8F};
            brick(scene, base + Vec3{0, 2, 0}, {.26F, 4, .26F}, iron);
            brick(scene, base + Vec3{0, 4.65F, 0}, {.33F, 1.4F, .33F}, tint, true);
            brick(scene, base + Vec3{.75F, 4.8F, 0}, {1.5F, .84F, .13F}, tint, true);
        }
    }
    if (keys.preview >= 0 && !is_aircraft(Chassis(keys.preview)))
        if (const auto at = g.drop_site(Chassis(keys.preview), g.player()))
            objective_ring(scene, *at, frame(Chassis(keys.preview)).radius + 1.F,
                           team_color(DominationMatch::team(m.local)));
    for (int id = 1; id <= DominationMatch::seats; ++id) {
        const auto &s = m.roster[id];
        if (!s.drop)
            continue;
        const float t = float(s.drop) / 150.F;
        const float height = 240.F * t * (1.28F - .28F * t);
        const auto tint = team_color(DominationMatch::team(id));
        objective_ring(scene, s.landing, 4, tint);
        const auto at = s.landing + Vec3{0, height, 0};
        mech(scene, s.vehicle, at, DominationMatch::team(id) ? -1.57F : 1.57F, {}, 0, 0, .7F);
        for (float side : {-1.F, 1.F})
            strut(scene, at + Vec3{side, 3, 0}, at + Vec3{side, 11, 0}, .32F, .32F, tint, true);
    }
}
void domination_hud(DrawList &d, float w, float h, const Game &g, const Prompts &keys) {
    const auto &m = g.match();
    const auto &p = g.player();
    const auto &s = m.roster[m.local];
    const int team = DominationMatch::team(m.local);
    const float cx = w * .5F;
    const auto banner = [&](float y, std::string text, Color ink) {
        const float size = d.text_width(text, 1.8F) + 28;
        birch::ui::hud_card(d, cx - size * .5F, y - 6, size, 28);
        centered(d, cx, y, text, 1.8F, ink);
    };
    birch::ui::hud_card(d, cx - 234, 12, 468, 59);
    for (int j = 0; j < 2; ++j) {
        const float side = j ? 1.F : -1.F;
        const auto tint = team_color(j);
        const float x = cx + side * 182;
        centered(d, x, 21, std::to_string(m.score[j]), 2.5F, tint);
        d.rect(x - 39, 49, 78, 4, rubber);
        d.rect(x - 39, 49, 78 * std::min(1.F, float(m.score[j]) / DominationMatch::target), 4,
               tint);
        if (team == j)
            centered(d, x, 55, "YOUR TEAM", .95F, tint);
    }
    for (int k = 0; k < DominationMatch::flagCount; ++k) {
        const float x = cx + (k - 2) * 53;
        const auto &flag = m.flags[k];
        const auto tint = team_color(flag.owner);
        const auto label = std::string(1, char('A' + k));
        centered(d, x, 22, label, 2.05F, tint);
        const float progress = float(flag.progress) / DominationMatch::full;
        d.rect(x - 20, 49, 40, 4, rubber);
        d.rect(x - 20, 49, 40 * std::abs(progress), 4, progress >= 0 ? teamBlue : teamRed);
        if (flag.contested)
            centered(d, x, 55, "CONTEST", .95F, neutral);
    }
    const auto who = [&](int id) {
        return DominationMatch::grunt(id) ? std::string("Grunt")
                                          : m.roster[DominationMatch::owner(id)].name;
    };
    float y = 85;
    for (const auto &kill : m.feed)
        if (kill.source && g.tick() - kill.tick < 225) {
            const auto gun = weapon_name(kill.weapon);
            const auto text = gun.empty() ? who(kill.source) + "  >  " + who(kill.victim)
                                          : who(kill.source) + "  [" + std::string(gun) + "]  " +
                                                who(kill.victim);
            const float width = d.text_width(text, 1.42F);
            birch::ui::hud_card(d, w - 31 - width, y - 4, width + 16, 20);
            caption(d, w - 23 - width, y, text, 1.42F,
                    team_color(DominationMatch::team(kill.source)));
            y += 22;
        }
    if (!s.ready)
        banner(h * .5F, "L    Choose your loadout to enter", paper);
    else if (p.armor <= 0)
        banner(h * .5F,
               "Pilot lost     /     Respawn in " + decimal_tenth(s.respawn) +
                   "     /     L   Loadout",
               teamRed);
    else if (p.critical) {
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
        banner(h * .5F + 68, "Titan inbound    /    " + decimal_tenth(s.drop), team_color(team));
    else if (s.board) {
        banner(h * .5F + 68, p.chassis == Chassis::pilot ? "Boarding" : "Disembarking", paper);
        d.rect(cx - 55, h * .5F + 93, 110.F * s.board / 48.F, 4, teamBlue);
    } else if (s.owns() && p.chassis == Chassis::pilot) {
        const auto parked = g.allies().find(m.local + DominationMatch::seats);
        if (parked != g.allies().end() && lengthSquared(parked->second.feet - p.feet) < 36)
            banner(h * .5F + 68, "Hold F    Board Titan", teamBlue);
    }
    if (!keys.scoreboard && !m.intermission)
        return;
    birch::ui::hud_card(d, cx - 392, h * .5F - 202, 784, 404);
    const auto title = m.intermission ? (m.winner == team ? "VICTORY" : "DEFEAT") : "DOMINATION";
    centered(d, cx, h * .5F - 184, title, 2.55F, m.intermission ? team_color(m.winner) : paper);
    for (int t = 0; t < 2; ++t) {
        const float x = cx - 365 + 380 * t;
        caption(d, x, h * .5F - 148, t ? "RED" : "BLUE", 1.75F, team_color(t));
        caption(d, x + 195, h * .5F - 148, "K          D          CAP", 1.45F, muted);
        for (int row = 0; row < DominationMatch::seats / 2; ++row) {
            const int id = row * 2 + t + 1;
            const auto &a = m.roster[id];
            const float line = h * .5F - 120 + row * 28;
            if (id == m.local)
                d.rect(x - 6, line - 3, 337, 22, {.36F, .55F, .72F, .33F});
            caption(d, x, line, a.name, 1.55F, paper);
            centered(d, x + 201, line, std::to_string(a.kills), 1.55F, paper);
            centered(d, x + 254, line, std::to_string(a.deaths), 1.55F, paper);
            centered(d, x + 308, line, std::to_string(a.captures), 1.55F, paper);
        }
    }
    centered(d, cx, h * .5F + 170,
             m.intermission ? "Next round in " + decimal_tenth(m.intermission)
                            : "Downtown    /    First to 300",
             1.6F, muted);
}
