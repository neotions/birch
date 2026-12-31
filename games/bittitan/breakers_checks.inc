// Deterministic objective boundaries use real motors and normal hold inputs.
// Park the other controllers for these cases, then restore bot orders on replay.
void check_breakers() {
    using M = DominationMatch;
    Arena arena(Arena::Layout::breakers);
    Game game(arena, Chassis::pilot);
    auto &m = game.match_;
    auto &d = m.bombs;
    auto &me = m.roster[1];
    using breakers::at;
    require(arena.inside(at(140, 53), 1.F) && !arena.inside(at(170, 53), 0) &&
                arena.inside(at(294, 245), 1.F) && !arena.inside(at(294, 172), 0),
            "The north road and east range follow the surveyed boundary");
    const auto top = [&](float u, float v) {
        const auto hit = arena.physics().raycast(at(u, v, 32.F), {0, -40.F, 0});
        require(bool(hit), "Survey point has a collision surface");
        return hit->position.y;
    };
    require(top(90, 165) > 3.F && top(111, 237) > 3.F && top(86, 236) < .2F &&
                top(146, 145) > 9.F && std::abs(top(149, 170) - 2.1F) < .02F && top(174, 194) > 10.F,
            "Bent office, two-storey L, open road and tower collision");
    for (const auto p : {at(140, 55), at(125, 113.5F), at(126, 202), at(125, 257.5F),
                         at(194.5F, 272), at(283, 250)}) {
        const auto ray = arena.physics().raycast({p.x, 25, p.z}, {0, -40, 0});
        require(ray && std::abs(ray->position.y - arena.ground(p.x, p.z)) < .02F,
                "Graded road collision follows the sampled triangle");
    }
    require(top(140, 55) > 7.9F && top(126, 202) < -1.2F && top(283, 250) < -3.3F,
            "North ridge, cut through center and lower target range");
    breakers::Routes roads;
    roads.build(arena.physics(), false);
    for (int team : {0, 1})
        for (int site : {0, 1, 2}) {
            const auto spawn = breakers::spawn(team, 2);
            const auto next = roads.steer(arena.physics(), spawn, site, false);
            require(next != breakers::sites[site] && breakers::Routes::clear(arena.physics(), spawn, next, false),
                    "Both spawns have a route to every site");
        }
    require(m.demolition() && m.live() && m.ground_only() && !m.pilot_only() &&
                m.active_seats() == 12 && game.squad_.size() == 12 && m.grunts() == 0 &&
                game.drones().empty() && me.human && !m.online,
            "Breakers solo roster");
    const auto park = [&] {
        for (int id = 2; id <= m.active_seats(); ++id)
            m.roster[id].human = true;
    };
    const auto place = [&](int id, int site) {
        game.spawn_actor(id, Chassis::pilot, breakers::sites[site] + Vec3{0, .12F, 0});
    };
    const auto wait = [&](int ticks, bool work = false) {
        for (int t = 0; t < ticks; ++t)
            game.step({.interact = work});
    };
    park();
    // Walk uphill from the road to the hangar and back without jumping.
    game.spawn_actor(1, Chassis::pilot, breakers::on_ground(125, 243, .12F));
    auto &walker = game.squad_.at(1).player;
    walker.yaw = std::numbers::pi_v<float>;
    for (int i = 0; i < 240 && walker.feet.z < at(125, 268).z; ++i)
        game.step({.forward = 1.F});
    const float crest = walker.feet.y;
    require(crest > 3.5F && walker.feet.z >= at(125, 268).z, "Pilot climbs south grade");
    walker.yaw = 0.F;
    for (int i = 0; i < 240 && walker.feet.z > at(125, 243).z; ++i)
        game.step({.forward = 1.F});
    require(walker.feet.y < .3F && walker.feet.z <= at(125, 243).z, "Pilot descends south grade");
    std::cout << "South road motor crest " << crest << " m, return " << walker.feet.y << " m\n";
    place(1, 0);
    wait(20, true);
    require(d.sites[0].hold == 20 && !me.meter, "Hold to plant");
    game.step({});
    require(!d.sites[0].hold && !d.armed(), "Released plant cancels");
    place(3, 1);
    for (int t = 0; t < breakers::plantTicks; ++t) {
        auto &ally = game.squad_.at(3);
        ally.idle = 0;
        ally.input.interact = true;
        game.step({.interact = true});
    }
    require(d.sites[0].fuse == breakers::fuseTicks && d.sites[1].fuse == breakers::fuseTicks &&
                me.meter == 5 && m.roster[3].meter == 5 && m.score[0] == 0,
            "Two independent plants, five points each");
    const int paused = d.remaining;
    wait(12, true);
    require(d.remaining == paused && d.sites[0].fuse == breakers::fuseTicks - 12 &&
                me.meter == 5, "Armed clock and no repeated award");
    d.sites[1].fuse = 1;
    game.step({});
    require(d.sites[1].destroyed && d.remaining == paused + breakers::bonusTicks,
            "First detonation grants extra time once");
    d.sites[0].fuse = 1;
    game.step({});
    require(m.score[0] == 1 && d.intermission && !me.meter, "Second detonation and lethal blast");
    wait(breakers::intermissionTicks);
    require(m.live() && m.score[0] == 1 && d.attacker == 1 && game.player().feet.z < 0 &&
                !d.armed(), "Teams swap, sites reset");
    park();
    place(1, 1);
    wait(2, true);
    require(!d.sites[1].user, "Defender cannot plant");
    d.sites[1].team = 1;
    d.sites[1].fuse = breakers::defuseTicks + 1;
    wait(breakers::defuseTicks, true);
    require(!d.armed() && !d.sites[1].destroyed && me.meter == 5 && m.live(),
            "Defuse before zero awards five and resumes the round");
    game.grant_points(1, 2, 5);
    game.grant_points(1, 4, 5);
    require(me.meter == 15 && !me.can_call() && m.score[0] == 1, "No early Titan or kill victory");
    auto &pilot = game.squad_.at(1);
    game.entities_.changeHealth(pilot.entity, -pilot.player.armor);
    pilot.player.armor = 0;
    game.step({});
    require(!me.meter && me.respawn, "Death clears the current streak");
    wait(M::respawnTicks);
    require(game.player().armor > 0 && !me.meter && me.points >= 15, "New life retains total points");
    for (int id : {2, 4, 6, 8})
        game.grant_points(1, id, 5);
    require(me.can_call(), "20 points in one life unlock a Titan");
    game.step({.callDrop = true}, int(Chassis::aircraft));
    require(me.can_call() && !me.owns(), "Rejected aircraft keeps the streak");
    game.step({.callDrop = true}, int(Chassis::viper));
    require(me.can_call() && !me.owns(), "Drone-equipped Titan excluded");
    game.spawn_actor(1, Chassis::pilot, breakers::on_ground(122, 104, .12F));
    pilot.player.yaw = 0;
    pilot.player.pitch = -.24F;
    game.step({.callDrop = true}, int(Chassis::medium));
    require(me.drop && me.owns() && !me.meter, "Streak spent on a legal ground drop");
    wait(me.drop);
    require(game.allies_.contains(M::seats + 1), "Parked Titan appears locally");
    // The fuse wins a same-tick race.
    place(1, 0);
    d.sites[0].team = 1;
    d.sites[0].fuse = breakers::defuseTicks;
    wait(breakers::defuseTicks, true);
    require(d.sites[0].destroyed, "Defuse must beat the fuse");
    d.sites[1].fuse = 1;
    d.sites[1].team = 1;
    game.step({});
    wait(breakers::intermissionTicks);
    require(d.overtime() && !d.active(0) && !d.active(1) && d.active(2) &&
                d.can_use(2, 0) && d.can_use(2, 1) && !me.owns(), "Neutral tiebreaker");
    park();
    place(1, 2);
    wait(breakers::plantTicks, true);
    require(d.sites[2].team == 0 && d.can_use(2, 1) && !d.can_use(2, 0), "Neutral plant");
    d.sites[2].fuse = 1;
    game.step({});
    wait(breakers::intermissionTicks);
    require(m.results() && m.winner == 0 && m.score[0] == 2 && m.score[1] == 1, "2-1 win");
    game.step({.restart = true});
    require(m.live() && !m.score[0] && !m.score[1] && d.attacker == 0, "Replay");
    bool reached = false;
    for (int t = 0; t < 20 * 60 && !reached; ++t) {
        game.step({});
        reached = d.sites[0].user || d.sites[1].user;
    }
    if (!reached)
        for (const auto &[id, slot] : game.squad_)
            std::cerr << "Bot route " << id << " x=" << slot.player.feet.x
                      << " z=" << slot.player.feet.z << " hp=" << slot.player.armor << '\n';
    require(reached && game.drones().empty() && !m.grunts(), "Bot attack routes reach a station");
    d.remaining = 1;
    game.step({});
    require(d.roundWinner == 1 && m.score[1] == 1, "A hold alone cannot stop the clock");
    wait(breakers::intermissionTicks);
    d.remaining = 1;
    game.step({});
    wait(breakers::intermissionTicks);
    require(d.overtime(), "Defending twice leads to neutral overtime");
    d.remaining = 1;
    game.step({});
    require(m.results() && m.winner == -1 && m.score[0] == 1 && m.score[1] == 1, "Overtime draw");
    std::cout << "PASS Breakers 6v6, two sites, side swap, overtime, Titan streak and bot routes\n";
}
