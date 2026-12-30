// Use only the ordinary game inputs, for both the headless regression and the
// optional screenshots. No checkpoint teleports or simulated kills.
enum class CampaignRoute { ramps, gallery };
void run_first_light(birch::Renderer *renderer, const std::filesystem::path &out,
                     CampaignRoute route) {
    Arena arena(Arena::Layout::firstLight);
    if (renderer) {
        std::filesystem::create_directories(out);
        upload_arena(*renderer, arena);
    }
    Game game(arena, Chassis::pilot);
    const auto &m = game.first_light();
    const auto &p = game.player();
    const auto shot = [&](const char *name, std::optional<birch::CameraView> view = {}) {
        if (!renderer)
            return;
        auto cam = view.value_or(game.camera());
        birch::DrawList scene, alpha, ui, gun;
        const auto casters =
            draw_game(game, cam, scene, alpha, ui, gun, renderer->width(), renderer->height());
        auto settings = defaults().settings;
        const auto &presets = birch::app::lightingPresets;
        const auto preset =
            std::ranges::find(presets, "Enthusiast", &birch::app::LightingPreset::name);
        require(preset != presets.end(), "Missing Enthusiast capture preset");
        settings.choose_lighting(preset - presets.begin());
        apply_lighting(cam, game, settings);
        birch::app::apply_graphics(cam, settings, {}, cam.precipitation);
        if (view) {
            ui.clear_geometry();
            gun.clear_geometry();
        }
        present(*renderer, game, cam, scene, alpha, ui, gun, false, casters);
        renderer->capture(out / (std::string(name) + ".bmp"));
    };
    const auto position = [&] {
        return " at tick " + std::to_string(game.tick()) + " (" + std::to_string(p.feet.x) + ", " +
               std::to_string(p.feet.y) + ", " + std::to_string(p.feet.z) + ") health " +
               std::to_string(p.armor) + " remaining " + std::to_string(game.defenders().size());
    };
    const auto advance = [&](int ticks, Input in = {}) {
        for (int i = 0; i < ticks; ++i)
            game.step(in);
    };
    const auto face = [&](Input &in, Vec3 point) {
        const auto axis = point - game.camera().eye;
        in.yawDelta = std::remainder(p.yaw - std::atan2(axis.x, -axis.z), 6.2831853F);
        in.pitchDelta = std::atan2(axis.y, std::hypot(axis.x, axis.z)) - p.pitch;
    };
    const auto walk = [&](float x, float z, float distance = 1.2F) {
        for (int i = 0; i < 1600; ++i) {
            if (std::hypot(x - p.feet.x, z - p.feet.z) <= distance || m.eject >= 0)
                return;
            Input in;
            face(in, {x, game.camera().eye.y, z});
            in.forward = 1;
            game.step(in);
        }
        throw std::runtime_error("Route blocked going to " + std::to_string(x) + "," +
                                 std::to_string(z) + position());
    };
    const auto fight = [&](int limit) {
        for (int i = 0; i < limit && !game.defenders().empty(); ++i) {
            Input in;
            const Defender *closest{};
            float nearest = 1.e6F;
            for (const auto &enemy : game.defenders()) {
                const auto dist = lengthSquared(enemy.feet - p.feet);
                if (dist < nearest) {
                    closest = &enemy;
                    nearest = dist;
                }
            }
            const auto target = closest->feet + Vec3{0, closest->height * .59F, 0};
            face(in, target);
            in.yawDelta += p.aimDrift;
            in.pitchDelta -= p.aimKick;
            in.focus = p.chassis == Chassis::pilot;
            in.fire = i % 15 != 14;
            in.reload = p.ammo == 0;
            game.step(in);
        }
        require(game.defenders().empty(), "Campaign combat stalled" + position());
    };
    // Sweep the body and both outboard rotors over a complete delivery run.
    // Repeating a flight is independent of render cadence and camera direction.
    for (const auto &lane : delivery::lanes) {
        delivery::Courier c;
        c.update(lane, false);
        for (int step = 1; step < 2 * lane.leg; ++step) {
            const auto previous = c.position;
            c.update(lane, false);
            const auto delta = c.position - previous;
            if (lengthSquared(delta) > .00001F) {
                for (const auto offset :
                     {Vec3{0, -.6F, 0}, Vec3{0, .28F, -.98F}, Vec3{0, .28F, .98F}})
                    require(!arena.physics().raycast(previous + offset, delta),
                            "Courier intersects station at " + std::to_string(lane.z) + " / " +
                                std::to_string(c.position.x));
            }
            if (step + 1 == lane.leg)
                require(!c.loaded && std::abs(c.position.x - lane.drop) < .01F,
                        "No parcel transfer");
        }
        require(c.loaded && std::abs(c.position.x - lane.pickup) < .01F, "Missed collection");
    }
    StationLife crowd;
    crowd.reset();
    crowd.westOpen = crowd.eastOpen = false;
    const auto &commuter = crowd.people[14];
    const Vec3 waiting = commuter.feet;
    for (int step = 0; step < 90; ++step)
        crowd.step(1100 + step, 140 + step, 0);
    require(lengthSquared(commuter.feet - waiting) < .001F && !commuter.safe,
            "Commuter passed a blocked exit");
    crowd.eastOpen = true;
    for (int step = 0; step < 150; ++step)
        crowd.step(1190 + step, 230 + step, 0);
    require(commuter.feet.x > waiting.x &&
                lengthSquared(crowd.passengers.get(commuter.id)->position - commuter.feet) < .001F,
            "Reopening the east exit did not resume the same commuter");
    // Nothing may be hanging inside the second ring. The multiplayer
    // backdrop used to leave a permanent cloud of wreckage right here.
    require(std::ranges::none_of(arena.geometry().vertices,
                                 [](const auto &v) {
                                     const auto d = v.position - outer_ring::hub;
                                     return std::abs(d.z) < 40 &&
                                            d.x * d.x + d.y * d.y < 245.F * 245.F;
                                 }),
            "Debris baked into the arrival skyline");
    // The inhabited cylinder has its own pressure boundary. Far out on the
    // axis, no bridge window, prop or building can mask a missing end plate.
    for (float side : {-1.F, 1.F}) {
        for (int k = 0; k < 24; ++k) {
            const float a = (k + .31F) * 6.2831853F / 24;
            for (float r : {0.F, 24.F, 53.F, 82.F, 108.F}) {
                const Vec3 origin{side * 302, 109 + r * std::cos(a), r * std::sin(a)};
                const auto hit = arena.physics().raycast(origin, {side * 42, 0, 0});
                require(hit && std::abs(hit->position.x) > 334, "Open axial bulkhead");
            }
        }
    }
    const auto joined = [&] {
        birch::DrawList spans;
        outer_ring::draw_spans(spans, game.first_light().strike);
        return std::ranges::any_of(spans.vertices, [](const auto &v) {
            return lengthSquared(v.position - outer_ring::center()) < 25.F * 25.F;
        });
    };
    const auto window = [&](const char *name) {
        auto cam = game.camera();
        cam.target = outer_ring::center();
        shot(name, cam);
    };
    const birch::CameraView overview{{0, 47, 149}, outer_ring::center(), 66, 1500};
    require(joined(), "Open ring on arrival");
    shot("00-spawn");
    window("00-spawn-window");
    advance(36);
    shot("00-transit");
    advance(134);
    shot("01-arrival");
    advance(146, Input{.forward = 1});
    window("01-train-window");
    shot("01-intact", overview);
    advance(132, Input{.forward = 1});
    require(p.feet.z > 50 && std::abs(p.feet.x) < 1 && m.strike < 0,
            "Closed train door" + position());
    advance(104);
    shot("02-doors");
    advance(18);
    shot("02-platform");
    if (renderer)
        station_artwork(*renderer, game, out);
    walk(0, 41);
    // Turn to inspect the departure side from the platform with ordinary look input.
    Input turnBack;
    face(turnBack, {-48, 42, 165});
    game.step(turnBack);
    shot("02-trackside");
    Input turnForward;
    turnForward.yawDelta = -turnBack.yawDelta;
    turnForward.pitchDelta = -turnBack.pitchDelta;
    game.step(turnForward);
    shot("02-concourse");
    walk(0, 23);
    require(m.strike < 0, "Early first strike" + position());
    shot("03-bridge");
    const auto hullViews = [&](const char *west, const char *east) {
        const float yaw = p.yaw, pitch = p.pitch;
        for (const auto side : {-1.F, 1.F}) {
            Input look;
            face(look, {side * 330, 102, 0});
            game.step(look);
            shot(side < 0 ? west : east);
        }
        Input restore;
        restore.yawDelta = std::remainder(p.yaw - yaw, 6.2831853F);
        restore.pitchDelta = pitch - p.pitch;
        game.step(restore);
    };
    hullViews("03-west", "03-east");
    walk(0, 19.3F, .5F);
    for (int i = 0; i < 30 && m.strike < 0; ++i)
        game.step(Input{.forward = 1});
    require(m.strike == 0, "Missed first strike" + position());
    advance(4);
    shot("04-incoming");
    advance(13);
    shot("05-volley");
    advance(14);
    shot("05-shock");
    advance(37);
    shot("06-crossing");
    shot("06-derailment", birch::CameraView{{3, 17, 4}, {-18, 10, 34}, 75, 1500});
    require(joined(), "Outer ring broke before its impact");
    advance(28);
    shot("06-impact", overview);
    shot("06-car", birch::CameraView{{-3, 12, 19}, {-19, 14, 32}, 67, 1500});
    advance(55);
    hullViews("06-west", "06-east");
    require(m.wreckInstalled && m.car.empty(), "Station wreck not installed");
    const auto aisle = arena.physics().raycast({-24, 6.6F, 30}, {0, -3, 0});
    require(aisle && std::abs(aisle->position.y - 5.15F) < .1F,
            "Tilted carriage has no supporting collision");
    require(!m.life.west_clear() && m.life.eastOpen && game.kills() == 0,
            "Station emergency did not reroute commuters");
    shot("07-evacuation", birch::CameraView{{-4, 12, 21}, {-16, 9, 34}, 79, 1500});
    walk(0, -32, .58F);
    require(std::abs(p.feet.y - 6) < .5F, "Missed the sorting floor");
    shot("07-junction");
    walk(10, -32, .55F);
    shot("07-gallery");
    if (route == CampaignRoute::gallery) {
        walk(29, -32, .53F);
        require(p.feet.y > 5.9F, "Fell off the upper gallery");
        walk(29, -54, .72F);
    } else {
        walk(10, -54, .72F);
    }
    require(p.feet.y < .5F, "Freight ramp didn't reach the street");
    require(!joined(), "Outer ring failed to break after the volley");
    shot("07-breach", overview);
    shot("08-freight", birch::CameraView{{4, 1.7F, -54}, {55, 2, -54}, 80, 1500});
    require(!game.defenders().empty(), "No boarding party" + position());
    fight(2600);
    walk(73, -54);
    Input glance;
    face(glance, FirstLight::hangar + Vec3{0, 4.5F, 0});
    game.step(glance);
    shot("09-orion");
    walk(85.9F, -54, .4F);
    advance(23, Input{.interact = true});
    require(p.chassis == Chassis::medium, "Pilot did not board" + position());
    walk(90, -43, .77F);
    shot("09-sortie");
    if (route == CampaignRoute::gallery) {
        walk(95.45F, -42, .65F);
        walk(95.45F, -21, .8F);
        require(p.feet.y < .5F, "Orion left the inspection trench");
        walk(95.45F, 10);
    } else {
        walk(84.58F, -42, .65F);
        walk(84.58F, -21, .8F);
        require(p.feet.y > 3.6F, "Orion missed the firing platform");
        shot("09-high-route");
        walk(84.58F, 10);
    }
    walk(42, 7);
    require(m.hold >= 0, "No withdrawal" + position());
    require(std::ranges::any_of(game.defenders(), [](const Defender &d) {
                return d.unit == Unit::vector && d.height == frame(Chassis::light).height;
            }), "Missing Vector at the crossing");
    shot("10-corridor");
    fight(2600);
    for (int i = 0; i < 700 && !m.secondWave; ++i)
        game.step({});
    require(m.secondWave, "Missing reinforcement wave");
    require(std::ranges::any_of(game.defenders(), [](const Defender &d) {
                return d.unit == Unit::sledge && d.height == frame(Chassis::heavy).height;
            }), "Missing Sledge reinforcement");
    fight(3200);
    advance(540);
    shot("11-battalion", birch::CameraView{{-46, 6, 2}, {23, 4, 17}, 80, 1500});
    for (int i = 0; i < 3600 && m.retreat < 0; ++i)
        game.step({});
    for (const auto &c : m.life.couriers)
        require(c.parked && c.rpm == 0 &&
                    lengthSquared(m.life.passengers.get(c.id)->position - c.position) < .001F,
                "Courier still airborne during withdrawal");
    require(m.column.back().feet.x < -42 && m.eject < 0, "Withdrawal ordering" + position());
    walk(-86, 10);
    const auto &guard = m.column.back();
    require(guard.sealing == 0 && !guard.departed, "Rear guard left before Orion arrived");
    Input watch;
    face(watch, guard.feet + Vec3{0, 4, 0});
    game.step(watch);
    shot("11-rearguard");
    walk(-103, 10);
    for (int i = 0; i < 1000 && m.eject < 0; ++i) {
        Input look;
        if (guard.sealing == 0)
            face(look, guard.feet + Vec3{0, 4, 0});
        if (guard.sealing == 1)
            shot("11-last-berth");
        game.step(look);
    }
    for (const auto &u : m.column)
        require(u.departed && u.sealing >= 59, "Unsealed Titan berth before Orion ejected");
    require(m.eject >= 0 && m.column.back().feet.x < -101.F && !m.aiming(),
            "Orion ejection missing" + position());
    advance(std::max(0, 17 - m.airTicks));
    shot("12-ejection");
    game.step(Input{.yawDelta = 1.2F, .grapple = true});
    require(m.reel < 0, "Miss began a cinematic");
    advance(101 - m.airTicks);
    advance(19);
    require(m.reel < 0 && m.aiming(), "Ejection retry unavailable" + position());
    advance(30);
    shot("13-grapple");
    advance(73 - m.airTicks);
    require(m.aiming(), "Last active grapple frame lost");
    Input hit;
    face(hit, m.latch());
    hit.grapple = true;
    game.step(hit);
    require(m.reel == 0, "Pod did not catch the grapple" + position());
    advance(25);
    shot("14-reel");
    advance(55);
    shot("15-hatch");
    advance(DropPod::ignition - m.reel);
    require(game.phase() == Phase::active && m.latch().x == DropPod::cradle.x &&
                m.latch().y == DropPod::cradle.y && m.latch().z == DropPod::cradle.z,
            "Pod released before the hatch sealed");
    shot("16-kick");
    const std::array<Vec3, 5> hullPoints{
        {{}, {-2.5F, -2.5F, 0}, {2.5F, -2.5F, 0}, {-2.5F, 2.5F, 0}, {2.5F, 2.5F, 0}}};
    constexpr std::array frames{15, 41, 83, 133, 152, 179, 195, 211, 238, 255};
    for (int step = 1; step <= frames.back(); ++step) {
        const auto from = DropPod(m.reel);
        game.step({});
        const auto to = DropPod(m.reel);
        for (const auto offset : hullPoints) {
            const auto start = from.position + from.transform(offset);
            const auto end = to.position + to.transform(offset);
            require(!arena.physics().raycast(start, end - start),
                    "Capsule hit station" + position());
        }
        if (std::ranges::find(frames, step) != frames.end())
            shot(("17-launch-" + std::to_string(step)).c_str());
    }
    const auto outbound = DropPod(m.reel);
    require(outbound.position.z > 300 && outbound.direction.y < -.5F && !m.report.on_air(),
            "Drop pod failed to turn toward Mars");
    advance(DropPod::cut - m.reel);
    require(m.report.tick == 0 && game.phase() == Phase::active && m.report.archive &&
                !m.report.playback,
            "Broadcast did not follow launch");
    advance(39);
    shot("18-special-report");
    advance(190);
    shot("19-anchor");
    advance(StationReport::replay + 98 - m.report.tick);
    require(m.report.recording() && m.report.playback && m.visible_strike() == 98 &&
                m.wreckInstalled && m.strike > 120,
            "Recording changed the live station");
    shot("20-recording");
    const auto sameShot = m.report.playback->people[59].feet;
    game.resume_report();
    require(m.report.tick == StationReport::second - 1, "Report did not cue interrupted line");
    advance(StationReport::replay + 98 - m.report.tick);
    require(lengthSquared(sameShot - m.report.playback->people[59].feet) < .0001F,
            "Resumed report lost the original crowd");
    advance(StationReport::occupation + 55 - m.report.tick);
    shot("21-occupation");
    advance(StationReport::war + 79 - m.report.tick);
    shot("22-war");
    require(game.phase() == Phase::active, "Report cut off the war announcement");
    advance(StationReport::end - m.report.tick);
    require(m.report.finished() && game.phase() == Phase::victory, "Report did not finish");
    StationReport skip;
    skip.tick = StationReport::opening;
    skip.advance(true);
    require(skip.finished(), "Report cannot be skipped");
    std::cout << "PASS Heavenfall campaign: arrival, assault, launch and newscast" << position()
              << std::endl;
    game.step(Input{.restart = true});
    require(game.first_light().strike < 0 && game.tick() == 0 && p.chassis == Chassis::pilot &&
                joined() && !game.first_light().report.on_air() &&
                !game.first_light().report.archive,
            "Restart retained the battlefield");
}

void capture_first_light(birch::Renderer &renderer, const std::filesystem::path &out) {
    run_first_light(&renderer, out, CampaignRoute::ramps);
}

void check_first_light() {
    run_first_light(nullptr, {}, CampaignRoute::ramps);
    run_first_light(nullptr, {}, CampaignRoute::gallery);
}
