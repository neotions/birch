#include "basin.hpp"
#include "../shared/identity/identity_provider.hpp"
#include "../shared/identity/player_name.hpp"
#include "birch/net_tick_pacer.hpp"

#include <bit>
#include <stdexcept>

#if defined(_WIN32) || defined(__linux__)
namespace bittitan {
using namespace birch::net;
namespace {
constexpr VisitId basinVisit{11, 1};
constexpr unsigned partySize = 5;
constexpr unsigned maxUnits = 56, maxShots = 32, maxTracers = 32, maxBursts = 24;
constexpr unsigned protocol = 0x425411;
constexpr unsigned namedSquadProtocol = 0x425412;

// Both Birch payloads have an independent 4096-byte limit. Only render data
// crosses this boundary, never native structs, motors or registry pointers.
struct Writer {
    std::vector<std::byte> bytes;
    void word(std::uint32_t n) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<std::byte>((n >> shift) & 255));
    }
    void scalar(float v) {
        word(std::bit_cast<std::uint32_t>(v));
    }
    void vec(Vec3 v) {
        scalar(v.x);
        scalar(v.y);
        scalar(v.z);
    }
    void color(Color c) {
        auto channel = [](float f) { return static_cast<unsigned>(std::clamp(f, 0.F, 1.F) * 255); };
        word(channel(c.r) | (channel(c.g) << 8) | (channel(c.b) << 16));
    }
    void pose(const Player &p) {
        word(static_cast<unsigned>(p.chassis));
        vec(p.feet);
        vec(p.velocity);
        scalar(p.yaw);
        scalar(p.pitch);
        scalar(p.hullYaw);
        scalar(p.armor);
        scalar(p.stride);
        scalar(p.flight.heading);
        scalar(p.flight.pitch);
        scalar(p.flight.bank);
        word(p.flight.grounded);
        word(p.jetFuel);
        word(p.jetTicks);
        word(p.lurch.active);
        word(p.flareTicks);
        // Reuse the pose flags word so full five-pilot snapshots stay bounded.
        word(unsigned(p.airborne) | unsigned(p.traversal.sliding) << 1 |
             unsigned(p.traversal.low) << 2);
        word(p.hook.active);
        if (p.hook.active)
            vec(p.hook.anchor);
    }
};
struct Reader {
    std::span<const std::byte> bytes;
    static void require(bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid Basin data");
    }
    unsigned word(unsigned limit = 0xffffffffu) {
        require(bytes.size() >= 4);
        unsigned n = 0;
        for (unsigned i = 0; i < 4; ++i)
            n |= std::to_integer<unsigned>(bytes[i]) << (8 * i);
        bytes = bytes.subspan(4);
        require(n <= limit);
        return n;
    }
    float scalar(float limit = 10000.F) {
        auto f = std::bit_cast<float>(word());
        require(std::isfinite(f) && std::abs(f) <= limit);
        return f;
    }
    Vec3 vec() {
        return {scalar(), scalar(), scalar()};
    }
    Color color() {
        auto n = word();
        return {(n & 255) / 255.F, ((n >> 8) & 255) / 255.F, ((n >> 16) & 255) / 255.F, 1};
    }
    void pose(Player &p) {
        auto chassis = static_cast<Chassis>(word(4));
        auto feet = vec();
        if (chassis != p.chassis || lengthSquared(p.feet - feet) > 100)
            p = Player{};
        p.chassis = chassis;
        p.feet = feet;
        p.velocity = vec();
        p.yaw = scalar();
        p.pitch = scalar();
        p.hullYaw = scalar();
        p.armor = scalar();
        p.stride = scalar(1.e8F);
        p.flight.position = p.feet + Vec3{0, 1.1F, 0};
        p.flight.velocity = p.velocity;
        p.flight.heading = scalar(1.e8F);
        p.flight.pitch = scalar();
        p.flight.bank = scalar();
        p.flight.grounded = word(1) != 0;
        p.jetFuel = word(Player::jetCapacity);
        p.jetTicks = word(13);
        p.lurch.active = word(chassis == Chassis::aircraft ? Lurch::boomTicks
                              : chassis == Chassis::pilot  ? 0
                                                           : Lurch::dashTicks);
        p.flareTicks = word(chassis == Chassis::aircraft ? Player::flareDuration : 0);
        const auto movement = word(7);
        const bool airborne = movement & 1;
        p.traversal.sliding = movement & 2;
        p.traversal.low = movement & 4;
        p.traversal.stance = p.traversal.low ? 1.F : 0.F;
        if (airborne || p.airborne)
            p.gait = {};
        p.airborne = airborne;
        p.hook.active = word(Hook::maxTicks);
        if (p.hook.active)
            p.hook.anchor = vec();
        p.gait.advance(p.feet, p.hullYaw, frame(chassis).height, p.velocity,
                       chassis == Chassis::heavy, frame(chassis).speed);
        if (chassis == Chassis::aircraft) {
            p.thrust.retarget(!p.flight.grounded);
            p.thrust.advance(stepSeconds);
        }
    }
};
template <class Range, class Position>
auto nearest(const Range &items, Vec3 origin, Position position, unsigned limit) {
    std::vector<const typename Range::value_type *> near;
    auto distance = [&](auto *item) { return lengthSquared(position(*item) - origin); };
    for (const auto &item : items)
        if (distance(&item) < 230.F * 230.F)
            near.push_back(&item);
    if (near.size() > limit) {
        std::nth_element(near.begin(), near.begin() + limit, near.end(),
                         [&](auto a, auto b) { return distance(a) < distance(b); });
        near.resize(limit);
    }
    return near;
}
} // namespace

BasinHost::BasinHost(HarborTime time) : BasinHost("127.0.0.1", 0, true, time) {}
BasinHost::BasinHost(std::string_view address, std::uint16_t port, HarborTime time)
    : BasinHost(address, port, false, time) {}
BasinHost::BasinHost(std::string_view address, std::uint16_t port, bool dedicated, HarborTime time)
    : scheduler_(basinVisit,
                 {.tickDivisor = 2, .maxSessions = partySize, .defaultGraceTicks = 2 * 120}),
      server_(
          scheduler_, [this](auto token, const auto &name) { return admit(token, name); },
          [this](auto id) { return snapshot(id); },
          [this](auto id, auto seq, auto bytes) { input(id, seq, bytes); }) {
    if (!server_.listen(port, address))
        throw std::runtime_error("Cannot bind host. Check local IPv4 and port.");
    if (!dedicated) {
        const auto token = scheduler_.issue_invite(10000, 120ULL * 86400).token;
        invite_ =
            birch::identity::encode_opaque_invite({std::string(address), server_.port(), token});
    }
    game_.harborTime = time;
    game_.populate_basin();
}

std::optional<std::uint64_t> BasinHost::issue_ticket(std::uint64_t account, std::string_view name) {
    if (!invite_.empty() || !account || !birch::identity::valid_player_name(name) ||
        pending_.size() + sessions_.size() >= partySize)
        return {};
    const auto sameAccount = [account](const auto &entry) {
        return entry.second.pilot.account == account;
    };
    if (std::ranges::any_of(pending_, sameAccount) || std::ranges::any_of(sessions_, sameAccount))
        return {};
    const auto ticket = scheduler_.issue_invite(1, 120 * 15);
    pending_.emplace(ticket.token, Ticket{{account, std::string(name)}, ticket.expiresAtTick});
    return ticket.token;
}

AdmitOutcome BasinHost::admit(std::uint64_t token, std::string name) {
    Pilot pilot;
    if (invite_.empty()) {
        const auto it = pending_.find(token);
        if (it == pending_.end() || scheduler_.host_tick() > it->second.expiry)
            return {};
        pilot = it->second.pilot;
        name = pilot.name; // Never trust the game socket for account identity or display name.
    }
    auto result = scheduler_.admit_guest(token, std::move(name), nextActor_);
    if (result.grant) {
        auto actor = nextActor_++;
        pending_.erase(token);
        sessions_.emplace(actor, Session{result.grant->session, std::move(pilot)});
        unsigned pad = 0;
        while (std::ranges::any_of(game_.squad_,
                                   [&](const auto &entry) { return entry.second.pad == pad; }))
            ++pad;
        auto &slot = game_.squad_[actor];
        slot.pad = pad;
        slot.deployment = static_cast<int>(Chassis::medium);
        game_.add_member(actor);
    }
    return result;
}
void BasinHost::input(SessionId id, std::uint32_t seq, std::span<const std::byte> bytes) {
    auto actor = scheduler_.session_actor(id);
    if (!actor || !game_.squad_.contains(*actor) || bytes.size() != 36)
        return;
    auto &slot = game_.squad_.at(*actor);
    try {
        Reader r{bytes};
        if (r.word() != protocol)
            return;
        Input i;
        i.forward = r.scalar(1);
        i.right = r.scalar(1);
        i.lift = r.scalar(1);
        i.yawDelta = r.scalar(8);
        i.pitchDelta = r.scalar(8);
        i.weapon = static_cast<int>(r.word(pilotSlots)) - 1;
        const int deploy = static_cast<int>(r.word(5)) - 1;
        auto bits = r.word(8191);
        // Collapse packets in a tick to the latest axes, retaining press edges.
        const auto &prev = slot.input;
        i.fire = (bits & 1) || (!slot.idle && prev.fire);
        i.focus = bits & 2;
        i.sprint = bits & 4;
        i.jump = (bits & 8) || prev.jump;
        i.reload = (bits & 16) || prev.reload;
        i.grapple = (bits & 1024) || prev.grapple;
        i.lurch = (bits & 2048) || prev.lurch;
        i.slide = (bits & 32) || prev.slide;
        i.slideHeld = bits & 4096;
        i.toggleCamera = (bits & 64) || prev.toggleCamera;
        for (unsigned j = 0; j < 3; ++j)
            i.ability[j] = (bits & (128u << j)) || prev.ability[j];
        if (i.weapon < 0)
            i.weapon = prev.weapon;
        i.yawDelta += prev.yawDelta;
        i.pitchDelta += prev.pitchDelta;
        if (deploy >= 0)
            slot.deployment = deploy;
        slot.input = i;
        slot.idle = 0;
        slot.sequence = seq;
    } catch (const std::runtime_error &) {
        return;
    }
}

void BasinHost::pump() {
    std::erase_if(pending_,
                  [&](const auto &entry) { return scheduler_.host_tick() > entry.second.expiry; });
    publish_ = !publish_;
    server_.pump_and_step(
        [this](birch::GrowthTick) {
            std::erase_if(sessions_, [&](const auto &entry) {
                if (scheduler_.session_lifecycle(entry.second.id) == SessionLifecycle::connected)
                    return false;
                scheduler_.detach_permanent(entry.second.id);
                game_.remove_member(entry.first);
                return true;
            });
            game_.step_basin();
        },
        !publish_, true);
}
void BasinHost::run(std::stop_token stop) {
    HostTickPacer clock(120);
    while (!stop.stop_requested()) {
        clock.wait();
        pump();
    }
}
GameSnapshotWire BasinHost::snapshot(SessionId id) const {
    const auto actor = scheduler_.session_actor(id).value();
    const auto &slot = game_.squad_.at(actor);
    const auto &p = slot.player;
    Writer pub, own;
    pub.word(invite_.empty() ? namedSquadProtocol : protocol);
    pub.word(game_.tick());
    pub.word(static_cast<unsigned>(game_.harborTime));
    pub.word(game_.kills());
    pub.word(static_cast<unsigned>(game_.squad_.size() - 1));
    for (const auto &[other, member] : game_.squad_)
        if (other != actor) {
            pub.word(static_cast<unsigned>(other));
            pub.pose(member.player);
            if (invite_.empty()) {
                const auto &name = sessions_.at(other).pilot.name;
                pub.word(static_cast<unsigned>(name.size()));
                for (char c : name)
                    pub.bytes.push_back(static_cast<std::byte>(c));
            }
        }
    auto units =
        nearest(game_.defenders_, p.feet, [](const Defender &u) { return u.feet; }, maxUnits);
    pub.word(static_cast<unsigned>(units.size()));
    for (auto *u : units) {
        pub.word(u->id.index);
        pub.word(u->id.generation);
        pub.word(static_cast<unsigned>(u->unit) | (u->shield ? 4 : 0) |
                 (static_cast<unsigned>(u->tactic) << 3));
        pub.vec(u->feet);
        pub.scalar(u->yaw);
        pub.scalar(u->health);
    }
    auto shots = nearest(
        game_.projectiles_, p.feet, [](const Projectile &s) { return s.position; }, maxShots);
    pub.word(static_cast<unsigned>(shots.size()));
    for (auto *s : shots) {
        pub.word(static_cast<unsigned>(s->kind));
        pub.vec(s->position);
        pub.vec(s->velocity);
        pub.scalar(s->size);
        pub.color(s->color);
    }
    own.word(slot.sequence);
    own.pose(p);
    own.word(p.firstPerson);
    own.word(p.ammo);
    own.word(p.reloadTicks);
    own.word(p.equipTicks);
    own.word(p.selected);
    own.word(p.previousWeapon);
    own.word(p.damageFlash);
    // An owner can receive several snapshots together. Preserve the recent
    // confirmations on that player's clock through the newest snapshot.
    for (const auto hit : p.hits.ticks)
        own.word(game_.tick() - hit < HitPulses::lifetime ? hit : 0);
    own.word(p.hook.cooldown);
    own.word(p.hook.latchTick);
    own.scalar(p.traversal.slidePose);
    own.word(p.lurch.stamina);
    own.word(p.points);
    for (auto a : p.awards) {
        own.word(a.points);
        own.word(a.tick);
    }
    own.word(p.jumpPrep);
    own.scalar(p.aimKick);
    own.scalar(p.aimDrift);
    own.scalar(p.traversal.stance);
    own.scalar(p.traversal.lean);
    own.word(p.traversal.wallSide + 1);
    for (auto n : p.cooldown)
        own.word(n);
    auto &s = slot.cues;
    const bool localBlast =
        game_.sounds_.blast && std::ranges::any_of(game_.bursts_, [&](const Burst &b) {
            return b.life == b.duration && lengthSquared(b.position - p.feet) < 100 * 100;
        });
    own.word(
        static_cast<int>(s.primary) | s.ability << 1 | (s.hit != 0) << 2 | s.hurt << 3 |
        s.reload << 4 | s.footfall << 5 | (s.blast || localBlast) << 6 |
        (slot.input.focus && (p.chassis != Chassis::pilot || (!p.reloadTicks && !p.equipTicks)))
            << 7 |
        (game_.sounds_.incoming && lengthSquared(game_.sounds_.hostilePort - p.feet) < 90 * 90)
            << 8);
    own.vec(game_.sounds_.hostilePort);
    auto tracers =
        nearest(game_.tracers_, p.feet, [](const Tracer &t) { return t.from; }, maxTracers);
    own.word(static_cast<unsigned>(tracers.size()));
    for (auto *t : tracers) {
        const auto [tail, tip] = t->segment();
        own.vec(tail);
        own.vec(tip);
        own.color(t->color);
        own.scalar(t->width);
        own.scalar(t->span);
    }
    auto bursts =
        nearest(game_.bursts_, p.feet, [](const Burst &b) { return b.position; }, maxBursts);
    own.word(static_cast<unsigned>(bursts.size()));
    for (auto *b : bursts) {
        own.vec(b->position);
        own.color(b->color);
        own.scalar(b->radius);
        own.word(b->life);
    }
    auto deaths = nearest(
        game_.deaths_, p.feet, [](const TitanDeath &d) { return d.feet; }, TitanDeath::capacity);
    own.word(static_cast<unsigned>(deaths.size()));
    for (auto *d : deaths) {
        own.vec(d->feet);
        own.scalar(d->yaw);
        own.word(static_cast<unsigned>(d->chassis) | d->hostile << 2 | d->explosion << 3);
        own.word(d->seed);
        own.word(d->age);
    }
    Reader::require(pub.bytes.size() <= 4096 && own.bytes.size() <= 4096);
    return {static_cast<std::uint64_t>(game_.tick()), basinVisit, std::move(pub.bytes),
            std::move(own.bytes)};
}

BasinClient::BasinClient(Arena &arena, std::string_view invite) : view(arena) {
    const auto ref = birch::identity::decode_opaque_invite(invite);
    if (!ref)
        throw std::runtime_error("Copy a BitTitan invite first.");
    if (!socket_.connect_nonblocking(ref->host, ref->port) ||
        !socket_.enqueue_join(ref->inviteToken, "Pilot"))
        throw std::runtime_error("Could not reach Cinder Harbor.");
}
bool BasinClient::poll() {
    socket_.pump_io();
    const auto previousTick = received_ ? view.tick() : -1;
    bool updated = false;
    TickSounds cues{};
    while (auto message = socket_.poll_frame()) {
        if (message->type == kMsgSessionReject)
            throw std::runtime_error("Invite invalid, expired or squad full.");
        if (message->type == kMsgControlGrant) {
            grant_ = decode_control_grant(message->body);
            if (!grant_ || grant_->visit != basinVisit)
                throw std::runtime_error("Wrong game or version.");
        } else if (message->type == kMsgGameSnapshot) {
            auto snap = decode_game_snapshot(message->body);
            if (!grant_ || !snap || snap->visit != basinVisit)
                throw std::runtime_error("Invalid host update.");
            if (received_ && snap->revision <= static_cast<unsigned>(view.tick()))
                continue;
            apply(*snap);
            // A frame may drain several snapshots when rendering below 60 Hz.
            const auto &s = view.sounds();
            cues.primary |= s.primary;
            cues.ability |= s.ability;
            cues.hurt |= s.hurt;
            cues.blast |= s.blast;
            cues.reload |= s.reload;
            cues.footfall |= s.footfall;
            if (s.incoming) {
                cues.incoming = true;
                cues.hostilePort = s.hostilePort;
            }
            last_ = std::chrono::steady_clock::now();
            received_ = updated = true;
        }
    }
    if ((!socket_.is_connected() && !socket_.is_connecting()) ||
        std::chrono::steady_clock::now() - last_ > std::chrono::seconds(6))
        throw std::runtime_error("Connection lost. Check the host and invite.");
    // The final owner history carries the current deployment and its unexpired
    // confirmations. Intermediate snapshots may describe an older deployment.
    if (updated && previousTick >= 0)
        cues.hit = view.player_.hits.fresh_since(previousTick, view.tick());
    view.sounds_ = cues;
    return updated;
}

void BasinClient::send(Input i, int deployment) {
    if (!received_)
        return;
    if (pending_.size() >= 360)
        throw std::runtime_error("Host stopped responding.");
    Writer w;
    w.word(protocol);
    w.scalar(i.forward);
    w.scalar(i.right);
    w.scalar(i.lift);
    i.yawDelta = std::clamp(i.yawDelta, -8.F, 8.F);
    i.pitchDelta = std::clamp(i.pitchDelta, -8.F, 8.F);
    w.scalar(i.yawDelta);
    w.scalar(i.pitchDelta);
    w.word(i.weapon + 1);
    w.word((i.restart ? static_cast<int>(view.player_.chassis) : deployment) + 1);
    w.word(static_cast<int>(i.fire) | i.focus << 1 | i.sprint << 2 | i.jump << 3 | i.reload << 4 |
           i.slide << 5 | i.toggleCamera << 6 | i.ability[0] << 7 | i.ability[1] << 8 |
           i.ability[2] << 9 | i.grapple << 10 | i.lurch << 11 | i.slideHeld << 12);
    if (!socket_.enqueue_actor_input(
            {grant_->controlGeneration, grant_->visit, ++sequence_, std::move(w.bytes)}))
        throw std::runtime_error("Connection too slow.");
    // Local camera response is immediate. Reapply only look deltas the host
    // has not yet acknowledged when the next authoritative pose arrives.
    pending_.push_back({sequence_, i.yawDelta, i.pitchDelta});
    view.player_.yaw -= i.yawDelta;
    view.player_.pitch = std::clamp(view.player_.pitch + i.pitchDelta, -1.35F, 1.35F);
    socket_.pump_io();
}
void BasinClient::apply(const GameSnapshotWire &snapshot) {
    Reader pub{snapshot.publicPayload}, own{snapshot.privatePayload};
    const auto format = pub.word();
    Reader::require(format == protocol || format == namedSquadProtocol);
    view.tick_ = pub.word(0x7fffffff);
    view.harborTime = static_cast<HarborTime>(pub.word(static_cast<unsigned>(HarborTime::cycle)));
    Reader::require(snapshot.revision == static_cast<unsigned>(view.tick_));
    view.kills_ = pub.word(0x7fffffff);
    auto allies = std::move(view.allies_);
    view.allies_.clear();
    for (auto count = pub.word(partySize - 1); count; --count) {
        auto id = pub.word();
        auto &other = view.allies_[id];
        if (allies.contains(id))
            other = allies.at(id);
        pub.pose(other);
        if (format == namedSquadProtocol) {
            const auto size = pub.word(birch::identity::maxPlayerNameLength);
            Reader::require(pub.bytes.size() >= size);
            other.callsign.assign(reinterpret_cast<const char *>(pub.bytes.data()), size);
            Reader::require(birch::identity::valid_player_name(other.callsign));
            pub.bytes = pub.bytes.subspan(size);
        }
    }
    std::vector<Defender> units;
    for (auto count = pub.word(maxUnits); count; --count) {
        birch::EntityHandle id{pub.word(), pub.word()};
        auto flags = pub.word(31);
        Reader::require((flags & 3) < 3);
        auto type = static_cast<Unit>(flags & 3);
        auto old = std::ranges::find(view.defenders_, id, &Defender::id);
        auto d = old == view.defenders_.end() ? defender_template(type) : *old;
        d.id = id;
        d.shield = flags & 4;
        d.tactic = static_cast<Tactic>(flags >> 3);
        auto pos = pub.vec();
        if (old != view.defenders_.end()) {
            d.velocity = (pos - d.feet) / stepSeconds;
            d.stride += length(pos - d.feet);
        }
        d.feet = pos;
        d.yaw = pub.scalar(1.e8F);
        d.health = pub.scalar();
        d.gait.advance(d.feet, d.yaw, d.height, d.velocity, type == Unit::bulwark);
        d.brace.retarget(d.tactic == Tactic::windup || d.shield);
        d.brace.advance(stepSeconds);
        d.guard.retarget(d.shield);
        d.guard.advance(stepSeconds);
        d.recoil.retarget(d.tactic == Tactic::volley);
        d.recoil.advance(stepSeconds);
        units.push_back(d);
    }
    view.defenders_ = std::move(units);
    view.projectiles_.clear();
    for (auto count = pub.word(maxShots); count; --count) {
        Projectile s{};
        s.kind = static_cast<ProjectileKind>(pub.word(3));
        s.position = pub.vec();
        s.velocity = pub.vec();
        s.size = pub.scalar(2);
        s.color = pub.color();
        view.projectiles_.push_back(s);
    }
    auto ack = own.word(sequence_);
    while (!pending_.empty() && pending_.front().sequence <= ack)
        pending_.pop_front();
    auto &p = view.player_;
    own.pose(p);
    view.phase_ = p.armor <= 0 ? Phase::defeat : Phase::active;
    for (auto delta : pending_) {
        p.yaw -= delta.yaw;
        p.pitch = std::clamp(p.pitch + delta.pitch, -1.35F, 1.35F);
    }
    p.firstPerson = own.word(1) != 0;
    p.ammo = own.word(100);
    p.reloadTicks = own.word(500);
    p.equipTicks = own.word(100);
    p.selected = own.word(pilotSlots - 1);
    p.previousWeapon = own.word(pilotSlots - 1);
    p.damageFlash = own.word(30);
    for (auto &hit : p.hits.ticks)
        hit = static_cast<int>(own.word(view.tick_));
    Reader::require(std::ranges::is_sorted(p.hits.ticks, std::greater<>{}));
    p.hook.cooldown = own.word(Hook::capacity);
    p.hook.latchTick = own.word(view.tick_);
    p.traversal.slidePose = own.scalar(1);
    Reader::require(p.traversal.slidePose >= 0.F);
    p.lurch.stamina = own.word(frame(p.chassis).lurchCharges * Lurch::charge);
    p.points = own.word(0x7fffffff);
    for (auto &a : p.awards) {
        a.points = own.word(10);
        a.tick = own.word(view.tick_);
    }
    p.jumpPrep = own.word(30);
    p.aimKick = own.scalar(1);
    p.aimDrift = own.scalar(1);
    p.traversal.stance = own.scalar(1);
    p.traversal.lean = own.scalar(1);
    p.traversal.wallSide = static_cast<int>(own.word(2)) - 1;
    for (auto &cd : p.cooldown)
        cd = own.word(1000);
    auto bits = own.word(511);
    auto &s = view.sounds_;
    s.primary = bits & 1;
    s.ability = bits & 2;
    s.hurt = bits & 8;
    s.reload = bits & 16;
    s.footfall = bits & 32;
    s.blast = bits & 64;
    p.focus.retarget(bits & 128);
    p.focus.advance(stepSeconds);
    s.incoming = bits & 256;
    s.hostilePort = own.vec();
    view.animate_player();
    view.tracers_.clear();
    for (auto count = own.word(maxTracers); count; --count) {
        auto from = own.vec(), to = own.vec();
        Tracer t(from, to, own.color(), 0);
        t.width = own.scalar(2);
        t.span = own.scalar(10);
        view.tracers_.push_back(t);
    }
    view.bursts_.clear();
    for (auto count = own.word(maxBursts); count; --count) {
        Burst b{own.vec(), own.color(), own.scalar(40), static_cast<int>(own.word(22)), 22};
        view.bursts_.push_back(b);
    }
    view.deaths_.clear();
    for (auto count = own.word(TitanDeath::capacity); count; --count) {
        TitanDeath d{};
        d.feet = own.vec();
        d.yaw = own.scalar(1.e8F);
        const auto flags = own.word(15);
        d.chassis = static_cast<Chassis>(flags & 3);
        d.hostile = flags & 4;
        d.explosion = flags & 8;
        d.seed = own.word();
        d.age = own.word(d.duration() - 1);
        view.deaths_.push_back(d);
    }
    Reader::require(pub.bytes.empty() && own.bytes.empty());
}
} // namespace bittitan
#endif
