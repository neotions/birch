// Heavenfall, the solo campaign opening. Fixed simulation ticks drive the
// station, the column and the escape. Camera sampling never advances them.
FirstLight::FirstLight(birch::PhysicsWorld &physics) : world(physics) {
    life.reset();
    const auto panel = [&](Vec3 low, Vec3 high) {
        const Vec3 offset{train_x(), 10, 52};
        car.push_back({low, std::make_unique<birch::SolidBox>(
                                world, birch::Aabb{offset + low, offset + high})});
    };
    panel({-10, -.19F, -2}, {10, 0, 2});
    panel({-10, 2.95F, -2}, {10, 3.1F, 2});
    panel({-10, 0, 1.92F}, {10, 3, 2});
    for (float side : {-1.F, 1.F}) {
        const float x = side * 9.92F;
        panel({x - .08F, 0, -2}, {x + .08F, 3, 2});
        const float end = side * 5.9F;
        panel({end - 4.1F, 0, -2}, {end + 4.1F, 3, -1.92F});
        for (float rail : {-1.54F, 1.54F})
            panel({end - 3.4F, 0, rail - .38F}, {end + 3.4F, .74F, rail + .38F});
    }
    panel({-1.8F, 0, -2}, {1.8F, 2.95F, -1.92F});
    parked.advance(hangar, -1.5707963F, frame(Chassis::medium).height, {}, false);
}

FirstLight::~FirstLight() {
    if (wreckInstalled)
        world.remove_section(wreckSection);
}

bool FirstLight::allows(Vec3 to, float radius) const {
    // The outer launch deck belongs to the departing column until it clears.
    if (strike >= 0)
        return to.x >= (stage == Stage::retreat ? -105.F : -94.F) + radius;
    if (to.z < 34)
        return std::abs(to.x) <= 4.4F - radius;
    if (to.z < 50)
        return to.x > -30 + radius && to.x < 36 - radius;
    return std::abs(to.x - train_x()) < 10 - radius && to.z < 54 - radius;
}

void FirstLight::step_car(birch::CharacterMotor &motor) {
    const float old = train_x();
    ++arrival;
    if (arrival == 516)
        car.pop_back();
    if (arrival > 480)
        return;
    const Vec3 translation{train_x(), 10, 52};
    for (const auto &panel : car)
        if (!panel.body->translate_to(translation + panel.offset))
            throw std::runtime_error("Could not advance the station train");
    // Feet advance in the carriage frame even while stepping or jumping.
    auto ride = motor.state();
    ride.feet.x += train_x() - old;
    if (!motor.restore(ride)) {
        // A glancing contact at a moving seat may leave a resting capsule
        // inside the clearance tolerance. Recover on the unobstructed aisle.
        if (!motor.teleport(translation + Vec3{0, .07F, 0}))
            throw std::runtime_error("Central Station aisle obstructed");
    }
}

void FirstLight::install_wreck() {
    const auto pose = StationLife::car(0, 120);
    birch::SectionMesh hull{};
    hull.section = wreckSection;
    hull.revision = 1;
    const auto panel = [&](Vec3 p, Vec3 u, Vec3 v) {
        const auto i = static_cast<unsigned>(hull.collisionVertices.size());
        for (auto point : {p, p + u, p + u + v, p + v})
            hull.collisionVertices.push_back(pose.point(point));
        hull.collisionIndices.insert(
            hull.collisionIndices.end(),
            {i, i + 1, i + 2, i, i + 2, i + 3, i + 2, i + 1, i, i + 3, i + 2, i});
    };
    panel({-10, 0, 2}, {20, 0, 0}, {0, 0, -4});
    panel({-10, 3, 2}, {20, 0, 0}, {0, 0, -4});
    for (float z : {-1.96F, 1.96F}) {
        panel({-10, 0, z}, {8.2F, 0, 0}, {0, 3, 0});
        panel({1.8F, 0, z}, {6, 0, 0}, {0, 3, 0});
    }
    if (!world.set_section_mesh(hull))
        throw std::runtime_error("Could not place Central Station wreck");
    wreckInstalled = true;
}

void FirstLight::shake(birch::CameraView &view) const {
    const int elapsed = strike - 30;
    if (elapsed < 0 || elapsed >= 88)
        return;
    const float kick = std::exp(-elapsed * .049F);
    view.roll += .064F * kick * std::cos(elapsed * 1.32F);
    view.target.y += .069F * kick * std::sin(elapsed * .72F);
    view.fov_deg += 6.F * kick;
}

birch::CameraView FirstLight::boarding_view(float fov) const {
    const auto ease = [](float progress) {
        const float u = std::clamp(progress, 0.F, 1.F);
        return u * u * (3 - 2 * u);
    };
    const DropPod pod(reel);
    if (pod.time > .16F) {
        const float s = pod.time;
        const float shake = std::exp(-s * 2.6F);
        birch::CameraView view{};
        if (s < 1.18F) {
            // Fixed camera beside the rail. Let the capsule tear past it.
            view.eye = {-110.4F, 20.2F, 20.5F};
            view.target = pod.position + pod.direction * (1.F + 2.F * s);
            view.fov_deg = 54.F + shake * 23.F;
        } else {
            // Follow the departing sled through the observation gallery and
            // hold the Martian horizon while the capsule accelerates away.
            const float chase = ease((s - 1.8F) / 1.5F);
            const float away = std::max(0.F, s - 3.32F);
            const float back = 13.9F + 6.5F * chase + 41.F * away * away;
            view.eye = pod.position - pod.direction * back + pod.right * (4.7F + 8.75F * chase) +
                       pod.up * (3.8F - 5.1F * chase);
            view.target = pod.position + pod.direction * (3.F + 10.F * chase) +
                          pod.up * (1.2F - 1.8F * chase);
            view.fov_deg = 64.F - 18.F * chase;
            view.roll = -.3F + chase * .46F;
        }
        view.roll += shake * .104F * std::cos(51.F * s);
        view.target.y += shake * .72F * std::sin(83.F * s);
        view.far_distance = 1500.F;
        return view;
    }
    const float t = ease(reel / 46.F);
    const float turn = ease((reel - 46) / 28.F);
    const float arc = 4 * t * (1 - t);
    // Approach along the cable, then centre the head inside the collar
    // even from the outermost firing lane. Keep the pressure window in view.
    const auto offset = reelFrom - latch();
    const auto eye = latch() + Vec3{std::lerp(offset.x, 1.F, t),
                                    offset.y * (1 - t) * (1 - t) - 1.29F * arc * (1 - t),
                                    offset.z * (1 - t) * (1 - t) + .74F * arc * (1 - t)};
    const auto towards = look(-1.5707963F + turn * 3.14159265F, -.022F * turn);
    const Vec3 axis = entryDirection + (towards - entryDirection) * ease(reel / 14.F);
    birch::CameraView view{eye, eye + axis, std::lerp(entryFov, fov, t) + arc * 9.F, 1500.F};
    view.roll = -.29F * arc + .142F * std::sin(turn * 3.14159265F);
    const float clampTime = float(std::max(0, reel - 95));
    const float jolt = std::sin(clampTime * 1.38F) * std::exp(-clampTime * .27F);
    view.eye.x -= .16F * jolt;
    view.roll += .069F * jolt;
    if (pod.time >= 0) {
        const float kick = std::exp(-pod.time * 9.F);
        view.eye -= pod.direction * (.57F * kick);
        view.target.y += kick * .18F * std::sin(pod.time * 90.F);
        view.roll += .13F * kick * std::cos(pod.time * 75.F);
        view.fov_deg += 22.F * kick;
    }
    return view;
}

void Game::begin_freight() {
    auto &m = *firstLight_;
    m.stage = FirstLight::Stage::freight;
    m.freight = 0;
    spawn_unit(Unit::rifleman, {28, .1F, -56}, 52);
    spawn_unit(Unit::rifleman, {40, .1F, -51}, 78);
    spawn_unit(Unit::rifleman, {56, .1F, -57}, 96);
    spawn_unit(Unit::rifleman, {66, .1F, -53}, 119);
    for (auto &d : defenders_)
        d.yaw = -1.5707963F;
}

void Game::board_orion() {
    auto &m = *firstLight_;
    entities_.destroy(pilot_);
    reset_player(Chassis::medium, FirstLight::hangar);
    player_.yaw = player_.hullYaw = 3.14159265F;
    m.stage = FirstLight::Stage::sortie;
    m.sortie = 0;
    m.boarding = 0;
    sounds_.ability = true;
}

// Follow the lead Titan through the throat of the dock, then peel off into
// assigned bays. A Titan only disappears once its shutter has covered it.
Chassis FirstLight::Escort::chassis(size_t i) {
    constexpr std::array convoy{Chassis::light, Chassis::lynx, Chassis::medium, Chassis::heavy,
                                Chassis::ion, Chassis::viper, Chassis::ares};
    return convoy.at(i);
}

void FirstLight::Escort::advance(size_t i, float stop) {
    if (departed)
        return;
    const auto old = feet;
    const auto x = berth_x(i);
    const float travel = speed * stepSeconds;
    if (feet.x > x) {
        feet.x = std::max(std::max(x, stop), feet.x - travel);
        if (feet.x < -88)
            feet.z = std::lerp(16.F, 10.F, std::clamp((-88 - feet.x) / 17.F, 0.F, 1.F));
    } else {
        const float along = std::min(14.86F, (feet.z - 10.F) * side(i) + travel * .68F);
        feet.z = 10.F + along * side(i);
        feet.y = .08F + .66F * std::clamp((along - 12.F) / 2.5F, 0.F, 1.F);
        if (along >= 14.86F && ++sealing >= 59)
            departed = true;
    }
    const auto motion = (feet - old) / stepSeconds;
    if (lengthSquared(motion) > .01F) {
        const float angle = std::atan2(motion.x, -motion.z);
        heading += std::clamp(std::remainder(angle - heading, 6.2831853F), -.075F, .075F);
    } else if (stop == holdPoint) {
        // Watch the approach while waiting for Orion to reach the bay.
        heading = std::min(heading + .075F, 1.5707963F);
    }
    gait.advance(feet, heading, frame(chassis(i)).height, motion, chassis(i) == Chassis::heavy);
}

void Game::start_withdrawal() {
    auto &m = *firstLight_;
    m.hold = 0;
    m.stage = FirstLight::Stage::defend;
    for (size_t i = 0; i < m.column.size(); ++i) {
        auto &escort = m.column[i];
        escort.feet = {92.F, .08F, 16.F};
        escort.speed = i + 1 == m.column.size() ? 8.25F : 10.85F;
        const auto type = FirstLight::Escort::chassis(i);
        escort.gait.advance(escort.feet, escort.heading, frame(type).height, {}, type == Chassis::heavy);
    }
    spawn_unit(Unit::vector, {9, .1F, 5}, 68);
    spawn_unit(Unit::rifleman, {18, .1F, 9}, 44);
    spawn_unit(Unit::rifleman, {14, .1F, 2}, 55);
}

void Game::eject_orion() {
    auto &m = *firstLight_;
    if (m.eject < 0) {
        m.wreck = player_.feet;
        titan_death(player_.feet, player_.yaw, player_.chassis, false, pilot_);
        deaths_.back().explosion = true;
    }
    entities_.destroy(pilot_);
    reset_player(Chassis::pilot, m.wreck + Vec3{0, 8.2F, 0});
    player_.yaw = player_.hullYaw = -1.5707963F;
    player_.pitch = .10F;
    m.stage = FirstLight::Stage::extraction;
    m.airTicks = m.eject = 0;
    sounds_.blast = true;
}

void Game::step_extraction(const Input &input) {
    auto &m = *firstLight_;
    if (m.report.on_air()) {
        m.report.advance(input.jump || input.skipCam);
        if (m.report.finished())
            phase_ = Phase::victory;
        return;
    }
    const auto oldTime = m.eject;
    // Accept the action for every displayed highlighted frame, including the last.
    const bool couldGrapple = m.aiming();
    ++m.airTicks;
    m.eject = static_cast<int>(m.flight_time());
    if (oldTime != m.eject) {
        age_effects();
        ++m.strike;
        m.life.step(tick_, m.strike, m.train_x(), player_.feet);
    }
    if (m.reel >= 0) {
        ++m.reel;
        player_.hook.anchor = m.latch();
        player_.feet = (m.reel >= DropPod::ignition ? m.latch() : m.boarding_view(viewFov).eye) -
                       Vec3{0, 1.5F, 0};
        entities_.setPosition(pilot_, player_.feet);
        if (m.reel == DropPod::cut)
            m.report.tick = 0;
        return;
    }
    if (m.airTicks >= 101) {
        eject_orion();
        return;
    }
    flight::predict_look(player_, input.yawDelta, input.pitchDelta, false, false).apply(player_);
    const float t = m.flight_time() / 60.F;
    player_.feet = m.wreck + Vec3{-6 * t, 7.6F + 21 * t - .5F * launchGravity * t * t, 0};
    player_.velocity = {-6, 21 - launchGravity * t, 0};
    player_.airborne = true;
    entities_.setPosition(pilot_, player_.feet);
    if (!couldGrapple || !input.grapple || !player_.hook.charges())
        return;
    const auto view = camera();
    const auto ray = normalized(view.target - view.eye);
    const auto delta = m.latch() - view.eye;
    const auto depth = dot(ray, delta);
    const auto hit = ray * depth;
    if (depth < 3 || depth > 46 || lengthSquared(hit - delta) > 1.35F * 1.35F ||
        arena_->physics().raycast(view.eye, hit))
        return;
    player_.hook.latch(m.latch(), length(delta), tick_);
    m.reel = 0;
    m.reelFrom = view.eye;
    m.entryDirection = ray;
    m.entryFov = view.fov_deg;
    sounds_.ability = true;
}

void Game::step_first_light(const Input &input) {
    using Stage = FirstLight::Stage;
    auto &m = *firstLight_;
    sounds_ = {};
    if (input.restart)
        return restart(Chassis::pilot);
    if (phase_ != Phase::active)
        return;
    ++tick_;
    if (m.stage == Stage::extraction) {
        step_extraction(input);
        entities_.drainFacts(facts_);
        return;
    }
    age_effects();
    if (m.arrival < 540) {
        m.step_car(*motor_);
        player_.feet = motor_->position();
        if (m.arrival >= 516)
            m.stage = Stage::bridge;
    }
    if (m.strike >= 0) {
        ++m.strike;
        if (m.strike == 30) {
            m.car.clear();
            motor_->add_impulse({0, 3.2F, 3.F});
        }
        if (m.strike == 120)
            m.install_wreck();
    }
    auto motion = input;
    if (m.impact >= 0) {
        motion.forward = motion.right = 0;
        motion.jump = motion.lurch = false;
    }
    if (m.strike < 30) {
        motion = {};
        motion.forward = input.forward;
        motion.right = input.right;
        motion.yawDelta = input.yawDelta;
        motion.pitchDelta = input.pitchDelta;
        motion.sprint = input.sprint;
    }
    advance_player(motion);
    const auto feet = player_.feet;
    if (m.stage == Stage::bridge && m.strike < 0 && feet.z <= 19 && std::abs(feet.x) < 5)
        m.strike = 0;
    m.life.step(tick_, m.strike, m.train_x(), feet);
    if (player_.muzzleFlash)
        m.life.alarm(feet);
    m.report.record(tick_, m.strike, m.life, feet, player_.muzzleFlash != 0);
    if (m.stage == Stage::bridge && m.strike >= 60 && (feet.z < -16 || feet.y < 6))
        begin_freight();
    finish_combat();
    if (player_.armor <= 0 || player_.feet.y < -20.F) {
        phase_ = Phase::defeat;
        entities_.drainFacts(facts_);
        return;
    }
    if (m.stage == Stage::freight) {
        ++m.freight;
        const float distance = length(feet - FirstLight::hangar);
        if (distance < 5 && input.interact)
            ++m.boarding;
        else
            m.boarding = 0;
        if (m.boarding >= 12 || distance < 2.3F)
            board_orion();
    } else if (m.stage == Stage::sortie) {
        ++m.sortie;
        if (feet.z > -5 && feet.x < 53)
            start_withdrawal();
    } else if (m.stage == Stage::defend) {
        ++m.hold;
        // A surviving boarding party behind the pilot cannot block the street.
        const bool secured =
            std::ranges::none_of(defenders_, [](const Defender &d) { return d.home.z > -30; });
        if (!m.secondWave && m.hold >= 420 && secured) {
            m.secondWave = true;
            spawn_unit(Unit::sledge, {3, .1F, 5}, 75);
            spawn_unit(Unit::vector, {-12, .1F, 9}, 103);
        }
        for (size_t i = 0; i < m.column.size(); ++i) {
            auto &u = m.column[i];
            if (u.departed || m.hold <= int(i) * 119)
                continue;
            const float stop = (m.secondWave && secured && m.hold > 420)
                                   ? FirstLight::Escort::berth_x(i)
                                   : 12.F + i * 11.F;
            u.advance(i, stop);
        }
        if (m.column.back().feet.x < -42.F) {
            m.stage = Stage::retreat;
            m.retreat = 0;
            sounds_.advance = true;
            spawn_unit(Unit::vector, {68, .1F, 4}, 75);
        }
    } else if (m.stage == Stage::retreat) {
        ++m.retreat;
        // Once past the hold point the rear guard is committed to boarding,
        // even if the pilot turns back to engage the pursuing Vector.
        constexpr float holdPoint = FirstLight::Escort::holdPoint;
        for (size_t i = 0; i < m.column.size(); ++i) {
            auto &unit = m.column[i];
            const bool wait =
                i + 1 == m.column.size() && feet.x > -91.F && unit.feet.x >= holdPoint;
            unit.advance(i, wait ? holdPoint : FirstLight::Escort::berth_x(i));
        }
        if (m.impact < 0 && feet.x < -98.F && std::abs(feet.z - 10.F) < 9.F && feet.y < 2.F &&
            std::ranges::all_of(m.column, [](const auto &unit) { return unit.departed; })) {
            m.impact = 0;
            burst(feet + Vec3{0, 6, 0}, ember, 6.F);
            sounds_.blast = true;
            player_.damageFlash = 12;
        }
        if (m.impact >= 0 && ++m.impact == 75)
            eject_orion();
    }
    animate_player();
    entities_.drainFacts(facts_);
}
