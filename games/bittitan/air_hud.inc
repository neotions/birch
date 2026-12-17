// Flight and tracking indicators use logical HUD coordinates. Project the same
// view used for drawing so changing zoom or aspect cannot move a world cue.
void brackets(DrawList &d, float x, float y, float r, Color color) {
    const float edge = r * .46F;
    for (float sx : {-1.F, 1.F})
        for (float sy : {-1.F, 1.F}) {
            d.rect(x + sx * r - (sx > 0 ? edge : 0), y + sy * r - 1, edge, 2, color);
            d.rect(x + sx * r - 1, y + sy * r - (sy > 0 ? edge : 0), 2, edge, color);
        }
}

// Fade inwards from the canopy edges. Keep the flight path, optics and all
// instruments unobscured, including while looking through the side camera.
void flight_damage_overlay(DrawList &d, float w, float h, const Player &p, int tick) {
    const bool critical = p.hull_fraction() <= .25F;
    if (!p.damageFlash && !critical)
        return;
    const float hit = float(p.damageFlash) / Player::airHitDuration;
    const float pulse = critical ? .18F + .06F * std::sin(tick * .12F) : 0.F;
    auto edge = p.damageFlash && p.shields.charge > 0.F ? shieldInk : Color{1.F, .13F, .04F, 1};
    edge.a = std::max(pulse, hit * .73F);
    Color clear = edge;
    clear.a = 0;
    const float depth = h * (.10F + .09F * hit);
    const std::array<Vec3, 4> outer{{{}, {w, 0, 0}, {w, h, 0}, {0, h, 0}}};
    const std::array<Vec3, 4> inner{{{depth, depth, 0},
                                     {w - depth, depth, 0},
                                     {w - depth, h - depth, 0},
                                     {depth, h - depth, 0}}};
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        const DrawVertex a{outer[i], {0, 0, 1}, edge}, b{outer[j], {0, 0, 1}, edge};
        const DrawVertex c{inner[j], {0, 0, 1}, clear}, e{inner[i], {0, 0, 1}, clear};
        d.vertices.insert(d.vertices.end(), {a, b, c, a, c, e});
    }
}

void air_cues(DrawList &d, float w, float h, const Game &game, const Prompts &keys,
              const birch::CameraView &view) {
    const auto &p = game.player();
    const float cx = w * .5F, cy = h * .5F;
    auto project = [&](Vec3 world) { return birch::ui::project_world_anchor(view, {w, h}, world); };
    const auto caption_box = [&](float x, float y, std::string_view message, Color c) {
        auto width = d.text_width(message, 1.65F) + 22;
        x = std::clamp(x, width * .5F, w - width * .5F);
        birch::ui::hud_card(d, x - width * .5F, y, width, 24);
        centered(d, x, y + 4, message, 1.65F, c);
    };
    if (p.warning && p.warningTicks) {
        const auto direction = normalized(p.warningPoint - p.feet);
        const auto forward = normalized(view.target - view.eye);
        const auto right = normalized(cross(Vec3{0, 1, 0}, forward));
        const float side = dot(direction, right);
        const char *bearing = std::abs(side) > .63F         ? (side > 0 ? "RIGHT" : "LEFT")
                              : dot(direction, forward) < 0 ? "AFT"
                                                            : "AHEAD";
        caption_box(cx, 75,
                    std::string(p.warning == 2 ? "INCOMING    /    " : "TRACKED    /    ") +
                        bearing,
                    p.warning == 2 ? signal[2] : signal[5]);
    }
    if (p.markedTicks)
        caption_box(cx, 103, "LOCUST MARK    " + decimal_tenth(p.markedTicks), signal[5]);
    if (p.lockTicks) {
        if (auto at = project(p.lockPoint)) {
            float ratio = float(p.lockTicks) / Player::lockTime;
            auto color = ratio >= 1.F ? signal[2] : signal[5];
            brackets(d, at->x, at->y, 36 - 16 * ratio, color);
            d.rect(at->x - 22, at->y + 40, 44, 4, iron);
            d.rect(at->x - 22, at->y + 40, 44 * ratio, 4, color);
            if (ratio >= 1.F)
                caption_box(at->x, at->y + 46, "LOCK", color);
        }
    } else if (game.basin() && p.chassis == Chassis::pilot && p.selected == 6)
        caption_box(cx, cy + 61, keys.aim + "   Acquire aircraft", signal[5]);

    if (p.chassis == Chassis::lynx) {
        if (p.cloakTicks)
            caption_box(cx, cy + 83, "CLOAK    " + decimal_tenth(p.cloakTicks), signal[6]);
        if (p.overcharged)
            caption_box(cx, cy + 110, "OVERCHARGED", signal[6]);
        if (p.focus.phase() > .65F) {
            for (int k = -4; k <= 4; ++k)
                if (k) {
                    d.rect(cx + k * 17 - 1, cy - 4, 2, 8, signal[6]);
                    d.rect(cx - 4, cy + k * 17 - 1, 8, 2, signal[6]);
                }
        }
    }
    if (is_aircraft(p.chassis)) {
        constexpr Color red{1.F, .34F, .21F, 1};
        if (p.collisionWarning) {
            caption_box(cx, cy - 147.F, "COLLISION AHEAD", red);
            const auto margin = d.text_width("COLLISION AHEAD", 1.65F) * .5F + 15.F;
            for (float side : {-1.F, 1.F}) {
                const float x = cx + margin * side;
                tri(d, {x, cy - 135.F, 0}, {x + side * 10, cy - 143.F, 0},
                    {x + side * 10, cy - 127.F, 0}, red);
            }
        }
        if (p.damageFlash && !p.breakFlash) {
            const bool shield = p.shields.charge > 0.F;
            const auto label = shield ? "SHIELD HIT    -" : "HULL HIT    -";
            caption_box(cx, cy - 100.F, label + std::to_string(p.lastDamage),
                        shield ? shieldInk : red);
        } else if (!p.breakFlash && p.hull_fraction() <= .25F) {
            caption_box(cx, cy - 100.F,
                        "HULL CRITICAL    " +
                            std::to_string(int(std::ceil(100.F * p.hull_fraction()))) + "%",
                        red);
        }
    }
    if (!game.basin())
        return;
    const auto &relay = game.relay();
    if (lengthSquared(p.feet - AirRelay::location) < 55 * 55) {
        auto text = relay.active() ? "Protected crossing    " + decimal_tenth(relay.active_ticks())
                    : relay.remaining ? "Relay    " + decimal_tenth(relay.remaining)
                                      : "Cross the lit plate for cover";
        caption_box(cx, h - 176, text, relay.remaining && !relay.active() ? muted : signal[0]);
    }
    if (!is_aircraft(p.chassis))
        return;
    caption_box(97.F, 260, "ALT    " + std::to_string(std::lround(p.flight.position.y)) + " m",
                signal[3]);
    float aimX = cx, aimY = cy;
    bool visible = true;
    if (!p.orbit) {
        const auto nose = birch::flight_frame(p.flight).forward;
        if (auto at = project(game.muzzle() + nose * 150.F)) {
            aimX = at->x;
            aimY = at->y;
            brackets(d, aimX, aimY, 13, signal[3]);
            d.rect(aimX - 1.5F, aimY - 1.5F, 3, 3, paper);
        } else {
            const auto forward = normalized(view.target - view.eye);
            const auto right = normalized(cross(Vec3{0, 1, 0}, forward));
            auto y = -dot(nose, cross(forward, right)), x = dot(nose, right);
            visible = false;
            float mag = std::max(.01F, std::hypot(x, y));
            caption_box(cx + x * w * .39F / mag, cy + y * h * .29F / mag, "NOSE", signal[3]);
        }
        if (p.chassis == Chassis::aircraft)
            return;
    }
    Vec3 route = p.orbit ? p.orbitCenter : flight::district(p.flight.position);
    const char *district = route.x < 0 ? "Pier Park" : "Union Stadium";
    auto mode = p.thermalTicks ? "WHITE HOT" : p.nightVision ? "NIGHT" : "OPTICAL";
    caption_box(cx, 42, std::string(mode) + "    /    " + district, signal[5]);
    if (p.orbitBlocked)
        caption_box(cx, cy + 90, "Orbit blocked    /    Check altitude and route", signal[2]);
    else if (!p.orbit)
        caption_box(cx, h - 140, keys.slots[2] + "   Orbit above 90 m", muted);
    else {
        const char *tracking = p.tracking == 1 ? "POINT HOLD" : p.tracking == 2 ? "TRACK" : "FREE";
        caption_box(cx, h - 140,
                    std::string(p.orbitSide > 0 ? "RIGHT" : "LEFT") + "    /    " + tracking +
                        "    /    " + keys.track + (p.tracking ? "  Clear    " : "  Pin    ") +
                        keys.cycleTarget + "  Next",
                    signal[0]);
        float angle = flight::wrap(p.yaw - p.flight.heading - p.orbitSide * flight::halfPi);
        d.rect(cx - 80, h - 153, 160, 2, muted);
        d.rect(cx - 2 - 70 * angle, h - 156, 4, 8, std::abs(angle) > 1.1F ? signal[2] : signal[0]);
        if (p.tracking)
            caption_box(cx, cy + 58,
                        std::to_string(std::lround(length(p.lockPoint - view.eye))) + " m", paper);
        for (int i = 0; i < p.targetCount; ++i) {
            if (auto pt = project(p.targets[i])) {
                brackets(d, pt->x, pt->y, 17, signal[5]);
                caption_box(pt->x + 23, pt->y - 22, std::to_string(i + 1), signal[5]);
            }
        }
    }
    if (p.shieldTicks)
        caption_box(cx, cy + 119, "SKYSHIELD    " + decimal_tenth(p.shieldTicks), signal[3]);
    if (p.thermalTicks && (p.thermalTicks > 594 || p.thermalTicks < 6))
        d.rect(0, 0, w, h, {.93F, .98F, 1, .09F});
    if (p.nightVision && !p.thermalTicks)
        for (float y = float(game.tick() % 4); y < h; y += 4.F)
            d.rect(0, y, w, 1, {.05F, .15F, .07F, .11F});
    if (!visible)
        return;
    if (p.selected == 0 && p.spin)
        brackets(d, aimX, aimY, 42.F - p.spin * 1.5F, signal[5]);
    if (p.selected == 1)
        brackets(d, aimX, aimY, 24, signal[5]);
    if (p.selected == 2) {
        const int age = Player::colossusCycle - p.colossusCooldown;
        const float recoil = std::max(0.F, 1.F - age / 12.F);
        const float r = 36.F + 19.F * recoil * recoil;
        for (int i = 0; i < 28; ++i) {
            const float angle = i * std::numbers::pi_v<float> / 14.F;
            d.rect(aimX + std::cos(angle) * r - 1.5F, aimY + std::sin(angle) * r - 1.5F, 3, 3,
                   p.colossusCooldown ? signal[5] : signal[3]);
        }
    }
}

void gunship_panel(DrawList &d, const Player &p, const Prompts &keys, float ammoTop, float x,
                   float top) {
    const float left = 14;
    birch::ui::hud_card(d, left, top - 76, 197, 73);
    const int active = p.thermalTicks;
    const auto status = active              ? decimal_tenth(active)
                        : p.thermalCooldown ? decimal_tenth(p.thermalCooldown)
                                            : "Ready";
    birch::ui::draw_value_bar(d, left + 11, top - 71, 175, keys.thermal + "   Thermal", status,
                              active ? float(active) : 1500.F - p.thermalCooldown,
                              active ? 600.F : 1500.F, active ? signal[0] : paper);
    caption(d, left + 11, top - 33, keys.slots[0] + "   Flares", 1.61F);
    for (int slot = 0; slot < 2; ++slot) {
        const float progress =
            std::clamp(2.F - float(p.flareDebt) / Player::flareRecharge - slot, 0.F, 1.F);
        const float at = left + 148 + slot * 25.F;
        for (int step = 0; step < 16; ++step) {
            const auto a = step * std::numbers::pi_v<float> / 8.F;
            d.rect(at + 8 * std::sin(a), top - 27 - 8 * std::cos(a), 2, 2,
                   step < progress * 16 ? signal[5] : iron);
        }
    }
    top = ammoTop;
    const auto selected = p.selected;
    caption(d, x + 11, top + 7, gunship_gun(selected).name, 1.85F);
    caption(d, x + 139, top + 8, keys.aim + "  " + std::to_string(2 + 2 * selected) + "x", 1.62F,
            muted);
    if (selected == 0)
        birch::ui::draw_value_bar(d, x + 11, top + 29, 192, p.cooldown[0] > 6 ? "Cooling" : "Heat",
                                  std::to_string(100 * p.heat / 240) + "%", float(p.heat), 240.F,
                                  signal[2]);
    else if (selected == 1)
        birch::ui::draw_value_bar(d, x + 11, top + 29, 192, p.hammerReload ? "Reload" : "Magazine",
                                  p.hammerReload ? decimal_tenth(p.hammerReload)
                                                 : std::to_string(p.hammerAmmo) + "/12",
                                  p.hammerReload ? 120.F - p.hammerReload : float(p.hammerAmmo),
                                  p.hammerReload ? 120.F : 12.F, signal[5]);
    else
        birch::ui::draw_value_bar(d, x + 11, top + 29, 192, "Reload",
                                  p.colossusCooldown ? decimal_tenth(p.colossusCooldown) : "Ready",
                                  float(Player::colossusCycle - p.colossusCooldown),
                                  float(Player::colossusCycle), signal[3]);
}
