// Called with a Harbor fixture, before any clients join. Borrow the same seat
// as step_basin but advance movement alone to isolate the long orbit replay.
void check_flight(Game &host) {
    if (!host.basin() || !host.squad_.empty())
        throw std::runtime_error("Flight fixture needs empty Harbor");
    auto &seat = host.squad_[1];
    seat.deployment = static_cast<int>(Chassis::goliath);
    host.add_member(1);
    host.exchange(seat);
    auto &p = host.player_;
    if (p.flight.position.y != 400.F || p.cruiseHeight != p.flight.position.y)
        throw std::runtime_error("Goliath entry altitude");
    for (bool waterfront : {true, false}) {
        if (!waterfront) {
            // Approach Union Stadium from its eastern side at the flight ceiling.
            p.flight.position = {492.F, flight::goliath.ceiling, Arena::spacing * .5F};
            p.flight.heading = p.flight.pitch = p.flight.bank = 0;
            p.flight.velocity = {0, 0, -12};
            p.cruiseHeight = p.flight.position.y;
        }
        host.advance_player({.ability = {false, false, true}});
        if (!p.orbit || (p.orbitCenter.x < 0) != waterfront ||
            std::abs(p.pitch + std::atan2(p.flight.position.y, 224.F)) > .001F)
            throw std::runtime_error("Goliath failed orbit entry");
        // Hold a steep point with Rattler, then switch and fire in one tick.
        host.advance_player({.pitchDelta = -2.F, .weapon = 0});
        if (std::abs(p.pitch - flight::orbitPitchMin) > .0001F)
            throw std::runtime_error("Rattler lost near-vertical aim");
        // Leave space for the mount to move while tracking a fixed point.
        host.advance_player({.pitchDelta = .025F});
        const auto view = host.camera();
        p.lockPoint = view.eye + normalized(view.target - view.eye) * 100.F;
        p.tracking = 1;
        host.advance_player({});
        if (!p.tracking)
            throw std::runtime_error("Rattler lost steep track");
        host.advance_player({.pitchDelta = -2.F, .weapon = 2});
        if (!p.tracking || p.pitch > -1.50F)
            throw std::runtime_error("Colossus lost downward track on gun change");
        const auto sight = host.camera();
        host.fire(0);
        if (host.projectiles_.size() != 1)
            throw std::runtime_error("Missing Colossus shot");
        const auto &shot = host.projectiles_.front();
        if (dot(normalized(shot.velocity), normalized(sight.target - sight.eye)) < .99999F ||
            normalized(shot.velocity).y > -.997F ||
            shot.position.y + shot.velocity.y * float(shot.life) * stepSeconds > 0.F)
            throw std::runtime_error("Colossus angle or street reach");
        host.entities_.destroy(shot.id);
        host.projectiles_.clear();
        host.advance_player({.pitchDelta = -2.F, .weapon = 1});
        if (p.pitch > -1.49F)
            throw std::runtime_error("Hammer lost near-vertical aim");
        float swept{};
        for (int i = 0; i < 11000; ++i) {
            const float previous = p.flight.heading;
            host.advance_player({.forward = 1});
            if (!p.orbit || !Arena::in_bounds(p.flight.position, 14.F))
                throw std::runtime_error("Goliath orbit obstruction");
            if (i >= 1200) {
                const auto r = p.flight.position - p.orbitCenter;
                if (std::abs(std::hypot(r.x, r.z) - 224.F) > 5.F)
                    throw std::runtime_error("Goliath orbit drift");
                swept += std::remainder(p.flight.heading - previous, 6.2831853F);
            }
        }
        if (swept * p.orbitSide < 3.F * 6.2831853F)
            throw std::runtime_error("Goliath did not complete three circuits");
        const auto pos = p.flight.position;
        host.advance_player({.right = 1});
        if (p.orbit || length(p.flight.position - pos) > .5F || length(p.velocity) < 25.F)
            throw std::runtime_error("Goliath manual takeover lost momentum");
    }
    p.cruiseHeight = p.flight.position.y = 78.F;
    host.advance_player({.ability = {false, false, true}});
    if (p.orbit || !p.orbitBlocked)
        throw std::runtime_error("Low orbit accepted");

    host.exchange(seat);
    seat.deployment = static_cast<int>(Chassis::aircraft);
    host.add_member(1);
    host.exchange(seat);
    for (int t = 0; t < 160; ++t)
        host.advance_player({.forward = 1, .lift = 1});
    const auto nose = birch::flight_frame(p.flight).forward;
    host.advance_player({.yawDelta = 1.F, .pitchDelta = .3F, .freeLook = true});
    if (p.flight.grounded || p.feet.y < 12.F || !p.freeLook ||
        std::abs(p.yaw - p.flight.heading) < .9F ||
        birch::dot(nose, birch::flight_frame(p.flight).forward) < .999F)
        throw std::runtime_error("Dart free look steered the airframe");
    for (int t = 0; t < 30; ++t)
        host.advance_player({});
    if (p.freeLook || std::abs(p.yaw - p.flight.heading) > .01F)
        throw std::runtime_error("Dart camera failed to recenter");
    p.cruiseHeight = p.flight.position.y = 349.F;
    p.flight.velocity.y = 18.F;
    for (int t = 0; t < 10; ++t)
        host.advance_player({.lift = 1});
    if (p.cruiseHeight != 350.F || p.flight.position.y > 350.F)
        throw std::runtime_error("Dart climb limit");
    for (int t = 0; t < Lurch::boomTicks; ++t) {
        host.advance_player({.lurch = t == 0, .lift = 1});
        if ((!t && !p.lurch.active) || p.cruiseHeight != 350.F || p.flight.position.y > 350.F)
            throw std::runtime_error("Dart boom ceiling");
    }
    host.exchange(seat);
    host.remove_member(1);
    host.entities_.drainFacts(host.facts_);
}
