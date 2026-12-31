// Local authoritative game. Reuse the arena motor, combat registry and weapon
// simulation directly. No network snapshot quantization or public lobby.
namespace assault {
// Each authored position references its own capture boundary and two
// reinforcement areas. The other floor of the lift stays out of play until
// the fight has actually reached the hoist.
const Feature &MatchState::zone(int floor) const {
    static const auto sites = [] {
        std::array<std::array<const Feature *, 4>, 6> table{};
        for (const auto &f : features()) {
            if (f.kind == "zone")
                table.at(f.floor).at(approaches[f.floor]) = &f;
            if (f.kind == "front")
                table.at(f.floor).at(f.name.back() - 'a') = &f;
        }
        return table;
    }();
    return *sites.at(floor).at(floor == stage ? line : approaches[floor]);
}
Vec3 MatchState::goal(int floor) const {
    if (floor != stage || !forward())
        return center(floor);
    auto p = zone(floor).center();
    p.y = floor == 2 && p.z >= 145 ? 940 : surface(p.x, p.z);
    return p;
}
Vec3 MatchState::base(int floor, int team, int offset) const {
    if (floor != stage || line + offset >= approaches[floor])
        return spawn(floor, team);
    auto key =
        std::string(team ? "M" : "E") + std::to_string(floor + 1) + char('a' + line + offset);
    auto p = feature(key).center();
    p.y = floor == 2 && p.z >= 145 ? 940 : surface(p.x, p.z);
    return p;
}
bool MatchState::clear_drop(Vec3 at, float radius) const {
    for (const auto &d : devices) {
        if (!d.solid || std::max(d.start.y, d.end.y) + d.size.y * .5F < at.y - .1F)
            continue;
        const auto offset = at - (d.start + d.end) * .5F;
        const auto travel = d.end - d.start;
        if (std::abs(offset.x) < radius + (std::abs(travel.x) + d.size.x) * .5F &&
            std::abs(offset.z) < radius + (std::abs(travel.z) + d.size.z) * .5F)
            return false;
    }
    return true;
}
int MatchState::pad(int team, int id) const {
    if (paired())
        return team ? 2 + (id / 2) % 2 : (upper && id % 4 == 1 ? 3 : 2);
    return std::min(stage, 5);
}
bool MatchState::active(int floor) const {
    return (stage == floor || (paired() && floor == 3)) && (floor == 6 || progress[floor] < 1.F);
}
bool MatchState::inside(Vec3 p, int floor) const {
    auto c = goal(floor);
    float x = std::abs(p.x - c.x), z = std::abs(p.z - c.z);
    if (floor == 6) {
        static const auto b = feature("Command hall").bounds();
        return p.x >= b.min.x && p.x <= b.max.x && p.z >= b.min.z && p.z <= b.max.z &&
               p.y >= 1174 && p.y <= 1196;
    }
    if (paired() && (floor == 2 || floor == 3)) {
        if (x > 24 || z > 23 || p.y < c.y - .5F || p.y > c.y + 7)
            return false;
        return x >= 16 || z >= 15 || dock == floor;
    }
    auto b = zone(floor).bounds();
    float r = (b.max.x - b.min.x) * .5F, s = (b.max.z - b.min.z) * .5F;
    if (x * x / (r * r) + z * z / (s * s) > 1)
        return false;
    if (floor == 1 && line == 1)
        return p.y >= c.y - 1 && p.y <= c.y + 25; // road, catwalks and pipe bridge
    const float h = p.z < 145 ? surface(p.x, p.z) : c.y;
    return std::abs(p.y - h) < 10;
}
// Values are fifths of a pilot. Secured zones stay locked, including each
// landing. Pay the stage bonus once when both have been secured.
int MatchState::advance(const std::array<int, 6> &weight, bool present,
                        std::array<int, 2> airLead) {
    if (time > 0)
        --time;
    if (stage == 6 && targets.front().hp <= 0)
        return 1;
    if (stage < 6) {
        for (int i = stage; i <= (paired() ? 3 : stage); ++i) {
            auto &v = progress[i];
            if (v >= 1.F)
                continue;
            // Thirty seconds of uncontested control by five pilots.
            // Additional bodies always contribute, including every grunt.
            const bool supported = airLead[i - stage] == (weight[i] < 0 ? 1 : 0);
            const float strength = weight[i] * (weight[i] < 0 ? .55F : 1.F) *
                                   (supported ? 1.15F : 1.F);
            v = std::clamp(v + strength / (paired() ? 32400.F : 45000.F), 0.F, 1.F);
            if (paired()) {
                auto &owned = i == 2 ? lower : upper;
                if (v >= 1)
                    owned = true;
            }
        }
        if (paired() ? (lower && upper) : progress[stage] >= 1) {
            time += stage == 5 && !forward() ? 180 * 60 : bonusTicks;
            if (forward()) {
                ++line;
                progress[stage] = 0;
            } else {
                stage += stage == 2 ? 2 : 1;
                line = 0;
            }
        }
    }
    return !time && !present ? -1 : 0;
}
} // namespace assault

// A downward ray can hit the terrain *inside* a tall outcrop. The motor
// rejects a position enclosed by the mesh even when the capsule touches no
// triangles. Exclude those cells from spawn selection and infantry routing.
static bool inside_assault_rock(const birch::PhysicsWorld &world, Vec3 p) {
    auto roof = world.raycast(p, {0, 512, 0});
    return roof && roof->normal.y > 0;
}

void Game::assault_spawn(int id, Chassis type) {
    auto &a = *assault_;
    int team = Match::team(id), floor = a.pad(team, id);
    auto base = a.base(floor, team);
    // The first wave climbs from the drop zone. Reinforcements enter through
    // the two gullies, falling back to the pad if the exit is under fire.
    if (!team && floor == 0 && !a.line && tick_ > 0) {
        base = id % 4 == 1 ? Vec3{-44, 0, -1118} : Vec3{42, 0, -1106};
        base.y = assault::surface(base.x, base.z);
    }
    if (Match::grunt(id) && floor == 0 && !a.line && !tick_) {
        // Fireteams leave from distinct assembly areas either side of the
        // volcanic rim. Keep the team pads clear for the first pilot wave.
        constexpr assault::Point earth[] = {{-42, -1133}, {21, -1128}, {-66, -1111}, {52, -1105},
                                            {-41, -1150}, {20, -1158}, {-68, -1151}, {74, -1134},
                                            {-47, -1179}, {31, -1170}, {-57, -1205}, {18, -1210}};
        constexpr assault::Point mars[] = {{-4, -993}, {43, -989},  {80, -997},  {-47, -986},
                                           {35, -960}, {-16, -950}, {62, -973},  {100, -954},
                                           {7, -922},  {85, -925},  {-32, -925}, {132, -946}};
        int pack = (id - Match::parkedLast - 1) / 10;
        auto pt = team ? mars[pack] : earth[pack];
        base = {pt.x, assault::surface(pt.x, pt.z), pt.z};
    }
    Vec3 pos{};
    bool found = false;
    // If an enemy pushed into the pad, use the previous safe position or
    // the next reserve line. Never put a replacement beside the attacker.
    const bool reserve = floor == a.stage && (team ? a.forward() : a.line > 0);
    float best = -1.e9F;
    Vec3 safest{};
    for (int i = 0; i < 96; ++i) {
        if (i == 48)
            base = a.base(floor, team, reserve ? (team ? 1 : -1) : 0);
        int k = (id * 17 + tick_ / 30 + i) % 48;
        pos = base + Vec3{(k % 8 - 3.5F) * 1.75F, 0, (k / 8 - 2.5F) * 1.45F};
        auto ray = arena_->physics().raycast(raised(pos, 8), {0, -16, 0});
        if (!ray || std::abs(ray->position.y - base.y) > 5)
            continue;
        pos = raised(ray->position, .14F);
        auto spec = frame(type);
        if (inside_assault_rock(arena_->physics(), raised(pos, spec.height * .5F)) ||
            arena_->physics().sweep_sphere(raised(pos, spec.radius),
                                           raised(pos, spec.height - spec.radius), spec.radius))
            continue;
        float freeSpace = 2.F, safety = 24.F;
        for (const auto &[key, other] : squad_) {
            if (int(key) == id || other.player.armor <= 0)
                continue;
            auto delta = pos - other.player.feet;
            if (std::abs(delta.y) > 10 || lengthSquared(delta) > 24 * 24)
                continue;
            if (Match::team(int(key)) != team)
                safety = std::min(safety, length(delta));
            freeSpace = std::min(freeSpace, length(horizontal(delta)) -
                                                frame(other.player.chassis).radius - spec.radius);
        }
        float score = safety + 2 * freeSpace;
        if (score > best) {
            safest = pos;
            found = true;
            best = score;
        }
        if (safety >= 24 && freeSpace > .2F)
            break;
        if (i == 47 && safety >= 24 && found && !reserve)
            break;
    }
    pos = safest;
    if (!found)
        throw std::runtime_error("Obstructed Assault spawn " + std::to_string(floor) + " team " +
                                 std::to_string(team) + " at " + std::to_string(base.y));
    spawn_actor(id, type, pos);
    auto &p = squad_.at(id).player;
    auto dir = a.goal(floor) - pos;
    p.hullYaw = p.yaw = std::atan2(dir.x, -dir.z);
    p.shieldTicks = 60;
    a.brains[id] = {};
    a.brains[id].lastSpawn = tick_;
}
void Game::start_assault() {
    using enum assault::Part;
    using Kind = assault::Kind;
    using Deployment = assault::Deployment;
    const bool remote = arena_->layout() == Arena::Layout::assaultView;
    auto previous = std::move(assault_);
    assault_ = std::make_unique<assault::MatchState>();
    auto &a = *assault_;
    static_assert(Match::lastActor < 185);
    match_ = {};
    passengers_ = {};
    airPresence_ = {};
    transports_ = {};
    match_.map = Match::Map::olympus;
    match_.local = 1;
    for (const auto &site : arena_->crossing_tanks())
        a.tanks.push_back(spawn_tank(site));
    match_.stage = Match::Stage::live;
    if (previous && !remote) {
        a.paths = std::move(previous->paths);
        a.boarding = std::move(previous->boarding);
        a.headExit = std::move(previous->headExit);
    }
    previous.reset();
    if (!remote && a.paths[0].next.empty()) {
        for (int i = 0; i <= 6; i++) {
            auto goal = assault::center(i);
            if (i == 2 || i == 3)
                goal.z -= 18;
            if (i == 6)
                goal.z -= 9;
            a.paths[i].build(arena_->physics(), i, goal);
        }
        a.boarding = a.paths[2];
        a.boarding.route({112, 940, 221});
        a.headExit = a.paths[3];
        a.headExit.route({112, 1100, 281});
    }
    if (!remote)
        a.deploy(0);
    auto device = [&](assault::Part part, Vec3 from, Vec3 to, Vec3 size) {
        assault::Device d{part, from, to, size, from, 0, 0, {}};
        if (part != vent && part != cable)
            d.solid = std::make_unique<birch::SolidBox>(
                arena_->physics(), birch::Aabb{from - size * .5F, from + size * .5F});
        a.devices.push_back(std::move(d));
    };
    auto target = [&](Kind kind, int team, int stage, Vec3 p, Vec3 half, float health,
                      Deployment deployment = Deployment::fixed) {
        a.targets.push_back(
            {kind, team, stage, p, half, p, p, health, entities_.spawn({p}), deployment});
    };
    target(Kind::core, 1, 6, assault::center(6), {8, 4, 4}, 6000);
    const auto gunship = [&](int stage, Vec3 station, Deployment deployment) {
        target(Kind::gunship, 0, stage, station, Vec3{15, 7, 10} * assault::gunshipScale, 6100,
               deployment);
    };
    device(lift, {112, 939.5F, 240}, {112, 1099.5F, 240}, {32, 1, 30});
    for (auto &f : assault::features()) {
        auto p = f.center();
        auto b = f.bounds();
        auto size = b.max - b.min;
        float ground = f.floor == 2 ? 940 : assault::surface(p.x, p.z);
        if (f.kind == "gate") {
            p.y = 948.5F;
            device(gate, p, p + Vec3{p.x < 112 ? -17.F : 17.F, 0, 0}, {16, 17, 4});
        } else if (f.kind == "shuttle") {
            device(shuttle, {82, 943, 214}, {141, 943, 214}, {24, 6, 10});
        } else if (f.kind == "shutter") {
            p.y = ground - 3;
            device(shutter, p, raised(p, 6), {std::max(1.F, size.x), 6, std::max(1.F, size.z)});
        } else if (f.kind == "vent") {
            p = {f.p[0].x, ground + 1, f.p[0].z};
            device(vent, p, p, {size.x, 8, size.x});
        } else if (f.kind == "passage" && f.floor == 2) {
            auto t = f.p[f.count - 1];
            p = {t.x, 939.5F, t.z};
            if (f.name == "A03" || f.name == "C03")
                device(f.name == "A03" ? cage : returnCar, p, raised(p, 160), {7, 1, 7});
            if (f.name == "E03")
                device(cable, raised(p, 3), raised(p, 163), {1, 1, 1});
        } else if (f.kind == "turret") {
            p = {f.p[0].x, 0, f.p[0].z};
            p.y = f.floor == 2 ? 961 : assault::surface(p.x, p.z) + 2.3F;
            target(Kind::turret, 1, f.floor < 0 ? 4 : f.floor, p, {2.4F, 2.3F, 2.4F},
                   f.floor == 2 ? 850.F : 460.F);
        } else if (f.kind == "gunship") {
            gunship(2, {p.x, 996, p.z - 54}, Deployment::freight);
        }
    }
    // Cover the climb from Earth's side of the rim. Keep the freight ship's
    // health and firing phase independent of what happens here.
    gunship(0, a.goal(0) + Vec3{0, 112, -72}, Deployment::windScoop);
    // Flank the yokes, leaving the centre aisle open for a direct core shot.
    for (float side : {-1.F, 1.F})
        target(Kind::turret, 1, 6, assault::center(6) + Vec3{side * 16, -1.7F, -6},
               {2.4F, 2.3F, 2.4F}, 360, Deployment::lastStand);
    if (remote)
        return;
    populate_drones();
    static_assert(assault::MatchState::pilots <= Match::seats);
    replace_seat(1, "Pilot", assaultKit_);
    for (int id = 2; id <= assault::MatchState::pilots; ++id)
        replace_seat(id, "", std::nullopt);
    for (int id = Match::parkedLast + 1; id <= Match::parkedLast + 2 * assault::MatchState::gruntsPerTeam; ++id)
        assault_spawn(id, Chassis::pilot);
    player_ = squad_.at(1).player;
}

void Game::assault_devices() {
    using enum assault::Part;
    auto &a = *assault_;
    const auto cycle = [&](int travel, int wait, int offset) {
        int half = travel + wait, t = (tick_ + offset) % (2 * half);
        const float u =
            std::clamp(float((t > half ? 2 * half - t : t) - wait / 2) / travel, 0.F, 1.F);
        // Accelerate away from each berth, cruise, and brake before docking.
        constexpr float edge = .12F;
        auto ease = [](float v) { return v * v / (2 * edge); };
        if (u < edge)
            return ease(u) / (1 - edge);
        if (u > 1 - edge)
            return 1 - ease(1 - u) / (1 - edge);
        return (u - edge * .5F) / (1 - edge);
    };
    for (auto &d : a.devices) {
        float t = 0;
        switch (d.part) {
        case lift:
            t = cycle(570, 300, 0);
            a.dock = t == 0 ? 2 : t == 1 ? 3 : -1;
            break;
        case gate:
            t = a.open ? std::min(1.F, (tick_ - a.breachTick) / 150.F) : 0;
            break;
        case shuttle:
            t = cycle(405, 120, -d.delay);
            break;
        case cage:
            t = 1 - cycle(570, 300, 0);
            break;
        case returnCar:
            t = cycle(425, 185, 85);
            break;
        case cable:
            t = cycle(380, 130, 0);
            break;
        case vent:
            continue;
        case shutter:
            t = std::clamp(std::min(d.until - tick_, tick_ + 480 - d.until) / 45.F, 0.F, 1.F);
            break;
        }
        Vec3 next = d.start + (d.end - d.start) * t;
        if (d.part == shutter)
            next.y = d.pos.y + std::clamp(next.y - d.pos.y, -.14F, .14F);
        Vec3 delta = next - d.pos;
        if (d.part != cable && lengthSquared(delta) < .000001F)
            continue;
        const auto old = d.pos;
        auto aboard = [&](const SquadMember &s) {
            if (!s.motor || s.player.armor <= 0)
                return false;
            auto q = s.player.feet - old;
            if (d.part == cable)
                return s.input.interact && length(q) < 3.7F;
            const float gap = q.y - d.size.y * .5F;
            const bool caught =
                delta.y > 0 && gap >= 0 && gap <= delta.y + .04F && s.motor->velocity().y <= 0;
            return std::abs(q.x) < d.size.x * .5F && std::abs(q.z) < d.size.z * .5F &&
                   ((std::abs(gap) < .12F && s.motor->velocity().y <= 1) || caught);
        };
        std::array<birch::Aabb, Match::lastActor> clear{};
        size_t count = 0;
        if (d.part == shuttle || d.part == shutter)
            for (auto &[id, s] : squad_)
                if (s.player.armor > 0 && !aboard(s))
                    clear[count++] =
                        body(s.player.feet, frame(s.player.chassis).radius, s.motor->height(), 0);
        if (d.solid && !d.solid->translate_to(next - d.size * .5F, {clear.data(), count})) {
            // Resume at the interrupted point in the shuttle cycle, never
            // warp over a blocked track on the first clear tick.
            if (d.part == shuttle)
                ++d.delay;
            continue;
        }
        d.pos = next;
        for (auto &[id, s] : squad_) {
            if (!s.motor || s.player.armor <= 0)
                continue;
            auto &p = s.player;
            if (!aboard(s))
                continue;
            auto to = p.feet + delta;
            if (d.part == cable)
                to = next - Vec3{0, 2.3F, 0};
            else
                to.y = next.y + d.size.y * .5F + .02F;
            auto state = s.motor->state();
            state.feet = to;
            state.velocity.y = 0;
            state.grounded = d.part != cable;
            if (s.motor->restore(state)) {
                p.feet = s.motor->position();
                entities_.setPosition(s.entity, p.feet);
            }
        }
    }
    for (auto &[id, s] : squad_) {
        auto &p = s.player;
        if (p.armor <= 0 || !s.motor)
            continue;
        if (p.chassis == Chassis::pilot && p.feet.y >= 939 && p.feet.y < 1103 &&
            std::abs(p.feet.x - 165) < 3.9F && std::abs(p.feet.z - 169) < 4 && tick_ % 1080 < 765)
            s.motor->add_impulse({0, std::clamp(22 - s.motor->velocity().y, 0.F, 1.1F), 0});
        if (!s.input.interact)
            continue;
        if (!a.open && a.stage == 2 && a.line >= 2 && !Match::team(int(id)) && p.feet.z > 128 &&
            p.feet.z < 146 && std::abs(std::abs(p.feet.x - 112) - 20) < 8) {
            a.open = true;
            a.breachTick = tick_;
            burst({112, 947, 142}, ember, 7);
        }
        for (auto &d : a.devices) {
            if (d.part != shutter && d.part != vent)
                continue;
            if ((d.until && d.until + 240 > tick_) || length(p.feet - d.start) > 12)
                continue;
            d.until = tick_ + (d.part == vent ? 300 : 480);
            burst(raised(d.pos, 2), ice, 2);
        }
    }
}

// A reverse flood per destination is shared by the entire column. Sample the
// actual exported collision, including interiors, separately for each storey.
void assault::Flow::build(const birch::PhysicsWorld &world, int floor, Vec3 goal) {
    left = -80;
    const int start[] = {-1248, -1220, -786, 164, 275, 556, 800};
    const int end[] = {-778, -228, 294, 298, 787, 996, 996};
    bottom = start[floor];
    width = floor >= 4 ? 251 : 193;
    depth = (end[floor] - bottom) / 2 + 1;
    next.assign(width * depth, -1);
    for (int z = start[floor]; z <= end[floor]; z += 2) {
        int row = (z - bottom) / 2;
        for (int i = 1; i < width - 1; i++) {
            float x = float(left + 2 * i), v = float(bottom + row * 2);
            float h = floor == 2 && v >= 145 ? 940 : floor == 3 ? 1100 : surface(x, v);
            if (floor == 2 && v > 224 && v < 256 && x >= 96 && x <= 128)
                continue; // The lift is a dynamic surface. Route around its footprint.
            auto ray = world.raycast({x, h + 1.1F, v}, {0, -2.6F, 0});
            if (!ray || ray->normal.y < .65F)
                continue;
            Vec3 p = ray->position;
            if (inside_assault_rock(world, raised(p, 1.F)) ||
                world.sweep_sphere(raised(p, .86F), raised(p, 2.6F), .79F))
                continue;
            next[row * width + i] = -2;
        }
    }
    route(goal);
}
Vec3 assault::Flow::route(Vec3 goal) {
    for (auto &v : next)
        if (v >= 0)
            v = -2;
    auto centerCell = [&](int n) {
        return Vec3{float(left + 2 * (n % width)), 0, float(bottom + 2 * (n / width))};
    };
    int root = -1;
    float best = 1.e9F;
    for (int n = 0; n < int(next.size()); n++)
        if (next[n] == -2) {
            float d = lengthSquared(centerCell(n) - horizontal(goal));
            if (d < best) {
                root = n;
                best = d;
            }
        }
    if (root < 0)
        throw std::runtime_error("No walkable Assault floor");
    next[root] = root;
    std::vector<int> queue{root};
    for (size_t i = 0; i < queue.size(); i++) {
        int n = queue[i];
        for (int d : {1, -1, width, -width, width + 1, width - 1, 1 - width, -1 - width}) {
            int k = n + d;
            if (k < 0 || k >= int(next.size()) || next[k] != -2)
                continue;
            if (std::abs(d) > 1 && std::abs(d) != width) {
                int step = d > 0 ? width : -width;
                if (next[n + step] == -1 || next[k - step] == -1)
                    continue;
            }
            next[k] = n;
            queue.push_back(k);
        }
    }
    return centerCell(root);
}
// Offset from the command objective. The front of the hall, compressor
// alleys, dispatch doors and reinforcement approaches each have a garrison.
// Keep the same flank assignments after capture. Only the teams that were
// contesting the centre of the room move forward to the exposed machinery.
static Vec3 summit_post(int i, bool exposed) {
    constexpr assault::Point sectors[] = {
        {0, -1},    {-25, -9}, {25, -9}, {-19, -53}, {19, -53}, {-59, -53}, {59, -53}, {-5, -78},
        {10, -120}, {0, -23},  {-54, 4}, {54, 4},    {0, 7},    {-25, 11},  {25, 11},  {-15, 28},
        {15, 28},   {-22, 47}, {22, 47}, {-58, 9},   {58, 9},   {-10, 65},  {20, 67},  {0, 80}};
    auto offset = sectors[i];
    if (exposed && i % 12 <= 2)
        offset.z += 9;
    return assault::center(5) + Vec3{offset.x, 0, offset.z};
}
void assault::MatchState::deploy(int tick) {
    stageStart = tick;
    if (stage == 1 && !forward()) {
        // Guide surviving units out of the pump galleries on three routes
        // before the push across the rail fan.
        constexpr Point crossings[] = {{47, -578}, {109, -560}, {171, -573}};
        for (int i = 0; i < 3; ++i) {
            lanes[i] = paths[1];
            laneGoals[i] = lanes[i].route({crossings[i].x, 0, crossings[i].z});
        }
    }
    if (forward()) {
        auto c = goal(stage);
        paths[stage].route(c);
        const auto b = zone(stage).bounds();
        const auto half = (b.max - b.min) * .5F;
        // Two squads take the boundary, the others contest the shoulders
        // or push beyond it. The axis turns east at the freight berth.
        constexpr Point patrol[] = {{0, 0},         {-.57F, -.18F},  {.58F, .13F},
                                    {-1.23F, .06F}, {1.24F, .21F},   {-1.62F, -1.29F},
                                    {1.7F, -1.33F}, {-.85F, -1.91F}, {.82F, -1.87F},
                                    {-.65F, 1.26F}, {.7F, 1.39F},    {.04F, -2.4F}};
        for (int i = 0; i < 24; ++i) {
            auto v = patrol[i % 12];
            Vec3 dest = c + Vec3{v.x * half.x, 0, v.z * half.z * (i < 12 ? 1.F : -1.F)};
            if (stage == 4 && line == 0)
                dest.x = std::clamp(dest.x, 96.F, 128.F);
            support[i] = paths[stage];
            posts[i] = support[i].route(dest);
        }
        return;
    }
    if (stage < 6) {
        auto c = center(stage);
        if (stage == 2)
            c.z -= 18;
        paths[stage].route(c);
    }
    if (stage == 2) {
        // Keep a lane clear through the centre for walkers. Alternate the two
        // console parties and screen their flanks from the approach berms.
        constexpr Point apron[] = {{92, 139}, {132, 139}, {71, 82}, {159, 83},
                                   {88, 110}, {134, 111}, {66, 55}, {155, 50},
                                   {100, 96}, {124, 95},  {79, 67}, {145, 72}};
        for (int i = 0; i < 12; i++) {
            support[i] = paths[2];
            posts[i] = support[i].route({apron[i].x, 940, apron[i].z});
        }
        constexpr Point gallery[] = {{112, 259}, {83, 239},  {141, 238},
                                     {78, 224},  {152, 223}, {101, 206}};
        for (int i = 0; i < 12; ++i) {
            const auto pt = gallery[i % 6];
            support[12 + i] = paths[i < 6 ? 2 : 3];
            posts[12 + i] = support[12 + i].route({pt.x, 0, pt.z});
        }
        return;
    }
    // Separate fireteams work the dry washes, near shoulder and wide ridge.
    constexpr Point foothills[] = {{15, -490},  {-13, -508}, {24, -515},  {-54, -498}, {-8, -550},
                                   {64, -546},  {52, -590},  {-31, -580}, {102, -524}, {6, -517},
                                   {-46, -612}, {13, -600},  {15, -490},  {42, -470},  {-6, -455},
                                   {86, -489},  {34, -414},  {-18, -419}, {70, -424},  {132, -466},
                                   {-48, -460}, {18, -461},  {-52, -392}, {103, -409}};
    constexpr Point dockPosts[] = {{235, 644}, {202, 650}, {230, 664}, {182, 636}, {216, 601},
                                   {172, 661}, {140, 643}, {199, 612}, {152, 595}, {113, 608},
                                   {147, 678}, {115, 577}, {235, 644}, {253, 643}, {224, 631},
                                   {268, 663}, {247, 601}, {199, 663}, {175, 649}, {128, 625},
                                   {159, 597}, {130, 671}, {225, 678}, {265, 631}};
    for (int i = 0; i < 24; ++i) {
        const int n = i % 12;
        auto c = center(stage);
        float side = i < 12 ? -1.F : 1.F;
        float x = (n % 2 ? -1.F : 1.F) * (20 + (n % 3) * 13);
        float z = side * (16 + (n / 3) * 15);
        if (stage == 0)
            c = {foothills[i].x, 0, foothills[i].z - 500};
        else if (stage == 4)
            c = {dockPosts[i].x, 0, dockPosts[i].z};
        else if (n) {
            if (stage == 1)
                c += Vec3{x * 1.65F, 0, z * 1.2F};
            else
                c += Vec3{x, 0, z};
        }
        // Respawns still come across the second bridge after the core
        // opens. The local core search grid stops short of that crossing.
        if (stage >= 5)
            c = summit_post(i, stage == 6);
        support[i] = paths[std::min(stage, 5)];
        posts[i] = support[i].route(c);
    }
}
Vec3 assault::Flow::steer(Vec3 feet, Vec3 goal) const {
    int x = int(std::round((feet.x - left) / 2)), z = int(std::round((feet.z - bottom) / 2));
    int n = -1;
    for (int r = 0; r <= 5 && n < 0; r++)
        for (int dz = -r; dz <= r && n < 0; dz++)
            for (int dx = -r; dx <= r; dx++) {
                if (x + dx <= 0 || x + dx >= width - 1)
                    continue;
                int k = (z + dz) * width + x + dx;
                if (k >= 0 && k < int(next.size()) && next[k] >= 0) {
                    n = k;
                    break;
                }
            }
    if (n < 0 || next[n] == n)
        return goal;
    n = next[n];
    if (next[n] != n)
        n = next[n];
    return {float(left + n % width * 2), feet.y, float(bottom + n / width * 2)};
}
Input Game::assault_bot(int id) {
    auto &a = *assault_;
    auto &b = a.brains[id];
    auto &p = squad_.at(id).player;
    Input in;
    const bool enemy = Match::team(id) != 0;
    auto pos = p.feet;
    int floor = a.stage;
    if (a.paired())
        floor = pos.y >= 1050 && pos.z >= 145 ? 3 : 2;
    auto c = a.goal(floor);
    float lane = float((id * 7) % 11 - 5);
    // Assign firing positions on both shoulders and leave space for the
    // assault element. Rotate packs so reinforcements approach in waves.
    int unit = (id - 1) / 2;
    int role = (unit / 5 + tick_ / 1440) % 6;
    bool covering = role < (enemy ? 3 : 2);
    if (floor == 4 || floor == 5)
        covering = (unit + tick_ / 1200) % 12 < (enemy ? 9 : 2);
    const int patrol = (tick_ + id * 97) / (Match::grunt(id) ? 346 : 234);
    float angle = unit * 2.39996F + 1.92F * patrol;
    float radius = covering ? 16.F + float(unit % 13) : 3.F + float(unit % 8);
    auto goal = c + Vec3{radius * std::cos(angle), 0, radius * std::sin(angle)};
    if (covering)
        goal.z = c.z + (enemy ? 1.F : -1.F) * ((floor >= 4 ? 26 : 13) + unit % 10);

    if (floor == 0 && enemy)
        goal.x += covering ? 10 : 0;
    auto path = &a.paths[floor];
    const bool infantry = Match::grunt(id);
    const bool dispersed = !a.paired();
    int soldier = (id - Match::parkedLast - 1) / 2;
    int age = tick_ - a.stageStart;
    if (a.forward()) {
        const int wave = (age / 900) % 12;
        int post = infantry ? (soldier / 5 + wave) % 12 : (unit + age / 690) % 12;
        if (!enemy && floor == 0 && !infantry && unit < 2)
            post = unit;
        if (!infantry && post < (enemy ? 4 : 7))
            post %= 3;
        if (a.progress[floor] > .25F && post >= 9)
            post -= 9;
        post += enemy ? 12 : 0;
        goal = a.posts[post] + Vec3{std::cos(angle) * 7.F, c.y, std::sin(angle) * 6.F};
        path = &a.support[post];
        if (a.stage == 2 && a.line == 2 && !enemy && !a.open) {
            // A console on either flank retracts both leaves.
            goal = {112 + (unit % 2 ? 20.F : -20.F), 940, 137};
            if (pos.z > 95)
                path = nullptr;
        }
    } else if (floor == 4 && !infantry && covering) {
        const int post = (enemy ? 12 : 0) + 1 + (unit + age / 720) % (enemy ? 10 : 5);
        path = &a.support[post];
        goal = a.posts[post] + Vec3{lane, c.y, 2.F * std::sin(angle)};
    } else if (floor >= 5) {
        // Five grunts per outpost plus pilots sweeping between them. Keep
        // two assault groups in the hall and rotate the covering squads.
        int post;
        if (infantry) {
            const int pack = soldier / 5;
            const int relief = age / 780 % 12;
            post = pack == relief ? 0 : pack == 0 ? relief : pack;
        } else {
            const int sweep = (unit + age / 960) % 12;
            post = unit % 4 == 0 || sweep < (enemy ? 2 : 6) ? 0 : 1 + sweep % 9;
        }
        post += enemy ? 12 : 0;
        path = &a.support[post];
        const float offset = infantry ? 6.5F : 12.F;
        const float bearing = angle + .85F * std::sin(.006F * tick_ + id);
        goal = a.posts[post] + Vec3{offset * std::cos(bearing), 0, offset * std::sin(bearing)};
        goal.y = assault::surface(goal.x, goal.z);
        // Formation offsets may fall beyond a catwalk or inside cover.
        // Anchor those slots on the walkable post instead.
        if (lengthSquared(horizontal(pos - goal)) < 16 * 16 &&
            !arena_->physics().raycast(raised(goal, 1), {0, -2, 0}))
            goal = {a.posts[post].x, goal.y, a.posts[post].z};
    } else if (dispersed && infantry) {
        int pack = soldier / 5;
        // Rotate just the point team and its relief. The other ten keep
        // their angles instead of all crossing the same patch at once.
        int relief = (age / 900) % 12;
        int post = (enemy ? 12 : 0) + (pack == relief ? 0 : pack == 0 ? relief : pack);
        if (!enemy && floor == 4 && pack == 6)
            post = 0;
        // Once the point team gets in, rifle teams close from both flanks.
        if (a.progress[floor] > .22F && pack % 4 == 3)
            post = (enemy ? 12 : 0) + 1 + (pack % 2);
        path = &a.support[post];
        float spacing = post % 12 ? 10.F : 7.F;
        goal = a.posts[post] + Vec3{spacing * std::cos(angle), 0, spacing * std::sin(angle)};
        goal.y = c.y;
    }
    if (a.paired()) {
        goal = c + Vec3{lane * 2, 0, -18.F};
        if (!enemy && floor == 2) {
            if (!a.open) {
                const int post = infantry ? soldier / 5 : unit % 2;
                path = &a.support[post];
                goal = a.posts[post] + Vec3{lane * .78F, 0, -float(unit % 5)};
                goal.y = assault::surface(goal.x, goal.z);
            } else if ((id % 4 == 1 || a.lower) && !a.upper) {
                path = &a.boarding;
                goal = {112 + lane, 940,
                        a.dock == 2 || pos.z >= 225 ? 239.F + float(unit % 4) * 2 : 221.F};
                if (pos.z >= 220)
                    path = nullptr;
            }
        }
        if (enemy) {
            int group = infantry ? (soldier / 5 + age / 780) % 6 : (unit + age / 720) % 4;
            if (!infantry && unit % 3 == 0)
                group = 0;
            int post = (floor == 2 ? 12 : 18) + group;
            path = &a.support[post];
            goal = a.posts[post] + Vec3{lane, c.y, 3.F * std::sin(angle)};
        }
        // Keep security teams at the galleries. Leave room on the deck
        // and around both landings for pilots and the boarding parties.
        if (infantry && !enemy && (soldier / 5) % 3 != 0 && a.open && pos.z > 164 && floor == 2 &&
            !a.lower) {
            float flank = (soldier / 5) % 3 == 1 ? 1.F : -1.F;
            goal = {112 + flank * (9 + soldier % 5 * 5), c.y, 175.F + (soldier / 15) * 10};
            path = nullptr;
        }
        if (pos.z >= 145 && pos.y > 944 && pos.y < 1099) {
            goal = {112 + lane * 1.87F, 0, 232.F + (unit % 5) * 4};
            path = nullptr;
        }
        if (a.upper && floor == 3 && !enemy && !a.lower && unit % 3 == 0 && pos.y >= 1099) {
            goal = {112 + lane, 1100, a.dock == 3 || pos.z >= 225 ? 240.F : 221.F};
            path = nullptr;
        }
    }
    if (floor == 1 && !a.forward() && !enemy) {
        const int route = (infantry ? soldier / 5 : unit) % 3;
        if (pos.z < a.laneGoals[route].z - 4.F) {
            path = &a.lanes[route];
            goal = a.laneGoals[route] + Vec3{lane, 0, 3};
        }
    }
    // A survivor on the lower level has to catch a car. Changing the
    // objective never teleports either side into the next fight.
    const bool transfer = a.stage >= 4 && pos.z < 300 && pos.y < 1099;
    if (transfer) {
        path = pos.z < 220 ? &a.boarding : nullptr;
        bool riding = pos.y > 944 || a.dock == 2 || pos.z >= 225;
        goal = {112 + lane * 1.7F, pos.y, riding ? 235.F + float(unit % 4) * 3 : 221.F};
    }
    const float gap = length(horizontal(goal - pos));
    const bool approach = gap > (floor == 2 || floor == 3 ? 9.F : 14.F);
    auto dest =
        path && (approach || arena_->physics().raycast(raised(pos, 1), horizontal(goal - pos)))
            ? path->steer(pos, goal)
            : goal;
    // Keep independent columns across the clear width of the main span.
    const bool crossing = floor >= 4 && (!enemy || floor > 4) && pos.z >= 318 &&
                          pos.z < (a.forward() && a.line == 0 ? 406.F : 548.F);
    if (crossing) {
        // Clear the staggered tank haulers and truss feet. The wide
        // centre gap gives Titans a straight route along the deck.
        float column = p.chassis != Chassis::pilot ? 112.F
                       : lane < -1                 ? 98.7F
                       : lane > 1                  ? 125.F
                                                   : 112.F;
        // Tuck inside the two roadside shelters before returning to
        // the outer lane, with enough lead for a sprinting pilot.
        if (column < 100 && pos.z > 383 && pos.z < 416)
            column = 105;
        if (column > 124 && pos.z > 437 && pos.z < 473)
            column = 118;
        dest = {column, pos.y, std::min(pos.z + 5, 552.F)};
        if (std::abs(column - pos.x) > 1.2F && arena_->physics().raycast(raised(pos, 1), {0, 0, 4}))
            dest.z = pos.z;
    }
    // From the top deck follow the exit through the headworks before
    // joining a bridge column. Never steer across the open freight shaft.
    if (floor >= 4 && !transfer && pos.z < 318) {
        if (pos.z < 266)
            dest = a.headExit.steer(pos, {112, 1100, 281});
        else if (pos.z < 278)
            dest = {112 + lane, pos.y, 282};
        else
            dest = {112 + lane, pos.y, 320};
    }
    Vec3 move = horizontal(dest - pos);
    if (length(move) > 1.2F)
        move = normalized(move);
    else
        move = {};
    const Vec3 eye = raised(pos, frame(p.chassis).height * .84F - p.traversal.stance * .64F);
    constexpr int coreTarget = -1, machinery = -2;
    const bool pilot = !infantry && p.chassis == Chassis::pilot;
    if (p.chassis != Chassis::pilot && bot_target_core(p, eye, in))
        return in;
    const auto &hit = p.incoming.front();
    const bool underFire = hit.visible(tick_);
    if (tick_ >= b.nextThink || (underFire && hit.tick != b.bearingTick)) {
        b.nextThink = tick_ + 6 + id % 5;
        b.bearingTick = hit.tick;
        Vec3 spread{};
        // Reserve more room for riflemen than for pilots. A pair of
        // reloading grunts must not keep every pilot from returning fire.
        std::array<int, lastDouble + 1> tracking{};
        int demolitions = 0;
        for (auto &[k, s] : squad_) {
            if (int(k) == id || s.player.armor <= 0)
                continue;
            if (Match::team(int(k)) == int(enemy) && a.brains[k].firing) {
                int target = a.brains[k].target;
                if (target > 0)
                    tracking[target] += Match::grunt(int(k)) ? 1 : 2;
                else if (target == coreTarget)
                    ++demolitions;
            }
            auto delta = pos - s.player.feet;
            float d = lengthSquared(delta);
            if (d < (infantry ? 64.F : 6.F))
                spread +=
                    horizontal(delta) * (1.F / std::max(.2F, d) - (infantry ? .015625F : .16F));
        }
        b.goal = lengthSquared(spread) > 1 ? normalized(spread) : spread;
        int target = 0;
        float best = std::numeric_limits<float>::max();
        const Vec3 facing = look(p.yaw, p.pitch);
        // The service rifle cannot hurt a walker. The Sparrow can only
        // acquire air targets, so leave those pilots on infantry duty too.
        const bool antiArmor =
            !infantry &&
            (!pilot || pilot_gun(match_.roster[id].current.anti).shot.kind != ShotKind::seeker);
        auto consider = [&](int k, const Player &other) {
            const bool walker = other.chassis != Chassis::pilot;
            if (Match::team(k) == int(enemy) || other.armor <= 0 || other.shieldTicks ||
                other.cloakTicks || other.dome || (walker && !antiArmor))
                return;
            const auto spot = raised(other.feet, frame(other.chassis).height * .55F -
                                                     other.traversal.stance * .36F);
            const Vec3 delta = spot - eye;
            const float distance = length(delta);
            if (distance > (infantry ? 72.F : walker ? 132.F : 115.F))
                return;
            const bool held = b.target == k;
            const bool responding = underFire && dot(hit.direction, delta) > .91F * distance;
            const bool moving = lengthSquared(other.velocity) > 9.F;
            const bool close = distance < (moving ? 26.F : 16.F);
            if (!held && !responding) {
                if (!close && !other.muzzleFlash && dot(facing, delta) < -.12F * distance)
                    return;
                if (tracking[k] >= (walker ? 10 : close ? 7 : infantry ? 3 : 5))
                    return;
            }
            float cost = distance * (held ? .56F : 1.F) + 3.F * tracking[k];
            if (responding)
                cost *= .35F;
            if (other.muzzleFlash || (moving && close))
                cost *= .76F;
            if (walker && pilot)
                cost *= .65F;
            if (cost >= best || smoke_obscures(eye, delta) || arena_->physics().raycast(eye, delta))
                return;
            b.aim = spot;
            b.trackedVelocity = other.velocity;
            b.walkerTarget = walker;
            target = k;
            best = cost;
        };
        for (const auto &[k, s] : squad_)
            consider(int(k), s.player);
        for (const auto &[k, copy] : doubles_)
            consider(k, copy.body);
        // A few attackers work the exposed panels. Everyone else clears
        // the room, leaving the player a shot at the core from the entrance.
        Vec3 panel = c + Vec3{lane, 1.5F, -3.F};
        if (floor == 6 && !enemy && demolitions < 3 && p.chassis == Chassis::pilot &&
            (!target || (!infantry && unit % 4 == 0)) && length(panel - eye) < 62 &&
            !arena_->physics().raycast(eye, panel - eye)) {
            b.aim = panel;
            target = coreTarget;
        } else if (!target || (id % 7 == 0 && !underFire && best > 24.F)) {
            for (auto &t : a.targets)
                if (t.hp > 0 && t.stage == a.stage && a.deployed(t) && t.team != int(enemy) &&
                    t.kind != assault::Kind::core && length(t.pos - eye) < 110 &&
                    !arena_->physics().raycast(eye, t.pos - eye)) {
                    b.aim = t.pos;
                    target = machinery;
                    break;
                }
        }
        b.firing = target != 0;
        if (target) {
            b.lastSeen = tick_;
            if (target < 0) {
                b.walkerTarget = false;
                b.trackedVelocity = {};
            }
        } else if (b.target > 0 && tick_ - b.lastSeen < 24) {
            // Keep the sight on the last visible corner through a brief
            // obstruction. Never update the track or shoot through cover.
            target = b.target;
        }
        if (target != b.target)
            b.acquired = tick_;
        b.target = target;
    }
    if (pilot) {
        const auto &kit = match_.roster[id].current;
        in.weapon = b.target > 0 && b.walkerTarget ? kit.anti : kit.primary;
    }
    // Resting guards watch the approach. Apply mouse input in the same
    // basis as a human pilot, then project motion onto the resulting view.
    Vec3 dir = b.firing ? b.aim - eye : underFire ? hit.direction : b.target ? b.aim - eye : move;
    if (b.firing && b.target > 0) {
        // Movement resolves before gunfire. Extrapolate the last visible
        // sample to that tick, then lead the weapon's actual flight time.
        const float distance = length(dir);
        const auto &shot = pilot      ? pilot_gun(in.weapon).shot
                           : infantry ? p.infantry_gun().shot
                                      : frame(p.chassis).weapons[0];
        float travel = 0;
        if (shot.kind == ShotKind::rocket)
            travel = distance / (shot.id == WeaponId::sideWinder ? 82.F : 123.F);
        else if (shot.kind == ShotKind::ray && distance > Tracer::instantRange)
            travel =
                stepSeconds * std::ceil((distance - Tracer::instantRange) / Tracer::speed_for(4));
        const float lead = (tick_ - b.lastSeen + 1) * stepSeconds + travel;
        dir += b.trackedVelocity * lead - p.velocity * stepSeconds;
    }
    if (lengthSquared(dir) < .001F)
        dir = horizontal(c - pos) + Vec3{0, 0, enemy ? -13.F : 13.F};
    if (lengthSquared(dir) > .001F) {
        float yaw = std::atan2(dir.x, -dir.z);
        float pitch = std::atan2(dir.y, length(horizontal(dir)));
        const float distance = length(dir);
        if (b.firing) {
            const float phase = tick_ * .11F + id * 2.4F;
            const float error =
                (infantry ? .32F : .16F) / std::max(4.F, distance) + (infantry ? .017F : .009F);
            yaw += error * (.65F * std::sin(phase) + .35F * std::sin(phase * 1.73F));
            pitch += .66F * error * std::cos(phase * .83F);
        }
        // Correct the visible sight, including the previous round's recoil.
        const float turn = flight::wrap(p.yaw + p.aimDrift - yaw);
        const float rise = pitch - (p.pitch + p.aimKick);
        const float yawLimit =
            underFire || (b.firing && distance < 12.F) ? .15F : pilotProfile.yawLimit;
        in.yawDelta = std::clamp(turn, -yawLimit, yawLimit);
        in.pitchDelta = std::clamp(rise, -pilotProfile.pitchLimit, pilotProfile.pitchLimit);
        const int reaction =
            (underFire || distance < 15.F ? 14 : 27) + (infantry ? 11 : 0) + id % 7;
        const int elapsed = tick_ - b.acquired - reaction;
        const bool linedUp =
            std::abs(turn - in.yawDelta) < .035F && std::abs(rise - in.pitchDelta) < .035F;
        in.focus = b.firing && (distance > 18.F || b.walkerTarget);
        in.fire = b.firing && elapsed >= 0 && linedUp &&
                  (infantry || b.walkerTarget ||
                   elapsed % pilotProfile.cycleTicks < pilotProfile.burstTicks + 4);
        if (in.fire && pilot && !b.walkerTarget && b.target > 0 && distance < 1.8F &&
            !p.meleeCooldown)
            in.melee = true;
        if (in.fire && p.chassis == Chassis::pilot && p.infantry_gun().semiAuto &&
            (p.triggerHeld || p.cooldown[0] > 1 || p.burstRemaining || p.reloadTicks > 1 ||
             p.equipTicks > 1))
            in.fire = false;
    }
    // Use short, committed bounds instead of standing in firing lines.
    // Search both sides of the line of fire for a new angle or a reload
    // position. Reject blind steps into shafts, over railings or off docks.
    const bool onCar = transfer || floor == 2 || floor == 3
                           ? pos.z > 220 && pos.z < 259 && std::abs(pos.x - 112) < 18
                           : false;
    if (tick_ >= b.nextMove && !onCar) {
        const bool stuck = lengthSquared(horizontal(pos - b.sample)) < 2.F && gap > 6;
        b.nextMove = tick_ + 34 + id % 23;
        b.sample = pos;
        b.evade = {};
        if ((b.firing && b.target > 0) || stuck || underFire) {
            const Vec3 towards = horizontal(b.firing    ? b.aim - eye
                                            : underFire ? hit.direction
                                                        : move);
            const float range = length(towards);
            const Vec3 axis = range > .1F ? towards * (1.F / range) : Vec3{0, 0, 1};
            Vec3 side{axis.z, 0, -axis.x};
            const bool retreat = p.reloadTicks || p.armor < frame(p.chassis).armor * .46F ||
                                 (b.walkerTarget && range < 14);
            float best = -10;
            for (int i = 0; i < 4; i++) {
                float sign = ((id + patrol + i) % 2) ? 1.F : -1.F;
                const Vec3 v = normalized(side * sign + axis * (retreat ? -.83F
                                                                : i < 2 ? .5F
                                                                        : -.64F));
                const float strideLength = p.chassis == Chassis::pilot ? 4.8F : 6.4F;
                auto step = pos + v * strideLength;
                auto landing = arena_->physics().raycast(raised(step, 3), {0, -5.6F, 0});
                if (!landing || landing->normal.y < .7F)
                    continue;
                auto q = landing->position;
                if (arena_->physics().sweep_sphere(raised(pos, 1.75F), raised(q, 1.75F),
                                                   p.chassis == Chassis::pilot ? .37F : 1.4F))
                    continue;
                if (floor == 3 && std::abs(q.x - 112) < 17 && std::abs(q.z - 240) < 16 &&
                    a.dock != 3)
                    continue;
                bool protectedSide = b.firing && arena_->physics().raycast(
                                                     raised(q, 1.24F), b.aim - raised(q, 1.24F));
                const float value = (protectedSide == retreat ? 1.5F : 0.F) + dot(v, b.goal) +
                                    dot(v, move) * (stuck ? .05F : .72F) - .1F * i;
                if (value > best) {
                    best = value;
                    b.evade = v;
                }
            }
            b.clearUntil = tick_ + (stuck ? 29 : 22 + id % 19);
        }
    }
    if (!onCar && tick_ < b.clearUntil && lengthSquared(b.evade) > .1F)
        move = b.evade + move * (approach ? .55F : .08F);
    move += b.goal * (onCar ? .24F : crossing ? .22F : infantry && dispersed ? 1.18F : .7F);
    if (infantry && b.lastSpawn == 0 && !b.firing && tick_ < (soldier / 5) * 38 + soldier % 5 * 10)
        move = {};
    // A pilot waiting for touchdown holds just outside the landing ring.
    // Keep the freight route while riding a lift or on another floor.
    if (pilot && !onCar) {
        if (const auto at = bot_deployment(id, in, !transfer)) {
            auto approachDrop = horizontal(*at - pos);
            if (std::abs(at->y - pos.y) < 12.F && lengthSquared(approachDrop) < 100.F * 100.F)
                move = lengthSquared(approachDrop) > 3.7F * 3.7F ? normalized(approachDrop) : Vec3{};
        }
    }
    const auto heading = flight::predict_look(p, in.yawDelta, in.pitchDelta, false).yaw;
    in.forward = dot(move, look(heading));
    in.right = dot(move, screen_right(heading));
    in.sprint = !in.fire && !infantry && in.forward > .45F;
    // Holding interact while driving means dismount, even near the gate.
    in.interact |= p.chassis == Chassis::pilot && floor == 2 && !a.open &&
                   pos.z > 128 && pos.z < 146 && !enemy;
    in.reload = !p.ammo && (in.weapon < 0 || in.weapon == p.selected);
    in.jump = !onCar && lengthSquared(move) > .5F && length(horizontal(p.velocity)) < 1 &&
              (tick_ + id * 3) % 66 == 0;
    if (!infantry) {
        const auto target = b.firing && b.target > 0 ? squad_.find(b.target) : squad_.end();
        const auto *contact = target == squad_.end() ? nullptr : &target->second.player;
        if (p.chassis == Chassis::viper)
            viper_aim(in, p);
        else if (!pilot)
            bot_kit(*this, in, p, contact, !onCar && gap < 6, underFire);
        else if (!in.interact && !match_.roster[id].drop)
            bot_hero(in, p, contact, underFire);
    }
    return in;
}
bool Game::assault_hit(birch::EntityHandle id, float damage) {
    for (auto &t : assault_->targets)
        if (t.entity == id) {
            if (t.team == Match::team(player_.actor) || t.hp <= 0 || !assault_->deployed(t) ||
                (t.kind == assault::Kind::core && assault_->stage != 6))
                return true;
            player_.hits.confirm(tick_, HitKind::titan, std::min(t.hp, damage));
            sounds_.hit = true;
            t.hp -= damage;
            burst(t.pos, t.hp <= 0 ? ember : gold, t.hp <= 0 ? 11.F : 1.F);
            if (t.hp <= 0)
                sounds_.blast = true;
            return true;
        }
    return false;
}
assault::Tank Game::spawn_tank(const assault::TankSite &site) {
    // Inset the physical hull slightly so the weapon proxy wins the terrain cast.
    constexpr Vec3 hull{4.1F, 6.5F, 4.1F};
    const auto center = raised(site.pos, -.5F);
    return {site, entities_.spawn({site.pos}),
            std::make_unique<birch::SolidBox>(arena_->physics(),
                                              birch::Aabb{center - hull, center + hull})};
}

void Game::damage_tanks(birch::EntityHandle direct, float damage, Vec3 point, float radius,
                        float radial) {
    for (auto &tank : assault_ ? assault_->tanks : rangeTanks_) {
        if (tank.hp <= 0)
            continue;
        float amount = damage;
        if (direct != tank.entity) {
            if (radius <= 0)
                continue;
            const auto p = tank.site.pos;
            const auto nearest = Vec3{std::clamp(point.x, p.x - tank.half.x, p.x + tank.half.x),
                                      std::clamp(point.y, p.y - tank.half.y, p.y + tank.half.y),
                                      std::clamp(point.z, p.z - tank.half.z, p.z + tank.half.z)};
            const float distance = length(nearest - point);
            if (distance >= radius ||
                (distance > .01F && (arena_->physics().raycast(point, nearest - point) ||
                                     blocked_by_barrier(point, nearest, pilot_))))
                continue;
            amount = radial * (1.F - distance / radius);
        }
        if (amount <= 0)
            continue;
        if (pilot_.generation) {
            player_.hits.confirm(tick_, HitKind::titan, std::min(tank.hp, amount));
            sounds_.hit = true;
        }
        tank.hp = std::max(0.F, tank.hp - amount);
    }
}

void Game::pressure_wave(birch::EntityHandle source, Vec3 origin, float radius, float damage) {
    const auto pressure = [&](Vec3 p) {
        const float scale = std::max(0.F, 1.F - length(p - origin) / radius);
        return damage * scale * scale;
    };
    // The solo pilot is separate from the range dummies in squad_.
    if (firing_range()) {
        const auto at = raised(player_.feet, body_height() * .5F);
        if (const float amount = pressure(at); amount > 0)
            hurt(source, amount, 0, origin - at);
    }
    for (auto &[id, member] : squad_) {
        const auto &p = member.player;
        const auto at = raised(p.feet, frame(p.chassis).height * .5F);
        const float amount = pressure(at);
        if (amount > 0 && p.armor > 0)
            hurt_member(member, source, amount, 0, origin - at);
    }
    for (auto &d : drones_)
        if (d.health > 0)
            drone_hit(d, pressure(d.position), source, 0);
    for (auto &t : transports_)
        if (t.active())
            damage_transport(t, pressure(t.position), 0);
    for (auto &e : effects_)
        if (e.kind == FieldKind::mine && e.durability > 0 && pressure(e.point) > 0)
            damage_mine(e.entity, pressure(e.point));
}

// Resolve after all borrowed shooter slots have been restored. This is a neutral
// pressure wave, never a weapon splash, so it cannot damage any other vessel.
void Game::resolve_tanks() {
    for (auto &tank : assault_ ? assault_->tanks : rangeTanks_) {
        if (tank.hp > 0 || !tank.solid)
            continue;
        tank.solid.reset();
        const auto origin = tank.site.pos;
        pressure_wave(tank.entity, origin, tank.blastRadius, tank.blastDamage);
        entities_.destroy(tank.entity);
        burst(origin, ember, tank.blastRadius, Contact::standard, tank.blastScale);
        sounds_.blast = true;
    }
}

void Game::assault_battery() {
    auto &a = *assault_;
    using enum assault::Kind;
    std::erase_if(a.shots, [&](auto &s) { return tick_ - s.tick > 10; });
    int index = 0;
    for (auto &t : a.targets) {
        index++;
        if (t.kind == core || t.hp <= 0)
            continue;
        if (t.stage != a.stage || !a.deployed(t) || (a.stage == 2 && !a.battery()))
            continue;
        if (t.deployment == assault::Deployment::lastStand && tick_ - a.stageStart < 3 * 60)
            continue;
        if (t.kind == gunship) {
            t.pos = t.home + Vec3{18 * std::sin(tick_ * .003F), 2 * std::sin(tick_ * .019F),
                                  4 * std::cos(tick_ * .006F)};
            entities_.setPosition(t.entity, t.pos);
        }
        int rate = t.kind == gunship ? 11 : 40;
        if ((tick_ + index * 13) % rate)
            continue;
        assault::Target *rival = nullptr;
        if (a.stage == 2 && (tick_ / rate + index) % 7 != 0)
            for (auto &r : a.targets)
                if (r.stage == 2 && r.team != t.team && r.hp > 0 &&
                    (!rival || length(r.pos - t.pos) < length(rival->pos - t.pos)))
                    rival = &r;
        const bool siege = t.kind == gunship && t.volleys >= 2 &&
                           tick_ - t.lastCannon >= assault::cannonReload;
        if (rival) {
            t.aim = rival->pos;
            rival->hp -= siege ? 240.F : t.kind == gunship ? 39.F : 13.F;
            if (rival->hp <= 0) {
                burst(rival->pos, ember, 13);
                sounds_.blast = true;
            }
        } else {
            SquadMember *victim = nullptr;
            const float range = t.kind == gunship ? 170.F : 100.F;
            float best = range;
            int bestPriority = -1;
            for (auto &[id, s] : squad_) {
                if (Match::team(int(id)) == t.team || s.player.armor <= 0 || s.player.shieldTicks)
                    continue;
                auto q = raised(s.player.feet, 1.2F);
                if (t.kind == gunship && q.z < t.pos.z + t.half.z)
                    continue;
                // Support the contested ground without firing into reinforcement areas.
                int priority = 0;
                if (t.deployment == assault::Deployment::windScoop) {
                    if (Match::parked(int(id)) || s.player.dome || s.player.critical ||
                        lengthSquared(horizontal(q - a.goal(0))) > 55.F * 55.F)
                        continue;
                    // Clear the point before screening its approaches. A single
                    // walker outside the ring must not absorb the whole escort.
                    priority = (a.inside(s.player.feet, 0) ? 2 : 0) +
                               (s.player.chassis == Chassis::pilot ? 1 : 0);
                }
                if (t.deployment == assault::Deployment::lastStand && !a.inside(s.player.feet, 6))
                    continue;
                float dist = length(q - t.pos);
                if (dist > range || priority < bestPriority ||
                    (priority == bestPriority && dist > best) ||
                    arena_->physics().raycast(t.pos, q - t.pos))
                    continue;
                bool hidden = false;
                for (auto &d : a.devices)
                    if (d.part == assault::Part::vent && d.until > tick_) {
                        auto v = q - t.pos;
                        auto closest = t.pos + v * std::clamp(dot(d.pos - t.pos, v) /
                                                                  std::max(.01F, lengthSquared(v)),
                                                              0.F, 1.F);
                        hidden |= length(closest - d.pos) < 11;
                    }
                if (hidden)
                    continue;
                t.aim = q;
                victim = &s;
                best = dist;
                bestPriority = priority;
            }
            if (!victim)
                continue;
            hurt_member(*victim, t.entity, siege ? 240.F : 24.F, 0, t.pos - t.aim);
            if (siege) {
                // The primary hit was resolved above. Terrain shields nearby
                // enemies from the blast, and the escort never harms allies.
                for (auto &[id, other] : squad_) {
                    const auto &p = other.player;
                    if (&other == victim || Match::team(int(id)) == t.team || p.armor <= 0 ||
                        p.shieldTicks || p.dome || p.critical)
                        continue;
                    const auto delta = raised(p.feet, 1.2F) - t.aim;
                    const float distance = length(delta);
                    if (distance >= assault::cannonRadius ||
                        (distance > .01F && arena_->physics().raycast(t.aim, delta)))
                        continue;
                    hurt_member(other, t.entity, 160.F * (1.F - distance / assault::cannonRadius),
                                0, -delta);
                }
            }
        }
        if (t.kind == gunship) {
            ++t.volleys;
            t.lastVolley = tick_;
            const auto muzzle = t.muzzle(t.volleys % 2 ? -1.F : 1.F);
            a.shots.push_back({muzzle, t.aim, tick_, t.team});
            if (siege) {
                t.lastCannon = tick_;
                a.shots.push_back({t.cannon(), t.aim, tick_, t.team, true});
                for (float side : {-1.F, 1.F})
                    burst(t.aim + Vec3{side * 5.F, 4, 0}, ember, 11.F);
                burst(raised(t.aim, 11.F), gold, 14.F);
                burst(t.aim, ember, 38.F);
            } else if (t.volleys % 5 == 1) {
                burst(raised(t.aim, 6.F), gold, 11.F);
                burst(t.aim, ember, assault::gunshipBlastRadius);
            } else {
                burst(t.aim, ember, 7.F);
            }
        } else {
            a.shots.push_back({t.pos, t.aim, tick_, t.team});
            burst(t.aim, ember, 1.6F);
        }
    }
}

void Game::step_assault() {
    if (phase_ != Phase::active) {
        sounds_ = {};
        age_effects();
        return;
    }
    auto &a = *assault_;
    ++tick_;
    match_.elapsed = tick_;
    sounds_ = {};
    player_ = {};
    pilot_ = {};
    age_effects();
    auto &local = squad_.at(match_.local);
    for (auto &[key, s] : squad_)
        s.player.dome = decay(s.player.dome);
    step_heroes();
    // Boarding moves the walker between the parked and pilot slots. Iterate
    // controllers explicitly so a parked chassis never receives a second turn.
    for (int id = 1; id <= assault::MatchState::pilots; ++id) {
        auto &s = squad_.at(id);
        const auto &seat = match_.roster[id];
        const bool human = seat.human && seat.ready && !seat.disconnected && !a.autoplay;
        s.cues = {};
        if (!human) {
            s.deployment = -1;
            s.input = s.player.armor > 0 ? assault_bot(id) : Input{};
        } else if (s.input.loadout >= 0) {
            const auto kit = Loadout::unpack(std::exchange(s.input.loadout, -1));
            if (kit.valid()) {
                if (id == match_.local && !match_.online)
                    assaultKit_ = kit;
                queue_loadout(id, kit);
            }
        }
        step_control(id);
        bots_[id].humanInput = human;
    }
    match_.localEquipTicks = equip_window_ticks(match_.local);
    for (int id = Match::parkedLast + 1; id <= Match::parkedLast + 2 * assault::MatchState::gruntsPerTeam; ++id) {
        auto &s = squad_.at(id);
        if (s.player.armor <= 0) {
            auto &b = a.brains[id];
            if (!b.death)
                b.death = tick_;
            if (tick_ - b.death < a.respawn_delay(Match::team(id)))
                continue;
            assault_spawn(id, Chassis::pilot);
        }
        s.cues = {};
        s.input = assault_bot(id);
    }
    assault_devices();
    for (auto &[id, s] : squad_) {
        if (Match::parked(int(id)) || s.player.armor <= 0 || s.player.critical)
            continue;
        exchange(s);
        advance_player(s.input);
        auto p = player_.feet;
        if ((p.z >= 785 && p.y < assault::surface(p.x, p.z) - 18) ||
            (p.z > 315 && p.z < 563 && p.y < assault::surface(p.x, p.z) - 50) ||
            (p.z >= 563 && p.y < assault::surface(p.x, p.z) - 42) || p.y < 360 ||
            (p.z > 145 && p.z < 300 && p.y < 925)) {
            entities_.changeHealth(pilot_, -player_.armor);
            player_.armor = 0;
        }
        exchange(s);
    }
    update_drones();
    step_match_combat();
    resolve_tanks();
    assault_battery();
    count_air();
    std::array<int, 6> weight{};
    std::array<int, Match::seats + 1> occupied{};
    bool present = false;
    std::erase_if(allies_, [this](const auto &ally) { return !squad_.contains(ally.first); });
    for (auto &[key, s] : squad_) {
        int id = int(key);
        auto &p = s.player;
        if (id != match_.local)
            allies_[key] = p;
        if (p.armor <= 0 || Match::parked(id))
            continue;
        for (int i = a.stage; i <= (a.paired() ? 3 : a.stage); i++) {
            if (!a.active(i) || !a.inside(p.feet, i))
                continue;
            if (!Match::team(id)) {
                present = true;
                if (id <= Match::seats)
                    occupied[id] = i + 1;
            }
            if (i < 6)
                weight[i] += (Match::team(id) ? -1 : 1) * (Match::grunt(id)              ? 1
                                                           : p.chassis == Chassis::pilot ? 5
                                                                                         : 10);
        }
    }
    bool blast = sounds_.blast;
    sounds_ = local.cues;
    sounds_.blast |= blast;
    auto before = a.stage;
    const int oldLine = a.line;
    const auto previous = a.progress;
    int result = a.advance(weight, present, {match_.flags[0].airLead, match_.flags[1].airLead});
    const bool changed = before != a.stage || oldLine != a.line;
    for (int id = 1; id <= Match::seats; id += 2) {
        const int zone = occupied[id] - 1;
        if (zone >= 0 && zone < 6 && previous[zone] < 1 && (changed || a.progress[zone] >= 1))
            grant_points(id, 0, 5);
    }
    if (changed) {
        sounds_.advance = true;
        a.deploy(tick_);
        airPresence_ = {};
        match_.flags = {};
        assign_flights();
    }
    if (!result)
        step_transports();
    kills_ = match_.roster[match_.local].kills;
    for (int id = 1; id <= assault::MatchState::pilots; ++id) {
        auto &pilot = squad_.at(id).player;
        pilot.points = match_.roster[id].points;
        pilot.awards = match_.roster[id].awards;
    }
    player_ = local.player;
    if (result) {
        phase_ = result > 0 ? Phase::victory : Phase::defeat;
        if (result > 0) {
            auto core = assault::center(6);
            for (int i = -4; i <= 4; i++)
                burst(core + Vec3{i * 4.F, 3.F * float(i % 3), i * 1.2F}, ember, 14);
            sounds_.blast = true;
        }
    }
    entities_.drainFacts(facts_);
}
void check_assault(bool fullRound) {
    Arena map(Arena::Layout::assault);
    auto game = std::make_unique<Game>(map, Chassis::pilot);
    auto &g = *game;
    auto &a = *g.assault_;
    auto require = [](bool ok, const char *msg) {
        if (!ok)
            throw std::runtime_error(msg);
    };
    require(g.squad_.size() == 72, "Assault roster");
    for (int team : {0, 1}) {
        int pilots = 0, grunts = 0, fighters = 0, scouts = 0, strikes = 0;
        for (const auto &[id, member] : g.squad_)
            if (Match::team(int(id)) == team)
                Match::grunt(int(id)) ? ++grunts : ++pilots;
        for (const auto &d : g.drones_)
            if (d.team == team && d.health > 0 && map.inside(d.position, 4.F)) {
                fighters += d.hornet();
                strikes += d.harpoon();
                scouts += d.locust();
            }
        require(pilots == 6 && grunts == 30 && fighters == 12 && strikes == 1 && scouts == 3,
                "Assault team composition");
    }
    using Deployment = assault::Deployment;
    const auto findGunship = [&](Deployment deployment) -> const assault::Target & {
        for (const auto &t : a.targets)
            if (t.kind == assault::Kind::gunship && t.deployment == deployment)
                return t;
        throw std::runtime_error("Missing Assault gunship");
    };
    const auto &escort = findGunship(Deployment::windScoop);
    const auto &freight = findGunship(Deployment::freight);
    const auto hittable = [&](const assault::Target &t) {
        return g.trace(t.pos - Vec3{0, 0, t.half.z + 6}, t.pos).entity == t.entity;
    };
    require(hittable(escort) && !hittable(freight), "Opening escort only");
    auto &defender = g.squad_.at(2).player;
    defender.feet = a.goal(0);
    defender.shieldTicks = 0;
    const float before = defender.armor + defender.shields.charge;
    for (g.tick_ = 1; g.tick_ <= 11; ++g.tick_)
        g.assault_battery();
    require(defender.armor + defender.shields.charge < before && a.progress[0] == 0,
            "Opening escort fires on defenders without capturing");
    const auto checkVolley = [&](const assault::Target &ship, int number) {
        const float side = number % 2 ? -1.F : 1.F;
        require(ship.volleys == number && !a.shots.empty() &&
                    length(a.shots.back().from - ship.muzzle(side)) < .25F &&
                    a.shots.back().to.z > a.shots.back().from.z,
                "Forward fire from alternating Gatling muzzles");
    };
    checkVolley(escort, 1);
    require(!g.bursts_.empty() && g.bursts_.back().radius == assault::gunshipBlastRadius,
            "Heavy gunship impact");
    for (; g.tick_ <= 22; ++g.tick_)
        g.assault_battery();
    checkVolley(escort, 2);
    auto &nearby = g.squad_.at(4).player;
    auto &friendly = g.squad_.at(3).player;
    nearby.feet = friendly.feet = defender.feet + Vec3{0, 0, 3};
    nearby.shieldTicks = friendly.shieldTicks = 0;
    const auto nearbyHp = nearby.armor + nearby.shields.charge;
    const auto friendlyHp = friendly.armor + friendly.shields.charge;
    for (; g.tick_ <= 33; ++g.tick_)
        g.assault_battery();
    require(escort.volleys == 3 && !a.shots.empty() && a.shots.back().cannon &&
                escort.breech().y < escort.pos.y - escort.half.y &&
                length(a.shots.back().from - escort.cannon()) < .25F &&
                nearby.armor + nearby.shields.charge < nearbyHp &&
                friendly.armor + friendly.shields.charge == friendlyHp,
            "Centre cannon splash must spare Earth");
    a.progress[0] = .99999F;
    require(!a.advance({1}, true) && a.line == 1 && !hittable(escort) && !hittable(freight),
            "Escort leaves at Wind Scoop capture");
    a.stage = 2;
    a.line = 0;
    require(!hittable(freight), "No early freight escort");
    ++a.line;
    require(!hittable(escort) && hittable(freight) && freight.hp == 6100,
            "Independent freight gunship");
    for (int n = 0; n < 22 && !freight.volleys; ++n) {
        ++g.tick_;
        g.assault_battery();
    }
    checkVolley(freight, 1);
    for (int n = 0; n < 24 && freight.volleys < 3; ++n) {
        ++g.tick_;
        g.assault_battery();
    }
    require(freight.volleys == 3 && freight.lastCannon == g.tick_ && a.shots.back().cannon,
            "Freight cannon attack");
    g.tick_ = 0;
    a.stage = a.line = 0;
    a.time = a.startTicks;
    a.shots.clear();
    // Exercise a complete sequence, including partial holds and elapsed time,
    // through the same clock and capture code used in combat.
    assault::MatchState trial;
    int elapsedTicks = 0;
    while (trial.stage < 6 && elapsedTicks < 16 * 60 * 60) {
        std::array<int, 6> advantage{};
        advantage[trial.stage] = 25;
        if (trial.paired())
            advantage[3] = 25;
        require(trial.advance(advantage, true) == 0, "Premature Assault result");
        ++elapsedTicks;
    }
    require(trial.stage == 6 && trial.time + elapsedTicks == 45 * 60 * 60,
            "Front order and bonus budget");
    // Exercise every authored reinforcement position, including both storeys.
    int steps = 0;
    for (int stage : {0, 1, 2, 4, 5}) {
        a.stage = stage;
        for (a.line = 0; a.line <= a.approaches[stage]; ++a.line) {
            ++steps;
            auto earth = a.base(stage, 0), mars = a.base(stage, 1), pos = a.goal(stage);
            require(length(earth - pos) > 65 && length(mars - pos) > 65 &&
                        length(earth - mars) > 125,
                    "Assault spawn setback");
            for (int id : {1, 2, 3, 4, 9, 12, 65, 66})
                g.assault_spawn(id, id == 9 || id == 12 ? Chassis::light : Chassis::pilot);
        }
    }
    require(steps == 15, "Assault fronts");
    std::cout << "Checked " << steps << " consecutive attacks and both spawn areas" << std::endl;
    a.stage = 2;
    a.line = a.approaches[2];
    a.deploy(g.tick_);
    a.upper = true;
    g.assault_spawn(1, Chassis::pilot);
    require(g.squad_.at(1).player.feet.y > 1099, "E4 upper spawn");
    a.upper = false;
    // Follow the same road segments that the editor exported. The ascent
    // must be walkable without a jump kit, including its lower and upper seams.
    auto &rider = g.squad_.at(1);
    bool first = true, stairsClear = true;
    for (auto &f : assault::features()) {
        if (f.kind != "road")
            continue;
        if (first) {
            auto p = f.p[0];
            require(rider.motor->teleport({p.x, assault::surface(p.x, p.z) + .05F, p.z}),
                    "Rail road start");
            first = false;
        }
        auto q = f.p[1];
        Vec3 goal{q.x, assault::surface(q.x, q.z), q.z};
        for (int t = 0; t < 600; ++t) {
            auto dir = horizontal(goal - rider.motor->position());
            if (length(dir) < .5F)
                break;
            rider.motor->fixed_step({.direction = normalized(dir)}, stepSeconds);
        }
        auto pos = rider.motor->position();
        if (length(pos - goal) >= 1.2F) {
            std::cout << "Road obstruction " << pos.x << "," << pos.y << "," << pos.z << std::endl;
            stairsClear = false;
            break;
        }
    }
    require(!first && stairsClear, "Walk the breach road");
    // Riders in the four mechanical shafts share the same device cycle.
    float heights[4] = {};
    auto board = [&](int k) {
        auto &s = g.squad_.at(3 + k * 2);
        auto route = assault::feature(std::array{"A03", "C03", "D03", "E03"}[k]);
        auto tip = route.p[route.count - 1];
        require(s.motor->teleport({tip.x, 940.05F, tip.z}), "Service shaft entry");
        s.input.interact = true;
        s.player.feet = s.motor->position();
    };
    for (int k = 1; k < 4; ++k)
        board(k);
    require(rider.motor->teleport({112, 940.05F, 240}), "Board elevator");
    rider.player.feet = rider.motor->position();
    for (g.tick_ = 1; g.tick_ <= 1740; ++g.tick_) {
        g.assault_devices();
        for (int k = g.tick_ <= 870 ? 1 : 0; k < 4; ++k) {
            auto &s = g.squad_.at(3 + k * 2);
            s.motor->fixed_step({}, stepSeconds);
            s.player.feet = s.motor->position();
            heights[k] = std::max(heights[k], s.player.feet.y);
        }
        if (g.tick_ == 870)
            board(0);
        rider.motor->fixed_step(
            {.direction = g.tick_ > 230 && g.tick_ < 265 ? Vec3{1, 0, 0} : Vec3{}}, stepSeconds);
        rider.player.feet = rider.motor->position();
        if (g.tick_ == 870) {
            std::cout << "Freight deck rider " << rider.player.feet.x << "," << rider.player.feet.y
                      << std::endl;
            require(rider.player.feet.y > 1099 && rider.player.feet.x > 113,
                    "Moving deck carry and strafe");
            require(a.inside(rider.player.feet, 3) && !a.inside(rider.player.feet, 2),
                    "Dock capture");
        }
    }
    std::cout << "Shaft peaks A/C/D/E " << heights[0] << "," << heights[1] << "," << heights[2]
              << "," << heights[3] << std::endl;

    a.time = 0;
    require(!a.advance({}, true) && a.advance({}, false) == -1, "Overtime clearance");
    a.progress[2] = .99999F;
    require(!a.advance({0, 0, 1}, true) && a.stage == 2 && a.lower, "Lower capture");
    require(!a.advance({0, 0, -200}, true) && a.progress[2] == 1 && !a.active(2) && a.active(3),
            "Captured landing must stay locked");
    a.progress[3] = .99999F;
    require(!a.advance({0, 0, 1, 1}, true) && a.stage == 4 && a.time == a.bonusTicks,
            "Dual capture bonus");
    for (const auto &t : a.targets)
        if (t.deployment == Deployment::lastStand)
            require(!hittable(t), "Last stand is hidden before demolition");
    a.stage = 6;
    a.line = 0;
    a.deploy(g.tick_);
    require(a.inside({90, 1175, 944}, 6) && !a.inside({70, 1175, 944}, 6), "Hall overtime");
    a.time = 900;
    auto &core = a.targets.front();
    auto probe = g.trace({114, 1176.5F, 903}, core.pos);
    std::cout << "Core impact " << probe.point.x << "," << probe.point.y << "," << probe.point.z
              << std::endl;
    require(probe.entity == core.entity, "Clear shot to core");
    g.assault_spawn(1, Chassis::pilot);
    auto &shooter = g.squad_.at(1);
    require(shooter.motor->teleport({114, 1175.05F, 903}), "Command hall firing position");
    shooter.player.feet = shooter.motor->position();
    shooter.player.yaw = 3.14159F;
    shooter.player.pitch = .1F;
    shooter.player.shieldTicks = 0;
    const auto armour = shooter.player.armor + shooter.player.shields.charge;
    for (; g.tick_ < a.stageStart + 180; ++g.tick_)
        g.assault_battery();
    require(shooter.player.armor + shooter.player.shields.charge == armour, "Core gun warmup");
    for (; g.tick_ < a.stageStart + 220; ++g.tick_)
        g.assault_battery();
    require(shooter.player.armor + shooter.player.shields.charge < armour, "Core guns cover hall");
    int guns = 0;
    for (const auto &t : a.targets)
        if (t.deployment == Deployment::lastStand) {
            require(t.team == 1 && hittable(t) && length(t.pos - t.aim) > 1 &&
                        g.assault_hit(t.entity, t.hp) && !hittable(t),
                    "Destroy active Mars gun");
            ++guns;
        }
    require(guns == 2 && core.hp == 6000, "Independent last stand guns");
    std::cout << "Checked Wind Scoop escort, freight handoff and core guns" << std::endl;
    for (int i = 0; i < 20; i++)
        g.step({.fire = true});
    std::cout << "Pilot fire core HP " << core.hp << std::endl;
    require(core.hp < 6000, "Live core damage");
    const auto afterBurst = core.hp;
    a.autoplay = true;
    for (int i = 0; i < 180; ++i)
        g.step({});
    std::cout << "Bot fire core HP " << core.hp << " aim " << a.brains[1].aim.y << " ammo "
              << shooter.player.ammo << " pitch " << shooter.player.pitch << std::endl;
    require(core.hp < afterBurst, "Attacking bot must aim at the exposed core");
    a.autoplay = false;
    for (int id : {2, 4, 6}) {
        // Start the guard drill with living, fully equipped defenders.
        g.assault_spawn(id, Chassis::pilot);
        g.match_.roster[id].respawn = 0;
        auto &guard = g.squad_.at(id);
        Vec3 spot{114.F + (id - 4) * 1.9F, 1175.05F, 889};
        require(guard.motor->teleport(spot), "Command guard entry");
        guard.player.feet = guard.motor->position();
        guard.player.shieldTicks = 0;
        guard.player.yaw = 3.14159F;
        g.entities_.setPosition(guard.entity, guard.player.feet);
        a.brains[id] = {};
    }
    require(shooter.motor->teleport({114, 1175.05F, 903}), "Exposed command pilot");
    shooter.player.feet = shooter.motor->position();
    shooter.player.shieldTicks = 0;
    shooter.player.cloakTicks = 0;
    g.entities_.setPosition(shooter.entity, shooter.player.feet);
    for (int i = 0; i < 240 && shooter.player.armor > 0; ++i)
        g.step({});
    std::cout << "Exposed pilot HP after guard fire " << shooter.player.armor << std::endl;
    require(shooter.player.armor <= 0, "Unopposed guards must kill exposed pilot");
    g.assault_spawn(1, Chassis::light);
    require(shooter.motor->teleport({114, 1175.05F, 903}), "Exposed command Titan");
    shooter.player.feet = shooter.motor->position();
    shooter.player.shieldTicks = 0;
    const auto health = shooter.player.armor;
    bool switched = false;
    for (int i = 0; i < 220 && shooter.player.armor >= health; ++i) {
        g.step({});
        for (int id : {2, 4, 6})
            switched |= g.squad_.at(id).player.selected == g.match_.roster[id].current.anti;
    }
    std::cout << "Guard anti-Titan switch " << switched << " armour " << health << " -> "
              << shooter.player.armor << std::endl;
    require(switched && shooter.player.armor < health, "Pilots must threaten an exposed Titan");
    a.targets.front().hp = 0;
    require(a.advance({}, true) == 1, "Destroyed core");
    {
        require(a.tanks.size() == 4, "Pipe Crossing vessel count");
        auto &tank = a.tanks[0];
        auto &neighbor = a.tanks[1];
        const auto origin = tank.site.pos;
        const auto from = origin + Vec3{0, 0, -10};
        const auto hit = g.trace(from, origin);
        require(hit.entity == tank.entity && map.physics().raycast(from, origin - from),
                "Pipe Crossing shell must intercept fire and movement");
        g.damage_tanks(neighbor.entity, neighbor.health - 1, neighbor.site.pos);
        Tracer shot(from, hit.point, gold, 0);
        shot.previous = hit.point;
        shot.payload = {"Rifle", ShotKind::ray, gold, 1, 40, 0};
        g.impact(shot, hit);
        g.resolve_tanks();
        require(tank.hp == tank.health - 40 && tank.solid,
                "Pipe Crossing nonlethal hit");
        auto place = [&](int id, Vec3 at) -> Player & {
            g.assault_spawn(id, Chassis::pilot);
            auto &p = g.squad_.at(id).player;
            p.shieldTicks = 0;
            p.feet = at;
            return p;
        };
        auto &earth = place(1, from);
        auto &mars = place(2, a.tanks[1].site.pos + Vec3{10, 0, 0});
        auto &far = place(3, origin + Vec3{tank.blastRadius + 1, 0, 0});
        auto &edge = place(4, origin + Vec3{tank.blastRadius - 5, 0, 0});
        const float full = far.armor;
        g.assault_spawn(5, Chassis::light);
        auto &walker = g.squad_.at(5).player;
        walker.shieldTicks = 0;
        walker.feet = origin + Vec3{0, -8, 30};
        auto flyer = std::ranges::find_if(g.drones_, [](const Drone &d) { return d.health > 0; });
        require(flyer != g.drones_.end(), "Live Assault aircraft");
        flyer->position = raised(origin, 25);
        auto &carrier = g.transports_[1];
        carrier.phase = Transport::inbound;
        carrier.position = raised(origin, 40);
        carrier.shield = 100;
        carrier.hull = 3000;
        g.exchange(g.squad_.at(1));
        g.splash(hit.point, pilotGrenade, tank.entity);
        g.exchange(g.squad_.at(1));
        g.resolve_tanks();
        require(!tank.hp && !tank.solid && !g.trace(from, origin).entity &&
                    !map.physics().raycast(from, origin - from),
                "Destroyed vessel still blocks shots or movement");
        require(!earth.armor && !mars.armor && far.armor == full && edge.armor < full &&
                    edge.armor > 0 && neighbor.hp == 1 && neighbor.solid,
                "Pipe Crossing blast must reach both teams, fall off and never chain");
        require(!walker.lastStand && walker.armor > 0 && walker.armor < 300 &&
                    !flyer->health && !carrier.shield && carrier.hull < 2000,
                "At 30 m Vector should survive the tank blast with low armor");
        const auto &blast = g.bursts_.back();
        require(blast.contact == Contact::standard && blast.position == origin &&
                    blast.radius == tank.blastRadius && blast.scale == tank.blastScale,
                "Tank must use the standard explosion at large scale");
        const auto remaining = edge.armor;
        g.resolve_tanks();
        require(edge.armor == remaining, "Repeated tank damage");
        g.splash(neighbor.site.pos + Vec3{6, 0, 0}, pilotGrenade);
        g.resolve_tanks();
        require(!neighbor.solid && a.tanks[2].hp == tank.health,
                "Independent second vessel and grenade splash");
    }
    g.tick_ = 0;
    g.assault_.reset();
    g.restart(Chassis::pilot);
    for (const auto &tank : g.assault_->tanks)
        require(tank.solid && tank.hp == tank.health, "Tank restart");
    std::cout << "PASS Pipe Crossing tank hits, pressure, no chaining and reset" << std::endl;
    if (!fullRound) {
        for (float h : heights)
            require(h > 1099, "Service lift travel");
        auto &seat = g.match_.roster[1];
        auto &pilot = g.squad_.at(1);
        auto place = [&](int id, Vec3 feet) {
            auto &s = g.squad_.at(id);
            require(s.motor->teleport(feet), "Assault deployment fixture");
            s.player.feet = s.motor->position();
            s.player.yaw = flight::halfPi;
            s.player.pitch = -.19F;
            g.entities_.setPosition(s.entity, s.player.feet);
        };
        const int parked = 1 + Match::seats;
        const auto request = [&] { g.step({.callDrop = true}, int(Chassis::medium)); };
        place(1, {112, 1120.12F, 327});
        request();
        require(!seat.owns() && !seat.drop, "Free Assault drop");
        g.grant_points(1, 0, 5);
        g.grant_points(1, 2, 5);
        g.grant_points(1, 4, 10);
        require(seat.can_call() && g.match_.ground_only(), "Olympus Titan meter");
        place(1, {112, 940.12F, 240});
        request();
        require(seat.rejected && seat.can_call() && !seat.drop, "Drop in the freight shaft");
        place(1, {112, 1120.12F, 327});
        require(g.strike_site(112, 327).has_value(), "Core targeting above 1100 m");
        for (int n = 0; n < TitanClass::walkers; ++n)
            require(g.drop_site(TitanClass::vehicles[n], pilot.player).has_value(),
                    "Ground Titan cannot target bridge approach");
        const auto original = pilot.entity;
        request();
        require(seat.drop == 150 && !seat.meter && !seat.rejected && seat.vehicle == Chassis::medium &&
                    pilot.player.chassis == Chassis::pilot, "Titan must descend before boarding");
        place(3, {112, 1120.12F, 316});
        g.grant_points(3, 0, Match::cost);
        for (int k = 0; k < 150; ++k)
            g.step({});
        require(g.squad_.at(parked).player.dome == 600 && g.allies_.contains(parked),
                "Parked Titan missing its landing shield");
        place(1, seat.landing + Vec3{0, 0, 4});
        const auto hold = [&] {
            g.step({});
            for (int k = 0; k < 48; ++k)
                g.step({.interact = true});
        };
        hold();
        require(pilot.player.chassis == Chassis::medium && !g.allies_.contains(parked) &&
                    !pilot.player.dome, "Assault boarding");
        require(g.squad_.at(3).player.chassis == TitanClass::vehicles[1], "Bot call and boarding");
        hold();
        require(pilot.entity == original && g.squad_.at(parked).player.parked && seat.owns(),
                "Dismount must restore the original pilot");
        hold();
        require(pilot.player.chassis == Chassis::medium &&
                    g.hurt_member(pilot, g.squad_.at(2).entity, 6000).has_value() &&
                    pilot.player.lastStand, "Assault Last Stand");
        g.step({.eject = true});
        require(pilot.entity == original && !seat.owns() && !g.squad_.contains(parked),
                "Assault ejection");
        // Losing a pilot does not cancel an earned drop or mint a replacement.
        place(1, {112, 1120.12F, 327});
        g.grant_points(1, 0, Match::cost);
        request();
        require(seat.drop == 150 && g.hurt_member(pilot, g.squad_.at(2).entity, 6000).has_value() &&
                    pilot.player.armor <= 0, "Pilot death during descent");
        g.step({});
        const int delay = seat.respawn;
        for (int k = 0; k < delay; ++k)
            g.step({});
        require(seat.deaths == 1 && !seat.respawn && pilot.entity != original &&
                    pilot.player.armor > 0 && pilot.player.chassis == Chassis::pilot &&
                    seat.owns() && !seat.can_call() && g.squad_.at(parked).player.parked,
                "Respawn lost parked walker ownership");
        std::cout << "PASS Assault Titan meter, covered site, all walkers, pilot and bot drops, "
                     "dome, boarding, parking, Last Stand, ejection and respawn" << std::endl;
        std::cout << "PASS Assault spawn, road, lift, overtime, capture lock and core" << std::endl;
        g.assault_.reset();
        g.restart(Chassis::pilot);
        g.match_.online = true;
        g.replace_seat(2, "Guest", Loadout::unpack(78));
        auto &earth = g.squad_.at(1);
        auto &mars = g.squad_.at(2);
        const auto earthYaw = earth.player.yaw;
        const auto marsYaw = mars.player.yaw;
        earth.input.yawDelta = .25F;
        mars.input.yawDelta = -.25F;
        earth.input.loadout = 78;
        mars.input.loadout = 15;
        g.step_basin();
        require(g.match_.roster[1].next.primary == 7 && g.match_.roster[2].next.primary == 1 &&
                    flight::wrap(earth.player.yaw - earthYaw) < -.1F &&
                    flight::wrap(mars.player.yaw - marsYaw) > .1F,
                "Independent Assault pilot inputs");
        g.match_.roster[2].disconnected = true;
        mars.input.loadout = 78;
        g.step_basin();
        require(g.match_.roster[2].next.primary == 1, "Disconnected Assault pilot changed kit");
        std::cout << "PASS Assault host tick independent pilots and bot takeover" << std::endl;
        return;
    }
    auto &round = *g.assault_;
    round.autoplay = true;
    int previous = -1, previousLine = -1, lastAdvance = 0;
    bool deployed = false, stalled = false;
    int peak = 0, onPoint = 0;
    Vec3 hottest{};
    for (int i = 0; i < 60 * 3000 && g.phase() == Phase::active; i++) {
        g.step({});
        for (const auto &c : g.convoys_)
            deployed |= c.mule.active();
        if (round.stage != previous || round.line != previousLine) {
            lastAdvance = i;
            previousLine = round.line;
        }
        // Sample actual frag falloff and cover at each defending grunt's feet.
        if (round.stage == 0 && i % 60 == 0 && i >= 240) {
            auto victims = [&](Vec3 point) {
                int n = 0;
                for (auto &[k, s] : g.squad_) {
                    auto &p = s.player;
                    if (!Match::grunt(int(k)) || !Match::team(int(k)) || p.armor <= 0 ||
                        p.shieldTicks)
                        continue;
                    auto delta = raised(p.feet, s.motor->height() * .5F) - point;
                    float d = std::max(0.F, length(delta) - frame(Chassis::pilot).radius);
                    if (pilotGrenade.damage * (1 - d / pilotGrenade.radius) >= p.armor &&
                        !map.physics().raycast(point, delta))
                        ++n;
                }
                return n;
            };
            onPoint = std::max(onPoint, victims(raised(round.goal(0), .3F)));
            for (auto &[k, s] : g.squad_)
                if (Match::grunt(int(k)) && Match::team(int(k)) && s.player.armor > 0)
                    if (int count = victims(raised(s.player.feet, .3F)); count > peak) {
                        peak = count;
                        hottest = s.player.feet;
                    }
        }
        if (round.stage == 1 && i == lastAdvance)
            std::cout << "Foothills potential frag kills: point " << onPoint << ", peak " << peak
                      << " near " << hottest.x << "," << hottest.z << std::endl;
        if (i - lastAdvance > 60 * 420) {
            // Diagnose the rest of the route independently if a sector fails.
            // Never report the reset as a successful through-run.
            stalled = true;
            if (round.stage >= 6)
                break;
            std::cout << "Stall in " << round.stage << ", separate next sector exercise"
                      << std::endl;
            round.stage += round.stage == 2 ? 2 : 1;
            round.line = 0;
            round.deploy(g.tick_);
            for (auto &[id, s] : g.squad_)
                g.assault_spawn(int(id), s.player.chassis);
            continue;
        }
        if (i == lastAdvance || i % 900 == 0) {
            previous = round.stage;
            int earth = 0, mars = 0;
            auto p = g.player_.feet;
            for (auto &[k, s] : g.squad_)
                if (s.player.armor > 0 && round.inside(s.player.feet, round.stage))
                    ++(Match::team(int(k)) ? mars : earth);
            if (round.stage == 6) {
                auto &b = round.brains[1];
                auto &v = g.squad_.at(1);
                auto &q = v.player;
                auto from = raised(q.feet, 1.5F);
                auto hit = g.trace(from, round.targets.front().pos, false, 0, v.entity);
                std::cout << "Pilot fire " << b.firing << "/" << v.input.fire << " aim " << b.aim.x
                          << "," << b.aim.y << "," << b.aim.z << " yaw " << q.yaw << " pitch "
                          << q.pitch << " ammo " << q.ammo << " ray " << hit.point.x << ","
                          << hit.point.y << "," << hit.point.z << std::endl;
            }
            for (const auto &t : round.targets)
                if (t.kind == assault::Kind::gunship && round.deployed(t))
                    std::cout << "Gunship HP " << t.hp << " volleys " << t.volleys << '\n';
            std::cout << i / 60 << "s stage " << round.stage << " line " << round.line
                      << " present " << earth << "/" << mars
                      << " lift " << round.lower << round.upper << " gate " << round.open
                      << " progress " << round.progress[std::min(5, round.stage)] << " pilot "
                      << p.x << "," << p.y << "," << p.z << " core " << round.targets.front().hp
                      << std::endl;
        }
    }
    std::cout << "Ground convoy deployed " << deployed << std::endl;
    require(stairsClear, "Walk from Rail Yard to apron");
    for (float h : heights)
        require(h > 1099, "Service lift travel");
    require(!stalled && g.phase() != Phase::active, "Assault did not finish unaided");
    std::cout << (g.phase() == Phase::victory ? "Earth victory" : "Resistance victory")
              << std::endl;
    g.step({.restart = true});
    require(g.phase() == Phase::active && !g.assault_->stage && !g.assault_->open,
            "Assault restart");
}
