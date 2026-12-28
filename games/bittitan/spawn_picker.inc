namespace {
constexpr int spawnRows = Match::flagCount + 1;
constexpr int spawn_location(int row) {
    return row ? row - 1 : Match::home;
}

// Render and hit-test with the same projection. Reserve the left part of the
// drawable for the existing map picker, keeping Home and all five flags in view.
struct SpawnMap {
    MapPickerLayout list;
    float width, height, altitude, half, radius;
    Vec3 center{};
    birch::CameraView view{};
    std::array<Vec3, spawnRows> points{};

    SpawnMap(const birch::Renderer &r, const Game &game)
        : list(r, spawnRows + 1), width(float(r.width())), height(float(r.height())),
          radius(std::max(13.F, 21.F * list.s)) {
        const auto &m = game.match();
        const auto home = game.home_pad(m.local);
        const auto [x0, x1, z0, z1] = game.strike_bounds();
        const float extentX = std::max(x1 - x0, 2.F * std::abs(home.x));
        const float right = std::max(1.F, width - list.split);
        half = .56F * std::max(extentX * height / right, z1 - z0);
        altitude = std::max(1000.F, half * 14.F);
        center = {(x0 + x1) * .5F - half * list.split / height, 0, (z0 + z1) * .5F};
        if (game.mission().olympus())
            center.y = olympus::wireDatum;
        view.eye = center - Vec3{0, -altitude, .25F};
        view.target = center;
        view.far_distance = altitude * 1.35F;
        view.fov_deg = std::atan(half / altitude) * 114.59156F;
        for (int row = 0; row < spawnRows; ++row)
            points[row] = birch::ui::project_world_anchor(view, {width, height},
                                                          row ? m.flag_pos(row - 1) : home)
                              .value_or(Vec3{-100, -100, 0});
    }

    int hit(Vec3 pixel) const {
        if (pixel.x < list.split)
            return list.hit(pixel.x, pixel.y);
        int closest = -1;
        float distance = radius + 4;
        for (int row = 0; row < spawnRows; ++row) {
            const float d = std::hypot(pixel.x - points[row].x, pixel.y - points[row].y);
            if (d < distance) {
                closest = row;
                distance = d;
            }
        }
        return closest;
    }
};

float ease_spawn(float t) {
    t = std::clamp(t, 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}

void descend_to_pilot(const Game &game, const SpawnMap &map, birch::CameraView &view, DrawList &ui,
                      float t) {
    const auto &m = game.match();
    const auto feet = m.roster[m.local].spawn.feet;
    const auto eye = feet + Vec3{0, frame(Chassis::pilot).height * .84F, 0};
    const float heading = game.pilot_heading(m.local, feet);
    const float zoom = ease_spawn(t / .54F);
    const float drop = ease_spawn((t - .54F) / .46F);
    // The long lens zooms toward a point above the spawn, then tilts forward
    // as the eye descends. Use the same handedness and FOV as the pilot.
    const float altitude = map.altitude * std::pow(68.F / map.altitude, zoom);
    const auto focus = map.center + (eye - map.center) * zoom;
    const float half = map.half * std::pow(31.F / map.half, zoom);
    const float angle = std::lerp(3.14159265F, heading < 0 ? heading + 6.2831853F : heading,
                                  ease_spawn((t - .32F) / .52F));
    const float pitch = -1.57075F * (1.F - ease_spawn((t - .62F) / .38F));
    const Vec3 forward{std::sin(angle) * std::cos(pitch), std::sin(pitch),
                       -std::cos(angle) * std::cos(pitch)};
    view.eye = focus + Vec3{0, altitude * (1.F - drop), 0};
    view.fov_deg = std::lerp(std::atan(half / altitude) * 114.59156F, game.viewFov, drop);
    view.far_distance = std::max(game.drawDistance, altitude * 1.4F);
    view.haze_scale = game.haze * drop;
    // A shot from above cannot enter a covered objective without crossing a
    // roof. Fade at the handoff and finish below it using a swept camera.
    const auto &world = game.mission().physics();
    const auto roof = world.sweep_sphere(eye, eye + Vec3{0, 350, 0}, .22F);
    if (roof) {
        const float fade = ease_spawn((t - .38F) / .14F) - ease_spawn((t - .56F) / .16F);
        if (fade > 0)
            ui.rect(0, 0, map.width, map.height, {.025F, .04F, .055F, fade});
        if (t >= .52F)
            view.eye = world.camera_sweep(eye, eye + Vec3{0, 6.F * (1.F - drop), 0});
    }
    // Keep the small horizontal component of the near-vertical shot precise,
    // even when the pad is hundreds of metres from the world origin.
    view.target = view.eye + forward * 1024.F;
}
} // namespace

void PauseMenu::spawn_event(const SDL_Event &event, birch::Renderer &r, const Game &game) {
    const auto &m = game.match();
    const auto &s = m.roster[m.local];
    if (!m.choosing_spawn() || s.spawn.descent)
        return;
    const auto key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat ? event.key.scancode
                                                                           : SDL_SCANCODE_UNKNOWN;
    if (key == SDL_SCANCODE_ESCAPE) {
        open(Screen::pause);
        return;
    }
    const bool click =
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    const bool motion = event.type == SDL_EVENT_MOUSE_MOTION;
    const auto allowed = [&](int row) {
        return row >= 0 && row < spawnRows && m.can_spawn(m.local, spawn_location(row));
    };
    if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_TAB) {
        const bool previous =
            key == SDL_SCANCODE_UP || (key == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT));
        do {
            focus = (focus + spawnRows + (previous ? -1 : 1)) % spawnRows;
        } while (!allowed(focus));
        return;
    }
    bool kit = key == SDL_SCANCODE_L || key == SDL_SCANCODE_M;
    if (click || motion) {
        const SpawnMap map(r, game);
        const auto pixel = stock::drawable_pointer(r, motion ? event.motion.x : event.button.x,
                                                   motion ? event.motion.y : event.button.y);
        const int row = map.hit(pixel);
        if (row == spawnRows)
            kit = click;
        else if (allowed(row))
            focus = row;
        else if (!map.list.action_hit(pixel.x, pixel.y))
            return;
    }
    if (kit && s.spawn.location < 0) {
        edit_loadout(m);
        return;
    }
    if (!kit &&
        (click || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER ||
         key == SDL_SCANCODE_SPACE) &&
        allowed(focus))
        spawnChoice = spawn_location(focus);
}

birch::ShadowCasterRange PauseMenu::spawn_view(birch::CameraView &camera, DrawList &scene,
                                               DrawList &alpha, DrawList &ui, DrawList &gun,
                                               const birch::Renderer &r, const Game &game,
                                               float subTick) const {
    const auto &m = game.match();
    const auto &seat = m.roster[m.local];
    const auto &spawn = seat.spawn;
    const SpawnMap map(r, game);
    const auto &layout = map.list;
    const auto graphics = camera.graphics;
    camera = map.view;
    camera.graphics = graphics;
    camera.atmosphere = birch::sample_atmosphere(15.F, 1.F, {.87F, .93F, .99F});
    camera.atmosphere.horizon = camera.atmosphere.zenith = {.035F, .045F, .055F, 0};
    camera.haze_scale = 0;
    const float t =
        spawn.descent ? 1.F - (spawn.descent - std::clamp(subTick, 0.F, 1.F)) / Match::descentTicks
                      : 0.F;
    if (spawn.descent)
        descend_to_pilot(game, map, camera, ui, t);
    // Keep the tactical map free of live units. Once directly above the pad,
    // restore the arena, its lighting and actors without the cockpit or HUD.
    if (t >= .54F)
        return draw_game(game, camera, scene, alpha, ui, gun, 0, 0, true);
    camera.graphics.shadows = camera.graphics.distanceBlur = 0;
    const float slide = ease_spawn(t / .19F);
    if (slide >= 1)
        return {};
    const float s = layout.s, w = layout.width, h = layout.height, shift = slide * w;
    ui.text_style = DrawList::TextStyle::modern;
    const auto box = [&](float x, float y, float width, float height, Color fill,
                         float radius = 0) {
        birch::ui::hud_rounded_fill(ui, (x - shift) * s, y * s, width * s, height * s, radius * s,
                                    fill);
    };
    const auto text = [&](float x, float y, const std::string &label, float size, Color ink) {
        ui.text((x - shift) * s, y * s, label, size * s, ink);
    };
    ui.rect(0, 0, map.width, map.height, {.015F, .05F, .08F, .28F * (1 - slide)});
    box(0, 0, w, h, ui_neutral(.08F, 1));
    text(30, 26, "Select spawn", 3.05F, stock::menuText);
    text(30, 61, std::string(Match::map_name(m.map)) + "   /   Domination", 1.62F,
         stock::menuMuted);
    for (float y : {89.F, h - 89.F})
        box(28, y, w - 56, 1, ui_neutral(.78F, .16F));
    constexpr Color accent{.36F, .86F, 1.F, 1};
    for (int row = 0; row < spawnRows; ++row) {
        const int location = spawn_location(row);
        const bool enabled = m.can_spawn(m.local, location);
        const bool selected = location == spawn.location;
        const bool active = focus == row && enabled;
        const float top = layout.rowTop(row), height = layout.rowHeight(row);
        if (active || selected)
            box(layout.inset, top, layout.rowWidth(row), height,
                ui_neutral(.56F, active ? .38F : .2F), 6);
        if (selected)
            box(layout.inset, top + 8, 3, height - 16, accent);
        const std::string label = row ? std::string("Flag ") + char('A' + location) : "Home";
        const float y = top + (height - 14.F) * .5F;
        text(32, y, label, 1.83F, enabled ? stock::menuText : ui_neutral(.58F, 1));
        const std::string status = selected  ? "Selected"
                                   : enabled ? "Available"
                                   : m.flags[location].owner == Match::team(m.local)
                                       ? "No air control"
                                   : m.flags[location].owner < 0 ? "Neutral"
                                                                 : "Enemy";
        text(w - 32 - ui.text_width(status, 1.46F), y + 1, status, 1.46F,
             enabled ? accent : stock::menuMuted);
        if (slide > 0)
            continue;
        // Menu symbols only. The ordinary gameplay HUD is unchanged.
        const auto pt = map.points[row];
        const float a = map.radius;
        const auto tile = [&](float radius, Color color) {
            birch::ui::hud_rounded_fill(ui, pt.x - radius, pt.y - radius, radius * 2, radius * 2,
                                        radius * .36F, color);
        };
        if (selected || active)
            tile(a + 3.F, stock::menuText);
        tile(a, enabled ? accent : ui_neutral(.12F, .93F));
        const int owner = row ? m.flags[location].owner : Match::team(m.local);
        const auto ink = enabled ? ui_neutral(.07F, 1)
                         : owner < 0 ? ui_neutral(.64F, 1)
                         : owner == Match::team(m.local) ? accent : Color{1.F, .45F, .32F, 1};
        const auto mark = [&](float x, float y0, float dx, float dy) {
            ui.rect(pt.x + x * a, pt.y + y0 * a, dx * a, dy * a, ink);
        };
        if (!row) {
            mark(-.48F, -.18F, .96F, .68F);
            for (int i = 0; i < 6; ++i)
                mark(-.1F * (i + 1), -.66F + i * .09F, .2F * (i + 1), .11F);
        } else {
            mark(-.42F, -.56F, .13F, 1.16F);
            mark(-.32F, -.55F, .82F, .57F);
        }
    }
    if (!spawn.joining() && seat.respawn) {
        text(30, h - 144, "Respawn in " + std::to_string((seat.respawn + 59) / 60) + "s", 1.75F,
             stock::menuText);
        box(30, h - 113, w - 60, 3, ui_neutral(.3F, 1));
        box(30, h - 113, (w - 60) * (1.F - float(seat.respawn) / Match::respawnTicks), 3, accent);
    }
    if (spawn.location < 0)
        text(31, layout.actionY() + 15, "Loadout", 1.7F, stock::menuText);
    const float width = w - layout.inset - layout.actionX();
    box(layout.actionX(), layout.actionY(), width, layout.actionH, stock::menuAccent, 5);
    text(layout.actionX() + (width - ui.text_width("Deploy", 1.75F)) * .5F, layout.actionY() + 15,
         "Deploy", 1.75F, ui_neutral(.08F, 1));
    return {};
}
