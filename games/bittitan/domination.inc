// The controller lives in slots 1..seats. A parked walker uses id + seats.
// Mounted pilots retain their own entity, health, clips and traversal state.
using Match = DominationMatch;
bool Game::domination() const {
    return arena_->domination();
}

void Game::retire_actor(int id) {
    const auto it = squad_.find(id);
    if (it == squad_.end())
        return;
    if (entities_.alive(it->second.entity))
        entities_.destroy(it->second.entity);
    squad_.erase(it);
}
float Game::pilot_heading(int id, Vec3 feet) const {
    if (arena_->breakers()) {
        const auto approach = feet.z > 0 ? breakers::at(127, 239) : breakers::at(136, 112);
        return std::atan2(approach.x - feet.x, feet.z - approach.z);
    }
    const float side = Match::team(id) ? 1.F : -1.F;
    if (arena_->olympus() && id >= 1 && id <= Match::seats &&
        length(feet - olympus::spawn(id)) < 1.F) {
        const float lane = olympus::approaches[olympus::assignment(id)].lane;
        return std::atan2(-side * 7.F, feet.z - lane);
    }
    if (arena_->fissure() && std::abs(feet.x) > 250 && std::abs(feet.z) < 10) {
        // Face the nearer opening around the blast screen on the center spawn pads.
        const float offset = std::atan2(12.F - std::abs(feet.z), std::abs(feet.x) - 250.F);
        return -side * (flight::halfPi + std::copysign(offset, feet.z));
    }
    if (arena_->uplink()) {
        // Respawns may use the far compound when the home side is occupied.
        const float inward = feet.x < 0.F ? 1.F : -1.F;
        const float turn = std::abs(feet.z) < 9.F ? .72F : std::abs(feet.z) < 19.F ? -.45F : 0.F;
        return inward * (flight::halfPi + (feet.z < 0.F ? -turn : turn));
    }
    if (arena_->heavenfall() && std::abs(feet.x) > 130)
        return -side * (flight::halfPi + std::copysign(.65F, std::remainder(feet.z, 68.F)));
    return -side * flight::halfPi;
}

void Game::spawn_actor(int id, Chassis type, Vec3 feet) {
    if (id <= Match::seats)
        flankLegs_[id] = 0;
    if (bots_.empty())
        bots_.resize(Match::lastActor + 1);
    bots_[id] = {};
    auto &slot = squad_[id];
    if (entities_.alive(slot.entity))
        entities_.destroy(slot.entity);
    slot = {};
    exchange(slot);
    try {
        reset_player(type, feet);
    } catch (const std::invalid_argument &e) {
        throw std::invalid_argument("Domination actor " + std::to_string(id) + " at " +
            std::to_string(feet.x) + ", " + std::to_string(feet.y) + ", " +
            std::to_string(feet.z) + " - " + e.what());
    }
    auto &p = player_;
    const int team = Match::team(id);
    const float side = team ? 1.F : -1.F;
    p.actor = id;
    p.yaw = p.hullYaw = type == Chassis::pilot ? pilot_heading(id, feet) : -side * flight::halfPi;
    if (Match::grunt(id)) {
        p.callsign = "Grunt";
        auto &move = gruntMoves_[id - Match::parkedLast - 1];
        move = {};
        // Each life has its own reaction time, including a replacement wave.
        move.depart = tick_ + (id * 23 + tick_ / 7) % 53;
        p.ammo = p.magazine();
        entities_.changeHealth(pilot_, 80.F - p.armor);
        p.armor = 80;
    } else {
        auto &seat = match_.roster[Match::owner(id)];
        p.callsign = seat.name;
        if (type == Chassis::pilot) {
            abilities_[Match::owner(id)].activeUntil = 0;
            pilotSpawns_[Match::owner(id)] = {p.feet, tick_};
            seat.current = seat.next;
            p.selected = seat.current.primary;
            p.ammo = p.clips[p.selected];
        }
    }
    if (is_aircraft(type)) {
        p.airborne = true;
        p.flight.grounded = false;
        if (type == Chassis::goliath) {
            p.orbit = true;
            p.orbitSide = 1;
            p.orbitCenter = arena_->fissure() ? fissure::orbitCenter : Vec3{};
            p.flight.heading = downtown_heading(id, match_.elapsed);
            p.flight.position = downtown_position(p.flight.heading, p.orbitCenter);
            p.yaw = flight::orbit_bearing(p);
            p.pitch = -std::atan2(flight::gunshipEntry, flight::orbitRadius);
            p.cruiseSpeed = flight::goliath.throttle;
        } else {
            p.flight.heading = p.yaw;
            const float row = float((id - 1) / 2) - (Match::seats / 2 - 1) * .5F;
            if (arena_->fissure()) {
                p.flight.heading = p.yaw = 0.F;
                p.flight.position = {side * 220.F, 285.F, 145.F + row * 16.F};
            } else {
                p.flight.position = {side * ((arena_->downtown() || arena_->eden()) ? 240.F : 282.F),
                                     254.F, row * 30.F};
            }
            p.cruiseSpeed = 54.F;
        }
        p.cruiseHeight = p.flight.position.y;
        p.velocity = p.flight.velocity = look(p.flight.heading) * p.cruiseSpeed;
        p.feet = p.flight.position - Vec3{0, 1.1F, 0};
        entities_.setPosition(pilot_, p.feet);
    }
    exchange(slot);
}

#include "grunt_packs.inc"

Vec3 Game::home_pad(int id) const {
    if (match_.demolition()) {
        const auto &d = match_.bombs;
        const int side = d.overtime() ? Match::team(id) : int(Match::team(id) != d.attacker);
        // Face the gap between the office and freight stack on the opening run.
        constexpr std::array pads{2, 1, 0, 5, 4, 3};
        return breakers::spawn(side, pads[(id - 1) / 2]);
    }
    const float side = Match::team(id) ? 1.F : -1.F;
    if (arena_->uplink()) {
        const int myTeam = Match::team(id);
        auto best = uplink::spawn(id);
        if (!match_.live())
            return best;
        float bestRisk = std::numeric_limits<float>::max();
        for (int sidePass = 0; sidePass < 2; ++sidePass) {
            const int padTeam = sidePass == 0 ? myTeam : (1 - myTeam);
            for (int k = 0; k < 8; ++k) {
                const auto pad = uplink::spawn_pad(padTeam, (k + id) & 7);
                float risk = sidePass ? 18.F : 0.F;
                for (const auto &[actor, slot] : squad_) {
                    const auto &p = slot.player;
                    if (p.armor <= 0 || actor == unsigned(id))
                        continue;
                    const float distance = length(p.feet - pad);
                    if (distance < 4.2F)
                        risk += 1000.F;
                    if (Match::team(int(actor)) == myTeam)
                        continue;
                    risk += std::max(0.F, 34.F - distance) * 1.4F;
                    const auto eye = raised(p.feet, frame(p.chassis).height * .84F);
                    if (!arena_->physics().raycast(eye, raised(pad, 1.F) - eye))
                        risk += 140.F;
                }
                if (risk < bestRisk) {
                    best = pad;
                    bestRisk = risk;
                }
                if (risk == 0.F)
                    return best;
            }
        }
        return best;
    }
    if (arena_->olympus())
        return olympus::spawn(id);
    if (arena_->heavenfall()) {
        // Preserve starting lanes, but relocate a respawn when the bay is occupied
        // or an enemy can see through either of its entrances.
        auto best = orbital::spawn(id);
        if (!match_.live())
            return best;
        float bestRisk = std::numeric_limits<float>::max();
        for (int n = 0; n < match_.active_seats() / 2; ++n) {
            const auto pad = orbital::spawn(1 + (id - 1 + n * 2) % match_.active_seats());
            float risk = 0;
            for (const auto &[actor, slot] : squad_) {
                const auto &p = slot.player;
                if (p.armor <= 0 || actor == unsigned(id))
                    continue;
                const float distance = length(p.feet - pad);
                if (distance < 5)
                    risk += 1000;
                if (Match::team(int(actor)) == Match::team(id))
                    continue;
                risk += std::max(0.F, 36.F - distance);
                const auto eye = raised(p.feet, frame(p.chassis).height * .84F);
                if (!arena_->physics().raycast(eye, raised(pad, 1.F) - eye))
                    risk += 100;
            }
            if (risk < bestRisk) {
                best = pad;
                bestRisk = risk;
            }
            if (!risk)
                break;
        }
        return best;
    }
    if (arena_->fissure())
        return fissure::spawn_pad(Match::grunt(id) ? id - Match::parkedLast : id, Match::grunt(id));
    if (arena_->eden()) {
        const int n = Match::grunt(id) ? (id - Match::parkedLast - 1) / 2 : (id - 1) / 2;
        return {side * (Match::grunt(id) ? 324.F + float(n / 6) * 4 : 386.F + float(n / 4) * 5),
                28.12F, Match::grunt(id) ? float(n % 6 - 3) * 6 : float(n % 4) * 8 - 12};
    }
    if (Match::grunt(id)) {
        const int squad = pack_index(id) / 2;
        const int role = squad % 6;
        // Leave a clear central route for the home squad. The other squads
        // start on the shoulders of the valley or at separate city junctions.
        constexpr std::array<float, 6> valleyZ{0, -260, -21, 260, 21, -239};
        constexpr std::array<float, 6> streetZ{0, -city_layout::canalZ, -33, city_layout::canalZ,
                                               42, -city_layout::spacing};
        const bool valley = arena_->mountain();
        const float row = valley ? valleyZ[role] : streetZ[role];
        const float x = valley ? 320.F : role == 0 || role == 1 ? 219.F : 2.F * Match::spacing;
        // A second echelon uses the same six clear lanes, behind the first.
        Vec3 at = Vec3{side * (x + 4.F * float(squad / 6)), 0, row} + staging_offset(id, side);
        at.y = arena_->ground(at.x, at.z) + .12F;
        return at;
    }
    if (arena_->mountain()) {
        const int rank = (id - 1) / 2;
        const int wing = rank % 3;
        const int slot = rank / 3;
        const float px = side * (330.F + float(slot) * 4.F);
        const float pz = wing == 0   ? (slot == 0 ? 0.F : (slot == 1 ? -4.F : (slot == 2 ? 4.F : -8.F)))
                         : wing == 1 ? -260.F + float(slot - 1) * 4.F
                                     : 260.F + float(slot - 1) * 4.F;
        return {px, arena_->ground(px, pz) + .12F, pz};
    }
    const int rank = (id - 1) / 2;
    const int wing = rank % 3;
    const int slot = rank / 3;
    const float px = side * (324.F * city_layout::scale + float(slot) * 4.F);
    const float pz = wing == 0   ? (slot == 0 ? 0.F : (slot == 1 ? -4.F : (slot == 2 ? 4.F : -8.F)))
                     : wing == 1 ? -2.F * Match::spacing + float(slot - 1) * 4.F
                                 : city_layout::canalZ + (slot - 1.5F) * 3.F;
    return {px, Arena::downtown_ground(px, pz) + .12F, pz};
}
#include "pilot_spawn.inc"

void Game::replace_seat(int id, std::string name, std::optional<Loadout> kit,
                        std::optional<Vec3> pad) {
    for (auto &t : transports_)
        t.damage[id] = 0;
    for (auto &c : convoys_)
        c.mule.damage[id] = 0;
    auto &s = match_.roster[id];
    clear_hero(id);
    ++seatGeneration_[id];
    s = {};
    s.human = !name.empty();
    s.ready = !s.human || kit.has_value();
    if (kit)
        s.next = *kit;
    s.name = s.human ? name : "CPU " + std::to_string(id);
    if (!s.human)
        s.next = {PilotClass::primarySlots[((id - 1) / 2) % 5], id % 3 ? 5 : chargeRifleSlot,
                  PilotClass::fragSlot, Hero(((id - 1) / 2) % int(Hero::count))};
    retire_actor(id + Match::seats);
    if (entities_.alive(passengers_[id].entity))
        entities_.destroy(passengers_[id].entity);
    passengers_[id] = {};
    if (assault_)
        assault_spawn(id, Chassis::pilot);
    else
        spawn_actor(id, Chassis::pilot, pad ? *pad : home_pad(id));
}
int Game::switch_team(int id) {
    const int target = match_.opposite_seat(id);
    if (!match_.live() || !target)
        return id;
    const auto old = match_.roster[id];
    if (!old.human || !old.ready || old.disconnected || old.awaitingMap || old.spawn.descent)
        return id;

    // Both bodies get fresh entity generations. Delayed input and parked
    // vehicles from either seat must never transfer to the new pilot.
    const auto charge = abilities_[id];
    replace_seat(id, {});
    replace_seat(target, old.name, old.next);
    abilities_[target] = {charge.readyAt, charge.recharge};
    auto &seat = match_.roster[target];
    if (!old.spawn.joining()) {
        seat.kills = old.kills;
        seat.deaths = old.deaths;
        seat.captures = old.captures;
        seat.points = old.points;
        seat.meter = old.meter;
        seat.respawn = old.respawn;
    }
    // Use the destination team's normal spawn flow, including any remaining
    // wait. A team change itself never counts as a kill or death.
    if (!match_.deathmatch || seat.respawn) {
        auto &body = squad_.at(target);
        entities_.changeHealth(body.entity, -body.player.armor);
        body.player.armor = 0;
        if (!match_.deathmatch)
            seat.spawn.kind = Match::Spawn::Kind::respawn;
    }
    return target;
}

void Game::start_match() {
    const auto previous = std::move(match_);
    const auto clock = tick_;
    restart(Chassis::pilot);
    tick_ = clock;
    if (arena_->olympus()) {
        if (!hoists_)
            hoists_ = std::make_unique<std::array<olympus::Hoist, 2>>();
        for (int i = 0; i < 2; ++i)
            (*hoists_)[i].sync(arena_->physics(), olympus::Car(tick_, i));
    }
    match_ = {};
    match_.online = previous.online;
    match_.round = previous.round + 1;
    match_.featured = previous.featured;
    match_.deathmatch = arena_->heavenfall() || arena_->uplink() ||
                        (previous.featured && previous.results() && !previous.deathmatch);
    match_.map = arena_->uplink()       ? Match::Map::uplink
                 : arena_->olympus()    ? Match::Map::olympus
                 : arena_->heavenfall() ? Match::Map::heavenfall
                 : arena_->fissure()    ? Match::Map::fissure
                 : arena_->eden()       ? Match::Map::eden
                 : arena_->mountain()   ? Match::Map::mountain
                                        : Match::Map::downtown;
    passengers_ = {};
    airPresence_ = {};
    packs_ = {};
    transports_ = {};
    bots_.clear();
    pilotAdvice_ = {};
    pilotMetrics_ = {};
    if (arena_->uplink()) {
        std::random_device rd;
        harborTime = (rd() & 1U) ? HarborTime::night : HarborTime::day;
    } else {
        harborTime = HarborTime::day;
    }
    for (int id = 1; id <= match_.active_seats(); ++id) {
        const auto &old = previous.roster[id];
        replace_seat(id, old.human ? old.name : "",
                     old.human && old.ready ? std::optional{old.next} : std::nullopt);
        match_.roster[id].disconnected = old.disconnected;
        match_.roster[id].awaitingMap =
            previous.results() && old.human && old.ready && previous.online;
    }
    if (match_.ground_only())
        return;
    for (int id = Match::parkedLast + 1; id <= Match::lastActor; ++id)
        spawn_actor(id, Chassis::pilot, home_pad(id));
    direct_packs();
    populate_drones();
}
void Game::rotate_match() {
    const auto nextMap = match_.upcoming_map();
    if (auto *next = domArenas_[static_cast<size_t>(nextMap)])
        set_arena(*next);
    start_match();
    match_.stage = Match::Stage::opening;
    match_.remaining = Match::openingTicks;
}
void Game::grant_points(int id, int victim, int value, WeaponId weapon, Chassis destroyed) {
    if (victim && !Match::grunt(victim)) {
        std::move_backward(match_.feed.begin(), match_.feed.end() - 1, match_.feed.end());
        match_.feed.front() = {id, victim, value, tick_, weapon, destroyed};
    }
    if (Match::grunt(id))
        return;
    auto &s = match_.roster[Match::owner(id)];
    // Drone feed IDs identify a type, so two drones can share one ID on a tick.
    const int target = victim <= Match::lastActor ? victim : 0;
    Award award{value, tick_, victim ? s.chain.record(tick_, target) : 0};
    award.source = !victim ? AwardSource::capture
                   : Match::grunt(victim) ? AwardSource::grunt
                   : victim == Match::pistonKill ? AwardSource::piston
                   : victim > Match::lastActor ? AwardSource::drone
                   : value == 10 ? AwardSource::titan
                                 : AwardSource::pilot;
    if (collectCareer_ && s.human && s.ready && !s.disconnected && !s.spawn.joining() &&
        !s.awaitingMap && match_.live() && (value >= 5 || Match::grunt(victim))) {
        int gun = -1;
        if (weapon != WeaponId::none)
            for (int n = 0; n < pilotSlots; ++n)
                if (pilot_gun(n).shot.id == weapon) {
                    gun = n;
                    break;
                }
        const int kind = !victim ? 0 : value == 10 ? 2 : value == 5 ? 1 : 3;
        careerEvents_.push_back({Match::owner(id), gun, kind});
        // Official actionXP in internal/accounts/career.go, before account milestones.
        constexpr std::array baseXP{200, 100, 250, 25};
        award.baseXP = baseXP[kind];
    }
    // Match points belong to the seat, even when the pilot changes bodies.
    if (victim && match_.deathmatch && !match_.demolition() && match_.live())
        match_.score[Match::team(id)] += value;
    s.points += value;
    record_award(s.awards, award);
    if (victim)
        ++s.kills;
    else
        ++s.captures;
    if (!match_.pilot_only() && !s.owns() && id <= Match::seats &&
        !(match_.demolition() && s.respawn))
        s.meter = std::min(Match::cost, s.meter + value);
}
bool Game::in_capture_ring(const Player &p, int k) const {
    if (p.armor <= 0 || p.critical || is_aircraft(p.chassis))
        return false;
    const auto d = p.feet - match_.flag_pos(k);
    if (d.x * d.x + d.z * d.z > 144.F)
        return false;
    return arena_->mountain() ? std::abs(p.feet.y - arena_->ground(p.feet.x, p.feet.z)) <= 4.F
                              : std::abs(d.y) <= 3.F;
}

void Game::capture_flags() {
    count_air();
    for (int k = 0; k < Match::flagCount; ++k) {
        auto &f = match_.flags[k];
        std::array<int, 2> strength{}, infantry{};
        std::array<bool, Match::seats + 1> present{};
        for (const auto &[actor, slot] : squad_) {
            const int id = int(actor);
            const auto &p = slot.player;
            if (Match::parked(id) || !in_capture_ring(p, k))
                continue;
            const int t = Match::team(id);
            if (Match::grunt(id))
                ++infantry[t];
            else {
                strength[t] += p.chassis == Chassis::pilot ? 5 : 10;
                present[id] = true;
            }
        }
        if (f.step(strength[0] + std::min(4, infantry[0]), strength[1] + std::min(4, infantry[1])))
            for (int id = 1; id <= match_.active_seats(); ++id)
                if (present[id] && Match::team(id) == f.owner) {
                    grant_points(id, 0, 5);
                }
    }
    if (match_.elapsed % 300 == 0)
        match_.score_tick();
}

std::optional<Vec3> Game::drop_site(Chassis type, const Player &p) const {
    if (arena_->uplink() || (arena_->eden() && eden::tunnel(p.feet)))
        return {};
    const auto origin = raised(p.feet, 1.5F);
    const auto aim = look(p.yaw, p.pitch);
    auto hit = arena_->physics().raycast(origin, aim * 95.F);
    Vec3 base = hit ? hit->position : p.feet + look(p.yaw) * 18.F;
    if (hit && hit->normal.y < (arena_->mountain() ? .75F : .85F))
        return {};
    const float r = frame(type).radius + .65F;
    const float minNormal = arena_->mountain() ? .78F : .92F;
    for (int n = 0; n <= 16; ++n) {
        auto at = base + look(float(n) * .78539816F) * (n == 0 ? 0.F : n <= 8 ? 1.F : 2.F);
        if (!arena_->inside(at, r) ||
            (arena_->eden() && (std::max(std::abs(at.x), std::abs(at.z)) >= eden::groundLimit - r ||
                                eden::radial(at) < 1.F)))
            continue;
        if (assault_) {
            // Aim at the actual deck, not the heightfield below it. The whole
            // descent must stay outside ceilings and moving equipment.
            const auto floor = arena_->physics().raycast(raised(at, 3.F), {0, -12.F, 0});
            if (!floor || floor->normal.y < minNormal ||
                (hit && std::abs(floor->position.y - hit->position.y) > 1.F))
                continue;
            at = floor->position;
            if (!assault_->clear_drop(at, r) ||
                arena_->physics().sweep_sphere(raised(at, 240.F + frame(type).height),
                                               raised(at, r + .12F), r))
                continue;
        } else if (arena_->olympus()) {
            const auto floor = arena_->physics().raycast(raised(at, 3.F), {0, -9.F, 0});
            if (!floor || floor->normal.y < minNormal || floor->position.y < 559.F)
                continue;
            at = floor->position;
            if (arena_->physics().sweep_sphere(raised(at, orbital::dropHeight + frame(type).height),
                                               raised(at, r + .12F), r))
                continue;
        } else if (arena_->fissure()) {
            if (!fissure::in_bounds(at, r, false))
                continue;
            const float probeTop = (hit ? base.y : p.feet.y) + 3.5F;
            auto ground = arena_->physics().raycast({at.x, probeTop, at.z}, {0, -14.F, 0});
            if (!ground || ground->normal.y < minNormal || ground->position.y < 3.F)
                continue;
            at = ground->position;
            const float release = std::max(180.F, 420.F - at.y);
            if (arena_->physics().sweep_sphere(raised(at, release), raised(at, r + .12F), r))
                continue;
        } else {
            const float expected = arena_->ground(at.x, at.z);
            const float probeTop = std::max(p.feet.y, expected) + 3.5F;
            auto ground = arena_->physics().raycast({at.x, probeTop, at.z}, {0, -450, 0});
            if (!ground || ground->normal.y < minNormal ||
                std::abs(ground->position.y - expected) > (arena_->breakers() ? .2F : 1.8F))
                continue;
            at = ground->position;
            // In the station walkers descend from local gantries. Sweep the full body
            // from its release height and reject sites under low bridges and balconies.
            const float release =
                arena_->heavenfall() ? orbital::dropHeight + frame(type).height - r + .12F : 300.F;
            if (arena_->physics().sweep_sphere(raised(at, release), raised(at, r + .12F), r))
                continue;
        }
        const auto blocks = [&](const Player &other) {
            const float distance = r + frame(other.chassis).radius;
            if (other.chassis != Chassis::pilot && !p.friendly(other))
                return false;
            return other.armor > 0 && !is_aircraft(other.chassis) &&
                   lengthSquared(horizontal(other.feet - at)) < distance * distance;
        };
        bool clear = !blocks(p);
        for (const auto &[key, other] : squad_)
            if (blocks(other.player))
                clear = false;
        if (!assault_ && !arena_->breakers())
            for (const auto &[key, other] : allies_)
                if (blocks(other))
                    clear = false;
        for (const auto &unit : defenders_)
            if (unit.unit == Unit::rifleman && unit.health > 0 &&
                lengthSquared(horizontal(unit.feet - at)) < (r + unit.radius) * (r + unit.radius))
                clear = false;
        int ownSeat = match_.local;
        if (arena_->roam() && p.harborOwner && squad_.contains(p.harborOwner))
            ownSeat = int(squad_.at(p.harborOwner).pad) + 1;
        for (const auto &s : match_.roster)
            if ((!arena_->roam() || &s != &match_.roster[ownSeat]) && s.drop &&
                lengthSquared(horizontal(s.landing - at)) < 36.F)
                clear = false;
        if (clear)
            return raised(at, .12F);
    }
    return {};
}
void Game::board(int id) {
    bots_[id] = {};
    auto &s = match_.roster[id];
    auto &slot = squad_.at(id);
    abilities_[id].activeUntil = 0;
    slot.player.cloakTicks = slot.player.burnUntil = 0;
    passengers_[id] = std::move(slot);
    passengers_[id].player.hook = {};
    passengers_[id].player.beamCharge = 0;
    if (is_aircraft(s.vehicle)) {
        slot = {};
        spawn_actor(id, s.vehicle, {});
    } else {
        slot = std::move(squad_.at(id + Match::seats));
        squad_.erase(id + Match::seats);
        slot.player.actor = id;
        slot.player.dome = 0;
        slot.player.parked = false;
    }
    auto &mounted = squad_.at(id);
    mounted.input = {};
    mounted.deployment = -1;
    mounted.cues.ability = true;
    s.board = 0;
}
bool Game::dismount(int id, bool eject) {
    auto &s = match_.roster[id];
    auto &slot = squad_.at(id);
    auto &p = slot.player;
    auto &rider = passengers_[id];
    if (!rider.motor)
        return false;
    const auto &spec = frame(p.chassis);
    Vec3 exit{};
    bool found = false;
    for (int i = 0; i < 9 && !found; ++i) {
        if (!eject && !i)
            continue;
        exit =
            !i ? raised(p.feet, spec.height + 1.F)
               : raised(p.feet, .25F) + look(p.yaw + float(i) * .78539816F) * (spec.radius + 1.65F);
        if (arena_->eden())
            exit = eden::landing(exit);
        if (!arena_->inside(exit, .5F) ||
            arena_->physics().sweep_sphere(raised(p.feet, 1.F), raised(exit, 1.F), .45F))
            continue;
        found = rider.motor->teleport(exit);
    }
    if (!found)
        return false;
    bots_[id] = {};
    const auto yaw = p.yaw;
    if (eject) {
        if (p.critical || p.lastStand)
            settle_disable(p, false);
        else if (p.lastAttacker.generation && tick_ - p.attackedAt <= 5 * 60)
            for (const auto &[actor, attacker] : squad_)
                if (attacker.entity == p.lastAttacker) {
                    grant_points(int(actor), id, 10, p.lastAttackWeapon, p.chassis);
                    auto &attackingSlot = squad_.at(actor);
                    exchange(attackingSlot);
                    credit_titan(Player::killCharge, p.lastAttackWeapon);
                    exchange(attackingSlot);
                    break;
                }
        titan_death(p.feet, p.yaw, p.chassis, false, slot.entity);
        entities_.destroy(slot.entity);
        rider.motor->add_impulse({0, 23, 0});
        s.vehicle = Chassis::pilot;
    } else {
        p.actor = id + Match::seats;
        p.parked = true;
        p.cloakTicks = p.muzzleFlash = p.salvoTicks = 0;
        p.ion.vortex = false;
        p.ion.vortexCount = 0;
        p.ion.vortexDamage = 0.F;
        if (p.chassis == Chassis::ion)
            p.coreTicks = 0;
        p.targeting = false;
        p.velocity = {};
        squad_[id + Match::seats] = std::move(slot);
    }
    slot = std::move(rider);
    rider = {};
    slot.player.yaw = yaw;
    slot.player.feet = exit;
    slot.player.velocity = slot.motor->velocity();
    entities_.setPosition(slot.entity, exit);
    slot.input = {};
    slot.deployment = -1;
    s.board = 0;
    return true;
}

void Game::step_control(int id) {
    auto &seat = match_.roster[id];
    auto &slot = squad_.at(id);
    auto &p = slot.player;
    auto &in = slot.input;
    int deploy = std::exchange(slot.deployment, -1);
    seat.rejected = decay(seat.rejected);
    if (seat.drop && !--seat.drop) {
        spawn_actor(id + Match::seats, seat.vehicle, seat.landing);
        auto &w = squad_.at(id + Match::seats).player;
        w.dome = 600;
        w.parked = true;
        burst(seat.landing, gold, 7, Contact::debris);
        sounds_.blast = true;
    }
    auto parked = squad_.find(id + Match::seats);
    if (parked != squad_.end() && parked->second.player.armor <= 0) {
        retire_actor(id + Match::seats);
        seat.vehicle = Chassis::pilot;
        seat.board = 0;
        parked = squad_.end();
    }
    if (parked != squad_.end()) {
        auto &walker = parked->second;
        auto &idle = walker.player;
        idle.damageFlash = decay(idle.damageFlash);
        idle.breakFlash = decay(idle.breakFlash);
        tick_abilities(idle);
        idle.empSlow = decay(idle.empSlow);
        recharge(walker.entity, idle.shields, idle.armor, frame(idle.chassis).armor, false,
                 frame(idle.chassis).shield);
        if (p.armor <= 0)
            idle.reset_core();
        if (idle.reloadTicks && !--idle.reloadTicks)
            idle.ammo = idle.magazine();
    }
    if (p.armor <= 0) {
        abilities_[id].activeUntil = 0;
        p.cloakTicks = p.burnUntil = 0;
        if (arena_->fissure() || arena_->olympus()) {
            p.ridingLift = false;
            p.liftCar = -1;
        }
        p.wreckTicks = decay(p.wreckTicks);
        p.killCamTicks = in.skipCam ? 0 : decay(p.killCamTicks);
        if (seat.spawn.kind == Match::Spawn::Kind::respawn) {
            // Zero means ready to choose, not a second death.
            seat.respawn = decay(seat.respawn);
            if (in.skipCam)
                p.wreckTicks = 0;
            if (seat.disconnected) {
                seat.spawn = {};
                if (!seat.respawn)
                    spawn_actor(id, Chassis::pilot, home_pad(id));
            }
        } else if (!seat.respawn) {
            ++seat.deaths;
            seat.chain = {};
            seat.awards = {};
            seat.respawn = Match::respawnTicks;
            if (assault_) {
                assault_->brains[id].death = tick_;
                seat.respawn = assault_->respawn_delay(Match::team(id));
            } else if (seat.human && seat.ready && !seat.disconnected && !seat.awaitingMap &&
                       !seat.spawn.joining() && !match_.deathmatch) {
                seat.spawn.kind = Match::Spawn::Kind::respawn;
                p.killCamTicks = std::min(p.killCamTicks, Match::deathViewTicks);
            }
            seat.board = 0;
            if (p.chassis != Chassis::pilot) {
                seat.vehicle = Chassis::pilot;
                if (entities_.alive(passengers_[id].entity))
                    entities_.destroy(passengers_[id].entity);
                passengers_[id] = {};
            }
        } else if (!--seat.respawn) {
            if (assault_)
                assault_spawn(id, Chassis::pilot);
            else
                spawn_actor(id, Chassis::pilot, home_pad(id));
        }
        in = {};
        return;
    }
    if (p.lastStand && in.eject && dismount(id, true))
        return;
    if (p.critical) {
        if (in.eject && dismount(id, true))
            return;
        critical_input(slot);
        if (!--p.critical) {
            settle_disable(p, true);
            p.reset_core();
            entities_.changeHealth(slot.entity, -p.armor);
            p.armor = 0;
            if (p.killer.generation)
                p.killCamTicks = is_aircraft(p.chassis) ? 210 - Player::wreckDuration : 210;
            titan_death(p.feet, p.yaw, p.chassis, false, slot.entity);
        }
        return;
    }
    if (p.ridingLift) {
        seat.board = 0;
        return;
    }
    const bool foot = p.chassis == Chassis::pilot;
    if (foot) {
        if (!seat.current.contains(in.weapon))
            in.weapon = -1;
        if (TitanClass{Chassis(deploy)}.valid() && seat.can_call()) {
            const auto type = Chassis(deploy);
            if (match_.pilot_only() || (match_.ground_only() && is_aircraft(type)) ||
                (match_.demolition() && type == Chassis::viper) ||
                (type == Chassis::goliath && !match_.goliath_available())) {
                seat.rejected = 90;
                return;
            }
            if (!is_aircraft(type)) {
                const auto at = drop_site(type, p);
                if (!at) {
                    seat.rejected = 90;
                    return;
                }
                seat.landing = *at;
                seat.drop = 150;
            }
            seat.vehicle = type;
            seat.meter = 0;
            seat.rejected = 0;
            if (is_aircraft(type)) {
                board(id);
                return;
            }
        }
    }
    if (p.ares.transition) {
        seat.board = 0;
        return;
    }
    const bool canBoard =
        foot && !p.throwTicks && parked != squad_.end() && lengthSquared(parked->second.player.feet - p.feet) < 36 &&
        !arena_->physics().raycast(raised(p.feet, 1.F), parked->second.player.feet - p.feet);
    if (!in.interact)
        seat.releaseInteract = false;
    const bool gunship = p.chassis == Chassis::goliath;
    if (in.interact && !seat.releaseInteract &&
        (canBoard || (!foot && p.chassis != Chassis::aircraft))) {
        in.fire = in.focus = in.jump = in.grapple = in.grenade = in.smoke = false;
        in.ability = {};
        in.core = in.flare = in.confirmStrike = in.orbit = false;
        in.cancelStrike = true;
        in.forward = in.right = 0;
        if (++seat.board >= 48) {
            seat.releaseInteract = true;
            if (foot)
                board(id);
            else if (!dismount(id, gunship)) {
                seat.board = 0;
                seat.rejected = 90;
            }
        }
    } else
        seat.board = 0;
}

namespace {
struct PilotEngagement {
    float range;
    int reactionTicks;
    bool automatic;
};
constexpr PilotEngagement pilot_engagement(int weapon) {
    switch (weapon) {
    case 1: // SMG
        return {35.F, pilotProfile.reactionTicks, true};
    case xm64Slot:
        return {45.F, pilotProfile.reactionTicks, true};
    case model2097Slot:
        return {12.F, pilotProfile.reactionTicks, false};
    case f303bSlot:
        return {60.F, pilotProfile.reactionTicks, false};
    case 2: // Sniper
        return {80.F, pilotProfile.sniperReactionTicks, false};
    case 4: // DMR
        return {65.F, pilotProfile.reactionTicks, false};
    case 0: // AR
    case 3: // LMG
    case heavyARSlot:
    case lightARSlot:
        return {55.F, pilotProfile.reactionTicks, true};
    default: // Leave the trigger held for the Charge Rifle's full wind-up.
        return {135.F, pilotProfile.reactionTicks, false};
    }
}

constexpr int pilotMemoryTicks = pilotProfile.memoryTicks;

// Full close-quarters adjustment inside 10 m, ordinary handling by 20 m.
float close_pressure(float distance) {
    return std::clamp((20.F - distance) / 10.F, 0.F, 1.F);
}

bool in_ground_view(Vec3 facing, Vec3 delta) {
    constexpr float halfViewCos = .57357644F; // 55 degrees either side of the sight.
    const auto flat = horizontal(delta);
    return dot(facing, flat) >= halfViewCos * length(flat);
}

// Try both shoulders and a short retreat. Prefer actual cover over a sidestep
// in the open, and stay put if the current position is already screened.
Vec3 pilot_refuge(const Arena &arena, const Player &p, Vec3 source, Vec3 toFlag, bool holding) {
    const auto &world = arena.physics();
    const auto eye = raised(p.feet, 1.5F);
    if (world.raycast(eye, source - eye))
        return p.feet;
    const Vec3 toward = normalized(horizontal(source - eye));
    const Vec3 side = Vec3{-toward.z, 0, toward.x} * ((p.actor & 2) ? -3.F : 3.F);
    const auto chest = raised(p.feet, .95F);
    std::optional<Vec3> fallback;
    for (const Vec3 step : {side - toward, -side - toward, -toward * 2.5F}) {
        if (holding && lengthSquared(toFlag - step) > 11.F * 11.F)
            continue;
        if (world.sweep_sphere(chest, chest + step, frame(Chassis::pilot).radius))
            continue;
        const auto floor = world.raycast(chest + step, {0, -1.7F, 0});
        if (!floor || floor->normal.y < .7F || floor->position.y - p.feet.y > .45F)
            continue;
        const auto peek = raised(floor->position, 1.5F);
        if (world.raycast(peek, source - peek))
            return floor->position;
        if (!fallback)
            fallback = floor->position;
    }
    return fallback.value_or(p.feet);
}
} // namespace

// Stagger full searches, but never let a ground bot track through cover
// between searches. An actor number can outlive the pilot occupying it.
const Player *Game::bot_target(int id, Vec3 eye) {
    const auto &p = squad_.at(id).player;
    auto &target = bots_[id].target;
    const bool grunt = Match::grunt(id);
    const bool air = is_aircraft(p.chassis);
    const bool ship = p.chassis == Chassis::goliath;
    const auto facing = look(p.yaw);
    const auto &hit = p.incoming.front();
    if (!air && hit.visible(tick_) && !in_ground_view(facing, hit.direction)) {
        target = {};
        return nullptr;
    }
    float best = ship                         ? 496.F
                 : air                        ? 350.F
                 : grunt                      ? 48.F
                 : p.chassis == Chassis::lynx ? 465.F
                                              : 135.F;
    const auto visible = [&](const Player &e) {
        if (e.armor <= 0 || p.friendly(e) || (grunt && e.chassis != Chassis::pilot) ||
            (ship && Match::parked(e.actor)))
            return false;
        const bool scanned = p.chassis == Chassis::lynx && p.scanTicks &&
                             lengthSquared(e.feet - p.feet) <= 250.F * 250.F;
        if (e.cloakTicks && !p.thermalTicks && !scanned && !reveal_time(id, e.actor))
            return false;
        const auto delta = raised(e.feet, frame(e.chassis).height * .56F) - eye;
        const float d = length(delta);
        if (d >= best || (!air && !in_ground_view(facing, delta)))
            return false;
        if (p.chassis == Chassis::lynx && !is_aircraft(e.chassis) && !scanned && d >= 135.F)
            return false;
        if (!grunt && p.chassis == Chassis::pilot) {
            const auto &kit = match_.roster[id].current;
            const int weapon = e.chassis == Chassis::pilot ? kit.primary : kit.anti;
            if (d > pilot_engagement(weapon).range)
                return false;
        }
        if (ship &&
            dot(normalized(horizontal(delta)), look(p.flight.heading + flight::halfPi)) < .44F)
            return false;
        if ((arena_->eden() && eden::curtain(eye, eye + delta) <= 1) ||
            smoke_obscures(eye, delta) || arena_->physics().raycast(eye, delta))
            return false;
        best = d;
        return true;
    };
    if ((tick_ + id) % 12 == 0) {
        const SquadMember *nearest = nullptr;
        for (const auto &[key, enemy] : squad_)
            if (visible(enemy.player))
                nearest = &enemy;
        const PilotDouble *projection = nullptr;
        for (const auto &[key, copy] : doubles_)
            if (visible(copy.body))
                projection = &copy;
        if (projection) {
            const auto &copy = projection->body;
            const birch::EntityHandle life{unsigned(copy.actor), unsigned(projection->born + 1)};
            if (target.searching || target.actor != copy.actor || target.entity != life)
                target = {copy.actor, tick_, life};
            return &copy;
        }
        if (nearest) {
            if (target.searching || nearest->entity != target.entity ||
                nearest->player.actor != target.actor)
                target = {nearest->player.actor, tick_, nearest->entity};
            return &nearest->player;
        }
    } else if (target.actor && !target.searching) {
        if (const auto *e = contact(target.actor, target.entity); e && visible(*e))
            return e;
    }
    // A pulse can turn a pilot toward a contact behind cover. Only a normal
    // line-of-sight search above can start tracking it or open fire.
    if (!grunt && p.chassis == Chassis::pilot && p.jamUntil <= tick_) {
        float closest = std::numeric_limits<float>::max();
        for (const auto &s : scans_[id]) {
            const auto *e = contact(s.target, s.subject);
            if (!e || s.until <= tick_)
                continue;
            const auto center = raised(e->feet, frame(e->chassis).height * .56F);
            const float distance = lengthSquared(center - eye);
            if (distance < closest) {
                target = {s.target, tick_, s.subject, center, tick_, true};
                closest = distance;
            }
        }
        if (closest < std::numeric_limits<float>::max())
            return nullptr;
    }
    // A remembered position never grants a lock. Even a quick re-peek needs
    // a fresh visibility search, reaction delay and tracking history.
    if (target.actor && !grunt && p.chassis == Chassis::pilot &&
        tick_ - target.seenTick < pilotMemoryTicks) {
        if (contact(target.actor, target.entity)) {
            target.searching = true;
            return nullptr;
        }
    }
    target = {};
    return nullptr;
}

namespace {
// Only score contacts the crew can see. A scan can designate a target behind
// cover, but strike_site still determines where the incoming round will land.
std::optional<Vec3> bot_strike(const Game &game, const Player &p, Vec3 eye, const auto &squad) {
    const bool sledge = p.chassis == Chassis::heavy;
    const float radius = sledge ? 50.F : 30.F;
    struct Contact {
        Vec3 position;
        int weight;
    };
    std::array<Contact, Match::lastActor> seen{};
    int count = 0;
    for (const auto &[id, slot] : squad) {
        const auto &e = slot.player;
        if (e.armor <= 0 || e.critical || p.friendly(e) || is_aircraft(e.chassis))
            continue;
        const auto delta = raised(e.feet, frame(e.chassis).height * .56F) - eye;
        const bool scanned = p.chassis == Chassis::lynx && p.scanTicks &&
                             lengthSquared(e.feet - p.feet) <= 250.F * 250.F;
        if (!scanned &&
            (e.cloakTicks || lengthSquared(delta) > 135.F * 135.F ||
             !in_ground_view(look(p.yaw), delta) || game.smoke_obscures(eye, delta) ||
             game.mission().physics().raycast(eye, delta)))
            continue;
        seen[count++] = {e.feet, e.chassis == Chassis::pilot ? 1 : 2};
    }
    std::optional<Vec3> result;
    int best = 1; // At least one Titan or a pair of infantry.
    for (int j = 0; j < count; ++j) {
        const auto at = seen[j].position;
        const auto site = game.strike_site(at.x, at.z,&p);
        if (!site || (sledge && lengthSquared(*site - p.feet) < 60.F * 60.F))
            continue;
        int score = 0;
        for (int k = 0; k < count; ++k) {
            const auto offset = seen[k].position - *site;
            if (sledge && game.mission().eden() &&
                eden::garden(seen[k].position) != eden::garden(*site))
                continue;
            if (lengthSquared(offset) <= radius * radius && (sledge || std::abs(offset.y) < 5))
                score += seen[k].weight;
        }
        if (score > best) {
            best = score;
            result = site;
        }
    }
    return result;
}

void bot_kit(const Game &game, Input &i, const Player &p, const Player *enemy, bool holding,
             bool underFire) {
    const bool titan = enemy && enemy->chassis != Chassis::pilot;
    const bool damaged = p.shields.charge < frame(p.chassis).shield;
    const bool dash = p.lurch.stamina >= Lurch::charge && !p.lurch.active;
    const bool incoming = p.warning == 2;
    if (p.core_ready()) {
        if (p.chassis == Chassis::medium)
            i.core = true;
        if (p.chassis == Chassis::ares)
            i.core = i.fire && (titan || p.critical);
        if (p.chassis == Chassis::ion)
            i.core = i.fire && (titan || p.critical);
        if (p.chassis == Chassis::light)
            i.core = i.fire && (!p.reloadTicks || p.critical);
        if (p.chassis == Chassis::goliath)
            i.core = std::ranges::any_of(game.drones(), [&](const Drone &drone) {
                const auto delta = drone.position - p.flight.position;
                return !drone.friendly(p.actor) && drone.health > 0 && lengthSquared(delta) <= 200.F * 200.F &&
                       !game.mission().physics().raycast(p.flight.position, delta);
            });
    }
    if (p.critical) {
        // Keep aim and primary fire for an active weapon Core. No movement,
        // countermeasures or kit actions during the emergency countdown.
        i.forward = i.right = i.lift = 0;
        i.jump = i.sprint = false;
        i.weapon = -1;
        i.fire &= p.escalated || p.coreTicks || i.core;
        return;
    }
    if (is_aircraft(p.chassis))
        i.flare = incoming && !p.flareLock &&
                  (p.chassis == Chassis::goliath ? p.flare_charges() > 0 : !p.flareDebt);
    switch (p.chassis) {
    case Chassis::ares:
        i.ability[0] = i.fire && titan && lengthSquared(enemy->feet - p.feet) < 52.F * 52.F;
        i.ability[1] = p.ares.deployed ? !holding : holding && !underFire && !i.fire;
        i.ability[2] = underFire && !p.ares.overTicks;
        break;
    case Chassis::ion:
        i.ability[0] = i.fire && !p.ion.vortex && p.ion.energy >= IonKit::laserCost;
        i.ability[1] = !p.ion.vortex && p.ion.energy >= IonKit::tripwireCost &&
                       (holding || (enemy && lengthSquared(enemy->feet - p.feet) < 20.F * 20.F));
        i.ability[2] = p.ion.vortex
                           ? (!underFire || p.ion.vortexCount >= 4 || p.ion.energy < 120)
                           : (underFire && p.ion.energy >= 240 &&
                              in_ground_view(look(p.yaw), p.incoming.front().direction));
        break;
    case Chassis::light:
        i.ability[0] = i.fire && enemy && lengthSquared(enemy->feet - p.feet) < 30.F * 30.F;
        i.lurch = dash && !holding && (underFire || (enemy && !i.ability[0]));
        i.ability[1] = i.lurch && !p.dashBoostTicks;
        i.ability[2] = damaged && underFire;
        break;
    case Chassis::medium:
        i.ability[0] = i.fire && !p.salvoTicks;
        i.ability[2] = i.fire && damaged && titan;
        // Refresh both powers only after the current salvo is clear.
        i.ability[1] = i.fire && !p.salvoTicks && p.cooldown[1] > 120 && p.cooldown[3] > 120;
        break;
    case Chassis::heavy:
        i.ability[0] = i.fire;
        i.ability[1] = holding || (titan && lengthSquared(enemy->feet - p.feet) < 18.F * 18.F);
        i.ability[2] = underFire && in_ground_view(look(p.yaw), p.incoming.front().direction);
        break;
    case Chassis::lynx:
        i.ability[0] = p.lockTicks >= Player::lockTime;
        i.ability[1] = !p.scanTicks && (holding || underFire || !enemy);
        i.ability[2] = underFire && (!i.fire || p.reloadTicks || p.cooldown[0] > 30);
        break;
    case Chassis::aircraft:
        i.lurch = dash && (incoming || underFire);
        i.ability[0] =
            p.lockTicks >= Player::lockTime || (i.fire && enemy && !is_aircraft(enemy->chassis));
        i.ability[2] = underFire || p.warning == 1;
        if (enemy && !is_aircraft(enemy->chassis) && !p.flight.grounded && !p.cooldown[2]) {
            // The bomb inherits horizontal velocity and starts at 5 m/s down.
            const auto delta = enemy->feet - p.flight.position;
            const float drop = std::max(0.F, -delta.y - 1.15F);
            const float time = (std::sqrt(25.F + 2 * launchGravity * drop) - 5.F) / launchGravity;
            const float radius = frame(p.chassis).weapons[2].radius;
            i.ability[1] =
                lengthSquared(horizontal(delta - p.flight.velocity * time)) <= radius * radius;
        }
        break;
    case Chassis::goliath:
        i.ability[1] = !p.thermalTicks && !p.thermalCooldown && (underFire || enemy);
        i.ability[2] = underFire || (incoming && !i.flare);
        break;
    default:
        break;
    }
    for (int j = 0; j < 3; ++j)
        i.ability[j] &= !p.cooldown[j + 1];
    if ((p.chassis == Chassis::lynx || p.chassis == Chassis::aircraft) &&
        (i.ability[2] || p.cloakTicks > 240)) {
        // Allow a brief reposition before breaking cloak with a shot.
        i.fire = i.ability[0] = false;
        if (p.chassis == Chassis::aircraft)
            i.ability[1] = false;
    }
}
} // namespace

// Both team modes direct pilots to the actual landing until they take control.
// The caller owns navigation and decides whether the current route allows a call.
std::optional<Vec3> Game::bot_deployment(int id, Input &in, bool canOrder) {
    const auto &seat = match_.roster[id];
    if (auto parked = squad_.find(id + Match::seats); parked != squad_.end()) {
        in.interact = true;
        return parked->second.player.feet;
    }
    if (seat.drop)
        return seat.landing;
    if (canOrder && !match_.pilot_only() && seat.can_call() && !seat.rejected) {
        if (match_.demolition()) {
            const auto &p = squad_.at(id).player;
            // Find open ground before committing a bot to a drop. Horizontal
            // sights usually hit the perimeter or a factory wall on this map.
            if (p.pitch > -.10F || p.pitch < -.36F)
                return {};
        }
        constexpr auto options = TitanClass::botChoices;
        const int group = (id - 1) / 2;
        auto choice = match_.ground_only() ? TitanClass::vehicles[group % TitanClass::walkers]
                                           : options[group % options.size()];
        if (choice == Chassis::viper && match_.ground_only() && !assault_)
            choice = Chassis::medium;
        squad_.at(id).deployment = int(choice);
    }
    return {};
}

bool Game::bot_target_core(const Player &p, Vec3 eye, Input &in) const {
    if (!p.targeting && (!p.core_ready() || (tick_ + p.actor) % 12 != 0 ||
                         (p.chassis != Chassis::heavy && p.chassis != Chassis::lynx)))
        return false;
    // Revalidate on the confirmation tick. A vanished contact costs no charge.
    if (const auto site = bot_strike(*this, p, eye, squad_)) {
        if (p.targeting) {
            in.confirmStrike = true;
            in.strikeX = site->x;
            in.strikeZ = site->z;
        } else
            in.core = true;
        return true;
    }
    in.cancelStrike = p.targeting;
    return in.cancelStrike;
}

// Squad orders use the district's east-west boulevards.
Input Game::bot_input(int id) {
    auto &slot = squad_.at(id);
    const auto &p = slot.player;
    const bool grunt = Match::grunt(id);
    const int team = Match::team(id);
    auto &seat = match_.roster[grunt ? 0 : id];
    Input i;
    if (p.armor <= 0 || p.ridingLift)
        return i;
    if (p.critical && p.critical < 105) {
        i.eject = true;
        return i;
    }
    const bool foot = p.chassis == Chassis::pilot;
    const bool air = is_aircraft(p.chassis);
    const bool ship = p.chassis == Chassis::goliath;
    const int home = team ? 4 : 0;
    const int enemyHome = team ? 0 : 4;
    const int group = grunt ? (id - Match::parkedLast - 1) / 2 : (id - 1) / 2;
    int flag = 2; // Central Sky-Park Station
    const Pack *pack = grunt ? &packs_[pack_index(id)] : nullptr;
    if (pack) {
        flag = pack->goal;
    } else {
        const int wing = group % 3;
        if (wing == 1) {
            flag =
                (group == 7 && match_.flags[1].owner == team && !match_.flags[1].contested) ? 2 : 1;
        } else if (wing == 2) {
            flag =
                (group == 8 && match_.flags[3].owner == team && !match_.flags[3].contested) ? 2 : 3;
        } else if (group == 0 && (match_.flags[home].owner != team || match_.flags[home].contested))
            flag = home;
        else if (group == 6 && match_.flags[2].owner == team)
            flag = enemyHome;
        else if (group == 9) {
            flag = match_.flags[1].owner != team   ? 1
                   : match_.flags[3].owner != team ? 3
                   : match_.flags[2].owner != team ? 2
                                                   : enemyHome;
        }
    }
    // The remaining pairs reinforce the three central lanes. Keep dedicated flankers,
    // joining humans, Titan orders and deathmatch patrols on their own routes.
    if (foot && !grunt && group >= 9 && !seat.human && !seat.owns() && match_.live() &&
        !match_.deathmatch && !match_.ground_only())
        flag = bots_[id].plan.choose(match_, p.feet, team, 1 + group % 3, pilotAdvice_);
    if (arena_->downtown() && flag == 3 && !foot && !air)
        flag = 2; // Walkers cannot board the tower lifts.
    if (match_.deathmatch) {
        // Keep each squad together long enough to cross the district. The
        // center patrol stays on the gate route while the flanks trade sides.
        const int wing = (grunt ? group / pack_size : group) % 3;
        flag = wing == 0 ? 2 : (wing == 1) != ((match_.elapsed / 5400) % 2 != 0) ? 1 : 3;
    }
    if (arena_->olympus()) {
        // After a drop, fight on the new deck instead of steering into a wall
        // towards the original objective hundreds of metres overhead.
        flag = olympus::assignment(id);
        for (int k = 0; k < Match::flagCount; ++k) {
            const auto delta = p.feet - match_.flag_pos(k);
            if (std::abs(delta.y) < 18.F && std::abs(delta.z) < 70.F)
                flag = k;
        }
    }
    Vec3 goal = match_.flag_pos(flag);
    goal.z += float((id / 2) % 5 - 2) * 1.6F;
    goal.x += float((id / 2) % 3 - 1) * 3.F;
    bool flanking = false;
    if (pack) {
        goal = match_.flag_pos(flag) + grunt_post(id, flag, tick_);
        // Use the two sides of the valley on the long push to C. Peel
        // back toward the actual posts once past the home flag.
        const int role = group / pack_size;
        if (arena_->mountain() && (role == 2 || role == 4) && flag == 2 &&
            std::abs(p.feet.x) > 115.F) {
            goal.z += role == 2 ? -36.F : 36.F;
        }
    }
    if (!arena_->eden() && !arena_->fissure() && !match_.ground_only() && !grunt && foot &&
        !seat.owns() && (group == 4 || group == 5)) {
        const float side = team ? 1.F : -1.F;
        const int targetFlag = group == 4 ? 1 : 3;
        std::array<Vec3, 3> route{};
        if (arena_->mountain()) {
            const float laneZ = group == 4 ? -275.F : 275.F;
            route = {Vec3{side * 240.F, arena_->ground(side * 240.F, laneZ), laneZ},
                     Vec3{side * 120.F, arena_->ground(side * 120.F, laneZ), laneZ},
                     match_.flag_pos(targetFlag)};
        } else {
            const float laneZ = group == 4 ? -2.F * Match::spacing : 2.F * Match::spacing;
            route = {Vec3{side * 2.F * Match::spacing,
                          Arena::downtown_ground(side * 2.F * Match::spacing, laneZ), laneZ},
                     Vec3{side * Match::spacing,
                          Arena::downtown_ground(side * Match::spacing, laneZ), laneZ},
                     match_.flag_pos(targetFlag)};
        }
        auto &leg = flankLegs_[id];
        if (leg < int(route.size()) && lengthSquared(horizontal(route[leg] - p.feet)) < 25.F)
            ++leg;
        if (leg < int(route.size())) {
            goal = route[leg];
            flanking = true;
        }
    }
    const bool onDeck = arena_->downtown() && foot &&
                        std::abs(p.feet.y - city_layout::deck) < 8.F && std::abs(p.feet.x) < 34.F &&
                        std::abs(p.feet.z - city_layout::canalZ) < 27.F;
    if (arena_->downtown() && foot && (flag == 3 || onDeck) &&
        (onDeck || !flanking || (!grunt && flankLegs_[id] >= 2))) {
        using namespace city_layout;
        const float side = onDeck || !pack ? (p.feet.x < 0 ? -1.F : 1.F) : float(pack->elevator);
        const float lane = grunt ? float(formation_slot(id) - 2) * 1.02F : 0.F;
        const float doorZ = shaft_z(side) + lane;
        const float offset = std::abs(p.feet.z - canalZ);
        if (!onDeck) {
            // Change districts along a north/south avenue before turning into the
            // canal. Approach the outside of each car along its own colored lane.
            if (offset > 35.F) {
                const float road = std::clamp(std::round(p.feet.x / Match::spacing), -2.F, 2.F);
                goal = {road * Match::spacing, lobby, canalZ};
                if (road == 0 && offset < 55.F)
                    goal = {side * 31.F, lobby, canalZ - 28.F};
            } else {
                const bool align = std::abs(p.feet.z - doorZ) > .43F;
                goal = {side * (align ? 30.F : shaftX), lobby, doorZ};
                if (std::abs(p.feet.x) > 41.F)
                    goal.z = canalZ + lane;
            }
            flanking = true;
        } else if (flag != 3 || std::abs(p.feet.x) > 14.F) {
            // Turn behind the screen first. The two access slots are too
            // staggered for an attacker to aim straight at the flag from the car.
            const float gate = canalZ + side * .35F + lane * .36F;
            if (flag == 3)
                goal = std::abs(p.feet.z - gate) > .7F ? Vec3{side * 16.7F, deck, gate}
                                                       : Vec3{side * 10.F, deck, gate};
            else if (std::abs(p.feet.x) < 16.F)
                goal = {side * 17.F, deck, gate};
            else
                goal = {side * (std::abs(p.feet.z - doorZ) > .5F ? 16.7F : shaftX), deck, doorZ};
            flanking = true;
        }
    }
    if (foot && !grunt && !onDeck)
        if (const auto landing = bot_deployment(id, i, !flanking))
            goal = *landing;
    const bool boarding = i.interact;
    const Vec3 eye = raised(p.feet, foot ? 1.5F : frame(p.chassis).height * .7F);
    if (bot_target_core(p, eye, i))
        return i;
    const auto *enemy = bot_target(id, eye);
    auto &bot = bots_[id];
    auto &target = bot.target;
    const bool pilot = foot && !grunt;
    const bool locked = enemy != nullptr;
    const bool duel = ship && locked && enemy->orbit;
    const bool onTask = !air && !boarding && !seat.drop && !flanking;
    const auto flagPos = match_.flag_pos(flag);
    const auto toFlag = horizontal(flagPos - p.feet);
    const bool holding = onTask && !match_.station() && !match_.mini_deathmatch() &&
                         !match_.demolition() &&
                         lengthSquared(toFlag) < 11.F * 11.F &&
                         std::abs(flagPos.y - p.feet.y) < 4.5F;
    const auto &hit = p.incoming.front();
    const bool underFire = hit.visible(tick_);
    const bool recentHit = pilot && hit.tick > 0 && tick_ - hit.tick < pilotMemoryTicks;
    const bool watching = !locked && (target.searching || recentHit);
    // Use staggered, reachable posts inside the capture ring. Face down the
    // avenue while patrolling rather than staring into the middle of the ring.
    if (holding) {
        if (!grunt) {
            const int patrol = (tick_ + id * 73) / 105;
            const float angle = id * 2.4F + patrol * 1.94F;
            goal = flagPos + Vec3{6.F * std::cos(angle), 0, 4.F * std::sin(angle)};
        }
    } else if (arena_->downtown() && onTask && flag == 2 && p.feet.y < 4.8F &&
               std::abs(p.feet.x) < 96.F * city_layout::scale &&
               std::abs(p.feet.z) < 64.F * city_layout::scale) {
        // Route in the same architectural coordinates as the station ramps.
        const float x = p.feet.x / city_layout::scale, z = p.feet.z / city_layout::scale;
        const float sx = x < 0.F ? -1.F : 1.F;
        const float sz = (z < 0.F || (z == 0.F && (id & 2) == 0)) ? -1.F : 1.F;
        const bool inStairwell = std::abs(x - sx * 39.5F) < 2.4F &&
                                 std::abs(z) > 15.5F && std::abs(z) < 34.5F;
        if (p.feet.y < 1.5F || inStairwell) {
            if (!inStairwell && std::abs(x - sx * 39.5F) > 3.F && std::abs(z) < 15.F)
                goal = {sx * 39.5F, -6.F, sz * 13.F};
            else
                goal = {sx * 39.5F, 6.F, sz * 36.F};
        } else if (std::abs(z) < 19.F) {
            goal = {sx * 64.F, 4.F, sz * 27.F};
        } else {
            goal = {sx * 44.F, 6.F, sz * 27.F};
        }
        goal.x *= city_layout::scale;
        goal.z *= city_layout::scale;
    }
    const bool liftLane = arena_->downtown() && foot && flanking && (flag == 3 || onDeck) &&
                          std::abs(p.feet.z - city_layout::canalZ) < 34.F &&
                          std::abs(p.feet.x) < 41.F;
    if (pack && pack->regroup && !liftLane && !holding &&
        std::abs(pack->rally.y - p.feet.y) < 5.F)
        goal = pack->rally + grunt_post(id, flag, tick_) * .47F;
    if (arena_->olympus() && onTask && !holding)
        goal = olympus::approach(p.feet, flag, goal);
    if (arena_->fissure() && onTask && !holding)
        goal = fissure::route(p.feet, flag, goal, team);
    if (arena_->eden() && onTask && !holding)
        goal = eden::route(p.feet, flag, goal);
    if (match_.mini_deathmatch() && onTask)
        goal = uplink::route(p.feet, id, match_.elapsed);
    if (match_.station() && onTask)
        goal = orbital::route(p.feet, id, pilotSpawns_[id].feet, match_.elapsed);
    const bool checkCorner = target.searching && (!recentHit || target.seenTick >= hit.tick);
    if (checkCorner && onTask && !holding && !underFire) {
        // Approach the last sighting cautiously, stopping short of the corner.
        const auto offset = horizontal(target.lastSeen - p.feet);
        goal = lengthSquared(offset) > 25.F ? target.lastSeen : p.feet;
    }
    if (match_.demolition() && onTask)
        goal = breakers_goal(id, i, locked);
    const auto path = horizontal(goal - p.feet);
    Vec3 aim = path;
    if (match_.demolition() && lengthSquared(path) < .25F) {
        const float side = pilotSpawns_[id].feet.z > 0 ? 1.F : -1.F;
        aim = {std::sin(float(tick_ % 480) * .013F + float(id)), 0, -side};
    }
    if (holding) {
        const float scan = .56F * std::sin(tick_ * .026F + id * 2.4F);
        aim = grunt ? normalized(horizontal(goal - flagPos)) + Vec3{0, 0, scan}
                    : Vec3{team ? -1.F : 1.F, 0, scan};
    }
    if (checkCorner)
        aim = target.lastSeen - eye;
    else if (!air && (underFire || recentHit))
        aim = hit.direction;
    bool trigger = true;
    float close = 0.F;
    if (locked) {
        const auto &e = *enemy;
        const auto center = raised(e.feet, frame(e.chassis).height * .55F);
        aim = center - eye;
        if (pilot) {
            i.weapon = e.chassis == Chassis::pilot ? seat.current.primary : seat.current.anti;
            const auto tuning = pilot_engagement(i.weapon);
            target.lastSeen = center;
            target.seenTick = tick_;
            const int age = tick_ - target.acquired;
            aim = target.track(center, age) - eye;
            if (e.chassis == Chassis::pilot)
                close = close_pressure(length(aim));
            if (age == 0) {
                // Stagger the first burst across pilots. Crossing a range boundary
                // mid-fight must not restart the trigger or skip a pause.
                const int hesitation = 12 + (id * 5 + tick_ / 12) % 17;
                target.extraReaction = int(std::round(close * hesitation));
                target.burstTicks = pilotProfile.burstTicks -
                                    int(std::round(close * pilotProfile.closeBurstReduction));
            }
            constexpr int cycleTicks = pilotProfile.cycleTicks;
            const int firing = age - tuning.reactionTicks - target.extraReaction;
            trigger = firing >= 0 && (!tuning.automatic || firing % cycleTicks < target.burstTicks);
            // Semi-auto guns need a fresh trigger edge for each ready round.
            if (pilot_gun(i.weapon).semiAuto &&
                (p.triggerHeld || p.burstRemaining > 0 || p.cooldown[0] > 1 ||
                 p.reloadTicks > 1 || p.equipTicks > 1))
                trigger = false;
        }
        if (ship) {
            // AI gunships never fire Colossus; keep them on Hammer and Rattler.
            i.weapon = p.hammerAmmo && !p.hammerReload ? 1 : 0;
            if (duel) {
                const auto mount = flight::side_mount(p);
                aim = downtown_intercept(e, mount, i.weapon) - mount;
            } else if (!is_aircraft(e.chassis)) {
                // Give ground targets time to reach cover and add natural orbit spread
                // between four-shot Hammer bursts instead of instant aimbot tracking.
                constexpr int reactionTicks = 45, pauseTicks = 60;
                const int firing = tick_ - target.acquired - reactionTicks;
                const int burstTicks = 4 * gunship_gun(1).cooldownTicks;
                trigger = firing >= 0 &&
                          (i.weapon != 1 || firing % (burstTicks + pauseTicks) < burstTicks);
            }
        }
        i.focus = true;
    } else if (ship)
        aim = Vec3{} - eye;
    else if (air)
        aim = Vec3{0, 220, 0} - eye;
    bool intercept = false;
    if (!locked && !watching && !ship && !underFire && (!grunt || group % pack_size == 0)) {
        float nearest = air ? 180.F * 180.F : 145.F * 145.F;
        for (const auto &d : drones_) {
            if (d.locust() || d.health <= 0 || d.friendly(id) || (!air && !d.diving))
                continue;
            const auto delta = d.position - eye;
            if (lengthSquared(delta) >= nearest || arena_->physics().raycast(eye, delta))
                continue;
            nearest = lengthSquared(delta);
            aim = delta;
            intercept = true;
            if (foot && !grunt)
                i.weapon = seat.current.primary;
        }
    }
    float yaw = std::atan2(aim.x, -aim.z);
    float pitch = std::atan2(aim.y, std::max(.1F, length(horizontal(aim))));
    if (match_.demolition() && !locked && seat.can_call() && !seat.rejected)
        pitch = -.21F;
    const bool aimingPilot = locked && pilot;
    if (aimingPilot) {
        // Smooth angular error in radians. Vary it by seat and simulation time
        // so pilots don't all miss in the same direction on the same tick.
        const float distance = length(aim);
        const float error = std::lerp(pilotProfile.nearError, pilotProfile.farError,
                                      std::min(1.F, distance / 80.F));
        // A fixed angular error becomes a guaranteed center hit up close. Allow
        // a shoulder-width miss, with a cap for nearly overlapping pilots.
        const float horizontalError = std::lerp(error, .75F / std::max(distance, 4.F), close);
        const float phase = tick_ * .11F + id * 2.4F;
        yaw += horizontalError * (.6F * std::sin(phase) + .4F * std::sin(phase * 1.73F));
        pitch += error * .7F * std::cos(phase * .83F);
    } else if (ship && locked && !duel) {
        const float phase = tick_ * .07F + id * 2.4F;
        yaw += .018F * (.6F * std::sin(phase) + .4F * std::sin(phase * 1.61F));
        pitch += .014F * std::cos(phase * .89F);
    }
    const float diff = flight::wrap(p.yaw - yaw);
    const float yawLimit = pilot ? pilotProfile.yawLimit : .09F;
    const float pitchLimit = pilot ? pilotProfile.pitchLimit : .08F;
    i.yawDelta = std::clamp(diff, -yawLimit, yawLimit);
    if (!aimingPilot)
        i.yawDelta += (grunt ? .022F : .005F) * std::sin((tick_ + id) * .11F);
    i.pitchDelta = std::clamp(pitch - p.pitch, -pitchLimit, pitchLimit);
    // At the far side of the circle, wait for the sight to finish slewing.
    i.fire = (locked || intercept) && trigger && std::abs(diff) < (duel ? .02F : .12F) &&
             std::abs(pitch - p.pitch) < (duel ? .02F : .13F);
    if (air) {
        if (!ship) {
            i.forward = .45F;
            const float cruiseAlt = arena_->fissure() ? 290.F : 225.F;
            i.lift = std::clamp((cruiseAlt - p.feet.y) * .04F, -1.F, 1.F);
        }
    } else {
        const bool precise = liftLane || match_.mini_deathmatch() || (match_.demolition() && onTask);
        Vec3 way = length(path) > (precise ? .24F : boarding || seat.drop ? 3.2F : 1.7F)
                       ? path : Vec3{};
        if (arena_->downtown() && onTask && std::abs(path.x) > 32.F &&
            std::abs(path.z) > (grunt ? 11.F : 26.F)) {
            // Follow the district's N-S and E-W avenues between tiers rather than
            // cutting diagonally into building corners.
            const float nearAveX =
                std::clamp(std::round(p.feet.x / Match::spacing), -2.F, 2.F) * Match::spacing;
            const float nearAveZ =
                std::clamp(std::round(p.feet.z / Match::spacing), -2.F, 2.F) * Match::spacing;
            if (std::abs(p.feet.z - nearAveZ) < (grunt ? 7.F : 12.F))
                way = {path.x, 0, nearAveZ - p.feet.z};
            else if (std::abs(p.feet.x - nearAveX) > 11.F)
                way = {nearAveX - p.feet.x, 0, 0};
            else
                way = {nearAveX - p.feet.x, 0, path.z};
        }
        Vec3 drive = lengthSquared(way) > 0.F ? normalized(way) : Vec3{};
        if (lengthSquared(drive) > 0.F && !holding && !liftLane) {
            const Vec3 probe = raised(p.feet, 1.05F);
            if (arena_->physics().raycast(probe, drive * 2.1F)) {
                const Vec3 perp{-drive.z, 0, drive.x};
                const Vec3 left = normalized(drive + perp * 1.15F);
                const Vec3 right = normalized(drive - perp * 1.15F);
                const bool leftBlocked = arena_->physics().raycast(probe, left * 2.4F).has_value();
                const bool rightBlocked = arena_->physics().raycast(probe, right * 2.4F).has_value();
                if (!leftBlocked && rightBlocked)
                    drive = left;
                else if (leftBlocked && !rightBlocked)
                    drive = right;
                else
                    drive = (id & 2) ? left : right;
            }
        }
        // A visible burst aimed this way can force a move even if it misses.
        // Ignore shots across the lane and never inspect a hidden enemy's gun.
        const bool incomingBurst =
            aimingPilot && enemy->muzzleFlash &&
            dot(look(enemy->yaw, enemy->pitch), normalized(eye - target.lastSeen)) > .96F;
        const bool rushing = match_.demolition() && group % 3 == 1 && onTask &&
                             lengthSquared(path) < 10.F * 10.F;
        const bool defending = pilot && !boarding && !seat.drop && !liftLane && !rushing &&
                               (underFire || incomingBurst || tick_ < bot.reconsider);
        if (defending) {
            // Commit to one short move unless hit from a different direction.
            // An unseen shooter supplies a bearing only, never their live position.
            if (tick_ >= bot.reconsider || (underFire && dot(bot.bearing, hit.direction) < .85F)) {
                bot.bearing = underFire ? hit.direction : normalized(target.lastSeen - eye);
                const bool known =
                    target.actor && dot(normalized(target.lastSeen - eye), bot.bearing) > .9F;
                const Vec3 source = known ? target.lastSeen : eye + bot.bearing * 12.F;
                bot.refuge = pilot_refuge(*arena_, p, source, toFlag, holding);
                bot.reconsider = tick_ + 30;
            }
            const auto step = horizontal(bot.refuge - p.feet);
            drive = lengthSquared(step) > .16F ? normalized(step) : Vec3{};
        } else if (onTask && !rushing && (locked || underFire)) {
            const int phase = (tick_ + id * 37) % 144;
            if (phase % 72 < 41 || underFire) {
                const auto dodge = screen_right(yaw) * (phase < 72 ? 1.F : -1.F);
                drive = drive * .66F + dodge * (underFire ? .95F : .62F);
                if (holding && lengthSquared(toFlag) > 64.F && dot(drive, toFlag) < 0)
                    drive = normalized(toFlag);
            }
            if (close > 0.F && !holding) {
                // Keep some space even before the first round connects.
                const auto toward = normalized(horizontal(aim));
                drive -= toward * (close * std::max(0.F, dot(drive, toward)));
            }
        }
        // A walker advancing on the objective can enter its own blast during
        // the warning. Keep a buffer until detonation, then resume the order.
        if (!foot)
            for (const auto &field : effects_) {
                if (field.kind != FieldKind::fallout || tick_ - field.start >= 480 ||
                    (field.actor != id && Match::team(field.actor) == team))
                    continue;
                const auto away = horizontal(p.feet - field.point);
                if (lengthSquared(away) < 57.F * 57.F) {
                    drive = lengthSquared(away) > .01F ? normalized(away) : look(p.yaw);
                    break;
                }
            }
        if (pack) {
            drive = steer_grunt(id, drive, holding, liftLane, locked || underFire);
            // Stagger first bursts. No change to the service rifle's cadence.
            if (locked && tick_ - target.acquired < formation_slot(id) * 4)
                i.fire = false;
        }
        i.forward = dot(drive, look(p.yaw - i.yawDelta));
        i.right = dot(drive, screen_right(p.yaw - i.yawDelta));
        i.sprint = !grunt && !locked && !watching && !holding && !defending;
        i.jump = !grunt && !defending && !(flanking && flag == 3) && lengthSquared(way) > 0 &&
                 lengthSquared(p.velocity) < 1 && (tick_ + id) % 36 == 0;
    }
    if (p.chassis == Chassis::viper)
        viper_aim(i, p);
    else if (!foot)
        bot_kit(*this, i, p, enemy, holding, underFire);
    else if (!grunt && !seat.human && !boarding)
        bot_hero(i, p, enemy, underFire);
    return i;
}

int Game::equip_window_ticks(int id) const {
    const auto &spawn = pilotSpawns_[id];
    const auto &p = squad_.at(id).player;
    if (match_.results() || p.chassis != Chassis::pilot || p.armor <= 0 || spawn.fired ||
        lengthSquared(p.feet - spawn.feet) > 5.F * 5.F)
        return 0;
    const int age = match_.live() ? tick_ - spawn.tick : 0;
    return std::clamp(Match::equipWindow - age, 0, Match::equipWindow);
}

void Game::queue_loadout(int id, Loadout kit) {
    auto &seat = match_.roster[id];
    seat.next = kit;
    if (!equip_window_ticks(id))
        return;
    // Keep the held slot and the original spawn window when editing at the pad.
    auto &p = squad_.at(id).player;
    if (seat.current.contains(p.selected))
        p.select_pilot_weapon(kit.weapons()[seat.current.slot_for(p.selected)]);
    seat.current = kit;
}

void Game::step_match_combat() {
    update_domes();
    if (!match_.ground_only())
        update_drones();
    for (auto &[id, slot] : squad_) {
        if (Match::parked(int(id)))
            continue;
        if (slot.player.armor > 0 &&
            (!slot.player.critical || slot.player.coreTicks || slot.player.escalated)) {
            exchange(slot);
            perform_attacks(slot.input);
            if (id <= Match::seats && sounds_.primary)
                pilotSpawns_[id].fired = true;
            animate_player();
            exchange(slot);
        }
        slot.input.clear_edges();
        if (++slot.idle >= 12) {
            slot.input = {};
            slot.idle = 12;
        }
    }
    finish_combat();
}

void Game::step_domination() {
    ++tick_;
    sounds_ = {};
    // A late join reserves a seat immediately. AI plays it until the pilot
    // finishes deployment, even when another player is still in the menu.
    for (int id = 1; id <= match_.active_seats(); ++id) {
        auto &slot = squad_.at(id);
        auto &seat = match_.roster[id];
        const int choice = std::exchange(slot.input.spawnChoice, -1);
        if (seat.human && seat.ready && !seat.disconnected && seat.spawn.pending() &&
            !seat.spawn.descent && match_.can_spawn(id, choice))
            seat.spawn.location = choice;
        const int selection = std::exchange(slot.input.loadout, -1);
        if (!seat.human || seat.disconnected || selection < 0)
            continue;
        Loadout kit = Loadout::unpack(selection);
        if (!kit.valid())
            continue;
        if (seat.spawn.joining() && match_.live()) {
            seat.next = kit;
            seat.ready = true;
            continue;
        }
        if (!seat.ready) {
            replace_seat(id, seat.name, kit);
            continue;
        }
        queue_loadout(id, kit);
    }
    using Stage = Match::Stage;
    const auto ready = [](const auto &s) { return s.human && s.ready && !s.disconnected; };
    if (!match_.live()) {
        const bool occupied = std::ranges::any_of(match_.roster, ready);
        bool replay = false;
        // Never carry edge presses, camera turns or deployments across a phase boundary.
        for (int id = 1; id <= match_.active_seats(); ++id) {
            auto &slot = squad_.at(id);
            replay |= ready(match_.roster[id]) && slot.input.restart;
            slot.input = {};
            slot.deployment = -1;
            slot.cues = {};
        }
        for (auto &e : effects_)
            ++e.start;
        for (auto &move : gruntMoves_)
            ++move.depart;
        if (match_.results()) {
            if (match_.remaining)
                --match_.remaining;
            if (occupied && (match_.online ? !match_.remaining : replay))
                rotate_match();
        } else if (!occupied) {
            match_.stage = Stage::waiting;
            match_.remaining = 0;
        } else if (match_.stage == Stage::waiting) {
            match_.stage = match_.online ? Stage::lobby : Stage::opening;
            match_.remaining = match_.online ? Match::lobbyTicks : Match::openingTicks;
        } else if (!--match_.remaining) {
            if (match_.stage == Stage::lobby) {
                match_.stage = Stage::opening;
                match_.remaining = Match::openingTicks;
            } else {
                match_.stage = Stage::live;
                for (int id = 1; id <= match_.active_seats(); ++id)
                    pilotSpawns_[id].tick = tick_;
            }
        }
        return;
    }
    for (auto &[k, w] : squad_)
        w.player.dome = decay(w.player.dome);
    age_effects();
    ++match_.elapsed;
    step_heroes();
    if (!match_.ground_only() && match_.elapsed % 15 == 0)
        direct_packs();
    if (arena_->olympus())
        sync_olympus_hoists(false);
    const int last = match_.ground_only() ? match_.active_seats() : Match::lastActor;
    for (int id = 1; id <= last; ++id) {
        if (Match::parked(id))
            continue;
        const bool grunt = Match::grunt(id);
        auto &slot = squad_.at(id);
        slot.cues = {};
        const bool human = !grunt && ready(match_.roster[id]) && !match_.roster[id].awaitingMap &&
                           !match_.roster[id].spawn.joining();
        if (!human) {
            slot.deployment = -1;
            slot.input = bot_input(id);
        }
        if (match_.station() && match_.elapsed % 360 == 0) {
            auto &s = match_.roster[id];
            if (!s.owns() && s.meter < Match::cost)
                ++s.meter;
        }
        if (!grunt) {
            step_control(id);
            if (match_.demolition())
                use_station(id);
            auto &bot = bots_[id];
            const auto &p = slot.player;
            if (bot.humanInput != human)
                bot.held = 0;
            bot.humanInput = human;
            if (p.chassis == Chassis::pilot && p.armor > 0 && !p.ridingLift && !p.critical)
                pilotMetrics_[human].observe(slot.input, p.selected == 0, bot.held);
            else
                bot.held = 0;
        }
        if (slot.player.armor <= 0 || slot.player.critical)
            continue;
        exchange(slot);
        advance_player(slot.input);
        // Below the receiving floor or cliffside catwalk there is no return from the gorge.
        if (((arena_->olympus() && player_.feet.y < 525) ||
             (arena_->uplink() && player_.feet.y < uplink::gorgeKillY)) &&
            player_.armor > 0) {
            entities_.changeHealth(pilot_, -player_.armor);
            player_.armor = 0;
        }
        exchange(slot);
    }
    if (arena_->olympus())
        sync_olympus_hoists(true);
    step_match_combat();
    if (match_.demolition())
        update_bombs();
    else if (match_.deathmatch)
        match_.score_tick();
    else {
        capture_flags();
        advance_spawns();
    }
    if (!match_.ground_only() && !match_.results())
        step_transports();
    entities_.drainFacts(facts_);
}

#include "transports.inc"
#include "convoy.inc"
