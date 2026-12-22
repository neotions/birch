// The deployment resource and Core use different meters, including in Domination.
void core_meter(DrawList &d, birch::ui::Viewport viewport, const birch::ui::ActionBar &bar,
                const Player &p, int tick) {
    const auto at = birch::ui::AbilityBadge::beside_action_bar(viewport, bar);
    if (!at)
        return;
    const Vec3 hub = *at + Vec3{23, 26, 0};
    const bool ready = p.core_ready(), running = p.escalated || p.coreTicks > 0;
    const float fill = p.escalated ? 1.F
                       : running   ? p.coreTicks / 900.F
                                   : float(p.coreCharge) / Player::coreCapacity;
    const Color power = running ? signal[5]
                        : ready ? blend(signal[0], paper, .5F + .5F * std::sin(tick * .13F))
                                : shieldInk;
    birch::ui::hud_card(d, hub.x - 23, hub.y - 23, 46, 46);
    if (ready || running)
        soft_disc(d, hub, {27, 0, 0}, {0, 27, 0}, {power.r, power.g, power.b, .44F});
    for (int i = 0; i < 32; ++i) {
        const auto axis = [](float n) {
            const float a = n * std::numbers::pi_v<float> / 16;
            return Vec3{std::sin(a), -std::cos(a), 0};
        };
        const auto a = axis(float(i)), b = axis(i + .87F);
        const auto tint = blend(iron, power, std::clamp(fill * 32 - i, 0.F, 1.F));
        tri(d, hub + a * 15, hub + b * 15, hub + a * 19, tint);
        tri(d, hub + a * 19, hub + b * 15, hub + b * 19, tint);
    }
    const auto tint = ready || running ? power : muted;
    const Vec3 x{7, 0, 0}, y{0, 10, 0};
    tri(d, hub + y, hub - x, hub + x, tint);
    tri(d, hub - y, hub - x, hub + x, shade(tint, .62F));
}

// Keep the footprint visible through buildings on the radar and overhead map.
// A shrinking ring counts down to the first impact, green shows active fallout.
void strike_footprint(DrawList &d, Vec3 center, float scale, FieldKind kind, int age) {
    const bool blast = kind == FieldKind::fallout;
    const int warning = blast ? 480 : 180;
    const float radius = scale * (blast ? 50 : 30);
    Color color = blast && age >= warning ? Color{.81F, 1, .12F, .89F} : Color{1, .27F, .06F, .84F};
    lens_band(d, center, std::max(0.F, radius - 1.5F), radius, color, color);
    if (age < warning) {
        color.a = .65F;
        const auto t = radius * (1 - float(age) / warning);
        lens_band(d, center, std::max(0.F, t - 1.F), t, color, color);
    }
}

// Only the simulation accepts a point. The view uses the same arena query
// to distinguish valid ground and roofs from a gap in the map.
void strike_view(const Game &g, birch::CameraView &view, DrawList &ui, int width, int height,
                 float progress) {
    const auto &p = g.player();
    const auto [x0, x1, z0, z1] = g.strike_bounds();
    const auto point = g.strike_site(p.strikePoint.x, p.strikePoint.z);
    const float w = float(width), h = float(height);
    const float scale = std::min(w / 1080.F, h / 640.F);
    const float half = std::max((x1 - x0) * h / w, z1 - z0) * .56F;
    const Vec3 middle{(x0 + x1) * .5F, 0, (z0 + z1) * .5F};
    // Reuse the resident terrain layer with a long lens, keeping tall rooftops
    // close to the street footprint. A small northward tilt fixes camera handedness.
    const float ease = progress * progress * (3 - 2 * progress);
    const auto focus = lerp(p.feet, middle, ease);
    const float altitude = std::max(900.F, half * 15.F);
    view.eye = focus + Vec3{0, altitude, .25F};
    view.target = focus;
    view.fov_deg = std::atan(half * std::lerp(.23F, 1.F, ease) / altitude) *
                   (360.F / std::numbers::pi_v<float>);
    view.roll = view.haze_scale = 0.F;
    view.far_distance = altitude * 1.3F;
    view.atmosphere = birch::sample_atmosphere(15.F, 1.F, {.87F, .93F, .99F});
    view.graphics.shadows = 0.F;
    view.graphics.distanceBlur = 0.F;
    view.graphics.outlines = 0.F;
    ui.rect(0, 0, w, h, {.01F, .06F, .10F, .30F});
    const auto project = [&](Vec3 v) { return birch::ui::project_world_anchor(view, {w, h}, v); };
    const float focal = h * .5F / std::tan(view.fov_deg * .00872664626F);
    const auto ring = [&](Vec3 center, float radius, Color color) {
        const float widthPx = 2.F * scale;
        lens_band(ui, center, std::max(0.F, radius - widthPx), radius, color, color);
    };
    for (const auto &field : g.effects())
        if (field.kind == FieldKind::fallout || field.kind == FieldKind::barrage)
            if (const auto at = project(field.point))
                strike_footprint(ui, {at->x, at->y, 0}, focal / at->z, field.kind,
                                 g.tick() - field.start);
    if (g.domination() && !g.match().deathmatch)
        for (int i = 0; i < DominationMatch::flagCount; ++i)
            if (const auto flag = project(g.match().flag_pos(i)))
                flag_badge(ui, {flag->x, flag->y, 0}, i, g.match().flags[i], 13.F * scale);
    if (const auto here = project(p.feet)) {
        const Vec3 center{here->x, here->y, 0};
        const Vec3 dir{-std::sin(p.yaw), -std::cos(p.yaw), 0};
        const Vec3 side{dir.y, -dir.x, 0};
        tri(ui, center + dir * (10 * scale), center + (side - dir) * (5 * scale),
            center - (side + dir) * (5 * scale), signal[0]);
    }
    const auto site = point.value_or(Vec3{p.strikePoint.x, 0, p.strikePoint.z});
    if (const auto projected = project(site)) {
        const Vec3 center{projected->x, projected->y, 0};
        const float radius = (p.chassis == Chassis::heavy ? 50.F : 30.F) * focal / projected->z;
        const auto tint = point ? signal[5] : teamRed;
        soft_disc(ui, center, {radius, 0, 0}, {0, radius, 0}, {tint.r, tint.g, tint.b, .42F});
        ring(center, radius, tint);
        brackets(ui, center.x, center.y, radius + 4 * scale, tint);
        ui.rect(center.x - 5 * scale, center.y - scale, 10 * scale, 2 * scale, paper);
        ui.rect(center.x - scale, center.y - 5 * scale, 2 * scale, 10 * scale, paper);
    }
    if (p.critical) {
        ui.rect(.3F * w, .92F * h, .4F * w, 8 * scale, rubber);
        ui.rect(.3F * w, .92F * h, .4F * w * p.critical / 180.F, 8 * scale, teamRed);
    }
    damage_arcs(ui, w, h, p, g.tick(), view);
}
