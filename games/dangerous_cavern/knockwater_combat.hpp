#pragma once

#include "../shared/dangerous/dangerous_encounters.hpp"
#include "birch/content.hpp"
#include "knockwater_hit_regions.hpp"
#include "dungeon_items.hpp"
#include "encounter_audio.hpp"
#include "knockwater_enemy_data.hpp"
#include "knockwater_layout.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>

namespace dangerous_cavern::knockwater {

// The authority runs one director for the entire expedition. A den outlives its
// streamed bodies, so walking out of sight cannot reset health or award a kill.
class Combat {
    using Tick = birch::GrowthTick;
    using Entity = EntityHandle;
    using World = birch::WorldPlay;
    static constexpr unsigned wood = 13, pool = 14, tarn = 15;
    struct Actor {
        Species kind{};
        Vec3 home{}, feet{}, facing{-1, 0, 0}, last{}, aim{};
        Vec3 flank{}, corner{};
        float health{}, maximum{};
        std::uint32_t id{}, serial{};
        unsigned group{}, slot{}, waypoint{}, stalls{};
        Tick started{}, until{}, sense{}, memory{}, pulse{}, dodgeUntil{}, nextAttack{},
            flankUntil{};
        EnemyAction action{prowl};
        std::optional<Entity> body, target;
        bool hit{}, sees{}, iced{}, caught{}, jump{}, rounding{};
    };
    struct Pack {
        std::vector<Actor> members;
        std::set<Entity> participants;
        bool committed{};
    };
    struct Flight {
        Entity id, target;
        unsigned group;
    };
    World &world_;
    ExpeditionState &state_;
    Roster players_;
    Identify identify_;
    Avoided avoided_;
    std::array<Pack, 16> groups_;
    mutable std::vector<birch::HitBox> boxes_;
    std::vector<Flight> flights_;
    std::uint32_t nextId_{1}, nextStrike_{1};
    std::optional<unsigned> call_, exposed_;
    bool fighting_{};
    Tick woodReady_{};

    static Vec3 flat(Vec3 p) {
        return {p.x, 0, p.z};
    }
    static Vec3 right(Vec3 p) {
        return {-p.z, 0, p.x};
    }
    static Vec3 up(float height) {
        return {0, height, 0};
    }
    static Vec3 centre(unsigned group) {
        return group == tarn ? hart : group == pool ? oldKnock : camps[group];
    }
    static birch::ColumnCoord column(Vec3 position) {
        const auto cell = [](float x) {
            return static_cast<std::int64_t>(std::floor(x / birch::kWorldVoxelSize));
        };
        return birch::columnOf({cell(position.x), cell(position.y), cell(position.z)});
    }
    bool living(Entity id) const {
        return !world_.entity_dead(id) && world_.entity_health(id).value_or(0.F) > 0.F;
    }
    bool active(Entity id) const {
        const auto roster = players_();
        return std::ranges::find(roster, id) != roster.end() && living(id);
    }
    bool entrant(Entity id) const {
        const auto i = state_.players.find(identify_(id));
        return i != state_.players.end() && i->second.entered;
    }
    bool inside(Entity id, unsigned group, float radius) const {
        const auto *body = world_.entities().get(id);
        return body && living(id) && (group != tarn || entrant(id)) &&
               lengthSquared(body->position - centre(group)) <= radius * radius;
    }
    bool nearby(unsigned group, float radius) const {
        return std::ranges::any_of(players_(),
                                   [&](Entity id) { return inside(id, group, radius); });
    }
    const Actor *find(Entity body) const {
        for (const auto &group : groups_)
            for (const auto &a : group.members)
                if (a.body == body)
                    return &a;
        return nullptr;
    }
    void add(unsigned group, Species kind, Vec3 home, float health = 0.F) {
        if (health == 0)
            health = profile(kind).health;
        auto &members = groups_[group].members;
        const auto slot = static_cast<unsigned>(members.size());
        members.push_back({.kind = kind,
                           .home = home,
                           .feet = home,
                           .health = health,
                           .maximum = health,
                           .id = nextId_++,
                           .group = group,
                           .slot = slot});
    }
    void retire(Actor &a) {
        if (a.body)
            (void)world_.despawn_game_actor(*a.body);
        a.body.reset();
        a.target.reset();
        a.sees = false;
        a.action = prowl;
        a.memory = a.sense = a.flankUntil = 0;
        a.stalls = 0;
    }
    void discard(unsigned group) {
        for (auto &a : groups_[group].members)
            retire(a);
        std::erase_if(flights_, [&](Flight shot) {
            if (shot.group != group)
                return false;
            (void)world_.cancel_projectile(shot.id);
            return true;
        });
        groups_[group] = {};
    }
    void populate(unsigned group) {
        for (unsigned i = 0; i < formations[group].count; ++i)
            add(group, formations[group].members[i], camps[group] + denOffsets[i]);
    }

  public:
    Combat(World &world, ExpeditionState &state, Roster players, Identify identify, Avoided avoided)
        : world_(world), state_(state), players_(std::move(players)),
          identify_(std::move(identify)), avoided_(std::move(avoided)) {
        for (unsigned i = 0; i < wood; ++i)
            populate(i);
    }
    void reset() {
        for (unsigned i = 0; i < groups_.size(); ++i)
            discard(i);
        for (unsigned i = 0; i < wood; ++i)
            populate(i);
        fighting_ = false;
        call_.reset();
        exposed_.reset();
        woodReady_ = 0;
        state_.view.enemies.clear();
    }
    [[nodiscard]] std::string_view name(Entity id) const {
        const auto *actor = find(id);
        return actor ? enemy_name(actor->kind) : std::string_view{};
    }
    [[nodiscard]] bool equipment_target(Entity caster, Entity target, bool stun) const {
        const auto *enemy = find(target);
        return enemy && enemy->kind != Species::echo && living(target) &&
               (enemy->group != tarn || entrant(caster)) &&
               (!stun || (enemy->kind != Species::knock && enemy->kind != Species::hart));
    }
    static constexpr birch::Color shellSpark{1.F, .65F, .08F, 1.F};
    [[nodiscard]] bool shell_contact(const birch::PointHit &hit) const {
        if (hit.status != birch::HitStatus::blocked || !hit.entity || hit.region != 1)
            return false;
        const auto *actor = find(*hit.entity);
        return actor && actor->kind == Species::creelback;
    }
    // A nominal 39 m longbow shot can span two 21.33 m columns. The ordinary
    // collision window covers only the adjacent one. Share a midpoint anchor
    // when possible, behind all actual players and pending travel destinations.
    void append_observers(std::vector<Vec3> &points) const {
        const auto covered = [](Vec3 observer, Vec3 target) {
            const auto from = column(observer), to = column(target);
            return std::abs(to.x - from.x) <= 1 && std::abs(to.z - from.z) <= 1;
        };
        for (const auto id : players_()) {
            if (points.size() >= birch::ChunkStreamer::maxAdditionalObservers)
                return;
            if (!living(id))
                continue;
            const auto from = world_.entities().get(id)->position;
            float best = 45.F * 45.F;
            std::optional<Vec3> anchor;
            for (const auto &group : groups_)
                for (const auto &a : group.members) {
                    const auto d = lengthSquared(a.feet - from);
                    if (a.health <= 0 || d >= best || std::abs(a.feet.y - from.y) > 12.F ||
                        covered(from, a.feet) ||
                        std::ranges::any_of(points, [&](Vec3 p) { return covered(p, a.feet); }))
                        continue;
                    best = d;
                    anchor = lerp(from, a.feet, .5F);
                }
            if (anchor)
                points.push_back(*anchor);
        }
    }
    // Confirmed hits are facts. Alerting is independent of the XP switch, and
    // the credited amount is the applied delta, never the unbounded overkill.
    void confirmed(const birch::EntityHitConfirmed &hit, birch::GameplayRules::Commands &out,
                   bool award) {
        const auto *a = find(hit.target);
        if (!a || hit.attribute != birch::Attribute::health || !(hit.appliedDelta < 0) ||
            !active(hit.actor) || (a->group == tarn && !entrant(hit.actor)))
            return;
        const auto observed = world_.entities().get(hit.actor)->position;
        out.emplace_back([this, hit, award, observed](birch::EntityRegistry &entities) {
            const auto *victim = find(hit.target);
            if (!victim || !active(hit.actor))
                return;
            auto &pack = groups_[victim->group];
            pack.participants.insert(hit.actor);
            pack.committed = true;
            for (auto &member : pack.members) {
                if (member.body == hit.target || !member.target) {
                    if (member.action == prowl || member.action == pursue ||
                        member.action == recover) {
                        member.target = hit.actor;
                        member.last = observed;
                        member.memory = world_.time() + 720;
                        member.sense = 0;
                    }
                    member.dodgeUntil = world_.time() + 60;
                }
            }
            if (!award)
                return;
            for (const auto player : players_()) {
                if (player != hit.actor &&
                    (!pack.participants.contains(player) ||
                     !inside(player, victim->group, victim->group == tarn ? 33.F : 53.F)))
                    continue;
                (void)entities.changeAttribute(player, birch::Attribute::experience,
                                               -hit.appliedDelta);
            }
        });
    }
    [[nodiscard]] std::span<const birch::HitBox> hit_boxes() const {
        boxes_.clear();
        for (const auto &group : groups_)
            for (const auto &a : group.members) {
                if (!a.body || a.group == wood || (a.group==tarn && state_.view.reveal) || !living(*a.body))
                    continue;
                append_hit_regions(boxes_, *a.body, a.kind, a.feet, a.facing, a.action, progress(a),
                                   a.iced ? 0.F : static_cast<float>(world_.time() * birch::kWorldFixedStep));
            }
        return boxes_;
    }
    void call_knock(unsigned bank) {
        if (bank < 2 && state_.view.fishery == 2 && !(state_.view.snags & (1U << bank)))
            call_ = bank;
    }
    bool unsnag(Entity player) {
        auto &view = state_.view;
        const auto &members = groups_[pool].members;
        if (!exposed_ || members.empty() || members[0].action != recover || !active(player) ||
            view.fishery != 2 ||
            length(world_.entities().get(player)->position - knockBanks[*exposed_]) > 3.F ||
            length(members[0].feet - knockBanks[*exposed_]) > 3.25F)
            return false;
        view.snags |= static_cast<std::uint8_t>(1U << *exposed_);
        exposed_.reset();
        if (view.snags == 3)
            view.fishery = 3;
        return true;
    }

  private:
    birch::RayQuery ray(Vec3 from, Vec3 to) const {
        return sightline(world_.terrain(), from, to);
    }
    bool clear(Vec3 from, Vec3 to) const {
        const auto hit = ray(from, to);
        return hit.status == birch::QueryStatus::complete && !hit.hit && !hit.outsideWorld;
    }
    bool supported(Vec3 p) const {
        const auto hit = ray(p + up(.54F), p - up(.84F));
        return hit.status == birch::QueryStatus::complete && hit.hit.has_value();
    }
    static bool busy(EnemyAction action) {
        return action != pursue && action != prowl && action != recover;
    }
    bool reserved(Entity target) const {
        for (const auto &group : groups_)
            for (const auto &a : group.members)
                if (a.body && a.target == target && busy(a.action))
                    return true;
        return std::ranges::any_of(flights_, [&](auto f) { return f.target == target; });
    }
    bool has_escape(Vec3 player, Vec3 heading) const {
        for (float sign : {-1.F, 1.F}) {
            const auto end = player + right(heading) * (1.9F * sign);
            if (supported(end) && clear(player + up(.8F), end + up(.8F)))
                return true;
        }
        return false;
    }
    // A sight ray can fit below a lip or between two pillars that would
    // catch the motor. Use the ordinary motor footprint, not the painted
    // creature's eye height, and reject gaps in the streamed collision data.
    bool lane(Vec3 from, Vec3 to) const {
        constexpr birch::MotorConfig motor{};
        const auto across = right(normalized(flat(to - from))) * (motor.radius + .025F);
        if (!supported(to) || !supported(to + across) || !supported(to - across))
            return false;
        for (const auto offset : {Vec3{}, across, across * -1.F})
            for (const float y : {.47F, .77F, 1.07F, 1.37F, 1.67F, motor.standing_height}) {
                const auto delta = offset + up(y);
                if (!clear(from + delta, to + delta))
                    return false;
            }
        return true;
    }
    static constexpr unsigned runUp = 14;
    static constexpr float leapSpeed = 9.85F;
    bool leap_room(Vec3 feet, Vec3 dir, float distance) const {
        constexpr birch::MotorConfig m{};
        constexpr float dt = birch::kWorldFixedStep;
        const float takeoff = std::sqrt(2.F * m.gravity * m.jump_height);
        const auto side = right(dir) * (m.radius + .025F);
        float x = 0.F, h = 0.F, speed = 0.F, vertical = 0.F, sampled = -.30F;
        // The committed leap starts from rest, drops steering after passing
        // its mark and coasts until touchdown. Check the whole arc, including
        // braking distance, before reserving an attack on the player.
        for (unsigned i = 0; i < 140; ++i) {
            const bool airborne = i >= runUp && (i == runUp || h > 0.F);
            const bool thrust = x < distance + 1.1F;
            if (thrust)
                speed = std::min(leapSpeed, speed + dt * (i <= runUp ? m.ground_acceleration
                                                                     : m.air_acceleration));
            else if (!airborne)
                speed = std::max(0.F, speed - dt * m.braking);
            if (airborne) {
                vertical = i == runUp ? takeoff : vertical - m.gravity * dt;
                h = std::max(0.F, h + vertical * dt);
            }
            x += speed * dt;
            const auto p = feet + dir * x;
            if (x - sampled > .18F || speed == 0.F) {
                sampled = x;
                for (const auto offset : {Vec3{}, side, side * -1.F})
                    if (!clear(p + offset + up(std::max(.43F, h - .18F)),
                               p + offset + up(h + m.standing_height + .20F)))
                        return false;
            }
            if (i > runUp && h == 0.F) {
                if (!supported(p) || !supported(p + side) || !supported(p - side))
                    return false;
                if (speed == 0.F)
                    return true;
            }
        }
        return false;
    }
    void skirt(Actor &a, Vec3 heading) {
        const auto now = world_.time();
        a.stalls = 0;
        a.nextAttack = now + 20;
        a.flankUntil = 0;
        // Probe the two shoulders in alternating pack order. Keep the
        // selected line around the obstacle so contact cannot reverse the
        // choice every frame and pin the leaper against the same edge.
        const float first = (a.slot + a.serial) % 2U ? -1.F : 1.F;
        for (const float span : {1.35F, 2.85F, 4.4F, 6.F}) {
            for (const float sign : {first, -first}) {
                const auto offset = right(heading) * (span * sign);
                const auto flank = a.feet + offset;
                const auto corner = flank + heading * std::min(6.F, length(flat(a.last - a.feet)));
                if (!lane(a.feet, flank) || !lane(flank, corner))
                    continue;
                a.flank = flank;
                a.corner = corner;
                a.flankUntil = now + 270;
                a.rounding = false;
                return;
            }
        }
        a.stalls = 28;
    }
    void sense(Actor &a) {
        const auto t = world_.time();
        if (t < a.sense)
            return;
        a.sense = t + 9;
        float best = a.group == tarn ? 45.F : (t < a.memory ? 44.F : 17.F);
        a.sees = false;
        for (const auto id : players_()) {
            if (!inside(id, a.group, a.group == tarn ? 33.F : 53.F))
                continue;
            const auto p = world_.entities().get(id)->position;
            const float score = length(p - a.feet) - (id == a.target ? 3.F : 0.F);
            if (score >= best || !clear(a.feet + up(profile(a.kind).eye), p + up(1.06F)))
                continue;
            best = score;
            a.target = id;
            a.last = p;
            a.sees = true;
            a.memory = t + 720;
        }
        if (t >= a.memory)
            a.target.reset();
        if (a.sees) {
            auto &pack = groups_[a.group];
            pack.participants.insert(*a.target);
            pack.committed = true;
        }
    }
    // Motors can climb the changing grade of a shelf. Read the next landing
    // before committing steering so pursuit never drives a pack over a cliff.
    bool steer(Actor &a, Vec3 toward, float speed, bool jump = false) {
        auto dir = normalized(flat(toward));
        const bool large = a.kind == Species::hart || a.kind == Species::knock;
        if (large) {
            if (dir == Vec3{})
                return false;
            const float radius = a.kind == Species::hart ? 1.06F : 1.19F;
            if (!world_.try_grounded_actor_step(*a.body, dir * (speed * birch::kWorldFixedStep),
                                                radius, a.kind == Species::hart ? 3.56F : 1.65F))
                return false;
            a.feet = world_.entities().get(*a.body)->position;
            return true;
        }
        if (a.action != rush && dir != Vec3{} && !supported(a.feet + dir * .94F))
            dir = {};
        const auto feet = world_.step_actor_motor(*a.body, {dir * (speed / 10.15F), jump, true});
        if (!feet)
            return false;
        const auto moving = a.kind == Species::skipper && dir != Vec3{}
                                ? dot(flat(*feet - a.feet), dir) > .0024F
                                : lengthSquared(flat(*feet - a.feet)) > .000006F;
        a.feet = *feet;
        return moving;
    }
    void phase(Actor &a, EnemyAction next, unsigned ticks) {
        a.action = next;
        a.started = world_.time();
        a.until = a.started + ticks;
    }
    float progress(const Actor &a) const {
        return a.until > a.started ? std::min(1.F, static_cast<float>(world_.time() - a.started) /
                                                       static_cast<float>(a.until - a.started))
                                   : 0.F;
    }
    void attack(Actor &a, EnemyAction kind, Vec3 point) {
        a.serial = nextStrike_++;
        a.aim = point;
        const auto dir = normalized(flat(point - a.feet));
        if (dir != Vec3{})
            a.facing = dir;
        a.hit = a.caught = false;
        unsigned duration = profile(a.kind).load;
        if (a.kind == Species::hart) {
            if (kind == loadBolt)
                duration = 144;
            if (kind == loadSweep)
                duration = 91;
        }
        phase(a, kind, duration);
        play_encounter_sound(world_, a.feet + up(1),
                             a.kind == Species::shade     ? EncounterSound::shade
                             : a.kind == Species::skipper ? EncounterSound::burrower
                                                          : EncounterSound::heavy);
    }
    void fire(Actor &a) {
        const auto victim = *a.target;
        const auto source = *a.body;
        const auto origin = a.feet + up(profile(a.kind).eye);
        const bool violet = a.kind != Species::knock;
        const auto tint =
            violet ? birch::Color{.69F, .28F, 1.F, 1.F} : birch::Color{.37F, .89F, .94F, 1};
        const auto speed = a.kind == Species::hart ? 32.F : a.kind == Species::knock ? 18.F : 9.75F;
        const auto damage = a.kind == Species::hart ? 24.F : profile(a.kind).damage;
        const auto shot = world_.launch_projectile(
            {.actor = source,
             .position = origin,
             .velocity = normalized(a.aim + up(1.F) - origin) * speed,
             .lifetime = 1.45F,
             .color = tint,
             .light = birch::PointLight{{}, 2.4F, {tint.r, tint.g, tint.b}}},
            [this, victim,
             box = std::array<birch::HitBox, 1>{}]() mutable -> std::span<const birch::HitBox> {
                if (!active(victim))
                    return {};
                const auto p = world_.entities().get(victim)->position;
                box[0] = {victim, 0, {p + Vec3{-.29F, .05F, -.29F}, p + Vec3{.29F, 1.66F, .29F}}};
                return box;
            },
            [this, victim, source, damage](const birch::PointHit &h,
                                           birch::EntityRegistry &entities) {
                if (!active(victim))
                    return;
                if (h.status == birch::HitStatus::target && h.entity == victim)
                    (void)entities.applyHit(source, victim, birch::Attribute::health, -damage);
                else if (avoided_ && birch_demo::resolved_projectile_miss(h))
                    avoided_(victim);
            });
        if (shot)
            flights_.push_back({*shot, victim, a.group});
    }
    void finish(Actor &a) {
        if (!a.hit && a.target && active(*a.target) && avoided_ &&
            ray(a.feet + up(1.F), a.aim + up(1.F)).status == birch::QueryStatus::complete)
            avoided_(*a.target);
        if (a.kind == Species::hart) {
            // Leave the next fin by the nearest traversable point on the loop.
            float score = 1e9F;
            for (unsigned i = 0; i < circuit.size(); ++i) {
                const float d = lengthSquared(a.feet - circuit[i]);
                if (d < score && clear(a.feet + up(.78F), circuit[i] + up(.78F))) {
                    score = d;
                    a.waypoint = i;
                }
            }
        }
        phase(a, recover, a.caught ? 300 : profile(a.kind).recovery);
    }
    void act(Actor &a) {
        const auto t = world_.time();
        if (!a.target || !active(*a.target)) {
            phase(a, recover, 40);
            return;
        }
        if (a.action == loadRush || a.action == loadSweep || a.action == loadBolt) {
            // Shed lateral momentum before take-off. Motor velocity survives
            // a stationary pose, so simply skipping the motor here would
            // throw a leaper sideways even at a motionless victim.
            if (a.kind == Species::skipper) {
                (void)steer(a, {}, 0.F);
                const auto dir = normalized(flat(a.aim - a.feet));
                if (dir != Vec3{})
                    a.facing = dir;
            }
            if (t < a.until)
                return;
            if (a.kind == Species::skipper) {
                const float distance = length(flat(a.aim - a.feet));
                a.jump = distance > 1.85F && leap_room(a.feet, a.facing, distance);
                if (!a.jump && !lane(a.feet, a.aim)) {
                    skirt(a, a.facing);
                    phase(a, pursue, 0);
                    return;
                }
            }
            if (a.action == loadBolt) {
                fire(a);
                phase(a, releaseBolt, 16);
            } else if (a.action == loadSweep) {
                phase(a, sweep, a.kind == Species::creelback ? CreelbackPose::sweepTicks : 28U);
            } else {
                phase(a, rush,
                      a.kind == Species::skipper ? 116
                      : a.kind == Species::hart  ? 287
                                                 : 310);
            }
        }
        if (a.action == releaseBolt) {
            if (t >= a.until)
                phase(a, recover, profile(a.kind).recovery);
            return;
        }
        const auto p = world_.entities().get(*a.target)->position;
        const auto d = p - a.feet;
        const bool stag = a.kind == Species::hart;
        const bool leaper = a.kind == Species::skipper;
        const bool ramming = a.action == rush;
        const auto ahead = dot(d, a.facing);
        const auto across = dot(d, right(a.facing));
        const float width = leaper ? .72F : 1.2F;
        bool contact =
            ramming ? ahead >= -.22F && ahead <= (leaper ? 1.1F : 2.1F) && std::abs(across) < width
                    : t - a.started >= 10 && length(flat(d)) <= 3.05F && ahead > -.25F &&
                          across > -.90F;
        if (a.kind == Species::creelback) {
            contact = false;
            // Only the closing stroke deals damage. The wind-up and return
            // are readable safe windows even if the player brushes a claw.
            if (!a.hit && t > a.started && progress(a) <= .5F) {
                const auto claw =
                    creelback_contact({ahead, d.y, across},
                                      progress(a) - 1.F / CreelbackPose::sweepTicks, progress(a));
                if (claw) {
                    const auto tip =
                        a.feet + a.facing * claw->x + right(a.facing) * claw->z + up(claw->y);
                    contact = clear(a.feet + up(.45F), tip) && clear(tip, p + up(.85F));
                }
            }
        }
        if (stag) {
            contact = false;
            if (!a.hit && (ramming || t - a.started >= 10U)) {
                const auto pose = HartPose::sample(a.action, progress(a), static_cast<float>(t * birch::kWorldFixedStep));
                if (const auto point = hart_contact(pose, ramming, {ahead, d.y, across})) {
                    const auto at = a.feet + a.facing * point->x + right(a.facing) * point->z + up(point->y);
                    contact = clear(a.feet + up(.83F), at) && clear(at, p + up(.88F));
                }
            }
        }
        if (!a.hit && contact && std::abs(d.y) < 1.65F && clear(a.feet + up(.83F), p + up(.88F))) {
            a.hit = true; // A shield or ward also spends the contact.
            (void)world_.apply_entity_hit(*a.body, *a.target, birch::Attribute::health,
                                          -(stag && !ramming ? 22.F : profile(a.kind).damage));
        }
        bool end = t >= a.until;
        if (ramming) {
            if (stag)
                for (const auto fin : fins)
                    if (length(flat(fin - a.feet - a.facing * 1.7F)) < 2.4F)
                        a.caught = true;
            end |= a.caught || dot(a.aim - a.feet, a.facing) < (leaper ? (a.jump ? -1.1F : .75F)
                                                                : stag ? -3.F
                                                                       : .67F);
            if (!end && !steer(a, a.facing, leaper ? leapSpeed : 9.F,
                               leaper && a.jump && t == a.started + runUp)) {
                end = !leaper || t > a.started + 12;
                if (leaper && end)
                    skirt(a, a.facing);
            }
        }
        if (end)
            finish(a);
    }

    void circuit_step(Actor &a) {
        if (lengthSquared(circuit[a.waypoint] - a.feet) < .65F)
            a.waypoint = (a.waypoint + 1U) % static_cast<unsigned>(circuit.size());
        auto dir = normalized(flat(circuit[a.waypoint] - a.feet));
        if (!steer(a, dir, profile(a.kind).speed)) {
            // Reacquire the route from a missed charge beside a fin. Tangent
            // steering is still collision tested over the entire footprint.
            const auto fin = lengthSquared(a.feet - fins[0]) < lengthSquared(a.feet - fins[1])
                                 ? fins[0]
                                 : fins[1];
            const auto out = normalized(flat(a.feet - fin));
            dir = right(out) * ((a.waypoint < 8U) ? -1.F : 1.F) + out * .24F;
            if (!steer(a, dir, 4.5F) && !steer(a, out, 4.F))
                a.waypoint = (a.waypoint + 1U) % static_cast<unsigned>(circuit.size());
        }
        if (dir != Vec3{})
            a.facing = normalized(dir);
    }
    void chase(Actor &a) {
        const auto t = world_.time();
        const float sign = (a.slot % 2U) ? -1.F : 1.F;
        const auto to = a.last - a.feet;
        const auto direct = normalized(flat(to));
        const float distance = length(flat(to));
        const auto sidestep = right(direct) * sign;
        const auto spec = profile(a.kind);
        const bool knows = a.target && active(*a.target);
        const bool linedUp = knows && a.sees && clear(a.feet + up(spec.eye), a.last + up(1.F));
        const bool canAct = linedUp && t >= a.nextAttack && !reserved(*a.target);
        if (a.kind == Species::hart) {
            const auto stage = state_.view.phase;
            if (canAct && distance <= 3.05F && std::abs(to.y) < 1.7F)
                return attack(a, loadSweep, a.last);
            if (canAct && stage >= 2 &&
                (distance > 14.F || std::abs(to.y) > 1.7F || a.serial % 3 == 1))
                return attack(a, loadBolt, a.last);
            if (canAct && distance <= spec.reach && std::abs(to.y) < 1.7F &&
                has_escape(a.last, direct))
                return attack(a, loadRush, a.last);
            circuit_step(a);
            return;
        }
        if (a.kind == Species::knock) {
            if (knows && call_ && !reserved(*a.target)) {
                exposed_ = std::exchange(call_, std::nullopt);
                return attack(a, loadRush, knockBanks[*exposed_]);
            }
            if (canAct) {
                exposed_.reset();
                return attack(a,
                              distance <= spec.reach && a.serial % 2U == 0 &&
                                      has_escape(a.last, direct)
                                  ? loadRush
                                  : loadBolt,
                              a.last);
            }
            const auto inward = normalized(flat(a.home - a.feet));
            a.facing = knows ? direct : inward;
            if (length(a.home - a.feet) > 1.F)
                (void)steer(a, inward, 3.6F);
            return;
        }
        if (a.kind == Species::skipper && knows) {
            if (a.flankUntil > t) {
                if (lengthSquared(flat(a.feet - a.flank)) < .36F)
                    a.rounding = true;
                if (a.rounding && (lengthSquared(flat(a.feet - a.corner)) < .36F ||
                                   (linedUp && lane(a.feet, a.last)))) {
                    a.flankUntil = 0;
                } else {
                    a.facing = normalized(flat((a.rounding ? a.corner : a.flank) - a.feet));
                    if (steer(a, a.facing, a.rounding ? spec.speed : 5.F))
                        a.stalls = 0;
                    else if (++a.stalls > 18)
                        a.flankUntil = 0;
                    return;
                }
            }
            if (a.stalls >= 12 && t >= a.nextAttack) {
                skirt(a, direct);
                return;
            }
        }
        if (canAct && distance <= spec.reach &&
            (a.kind == Species::shade || std::abs(to.y) < 1.4F)) {
            if (a.kind == Species::shade)
                return attack(a, loadBolt, a.last);
            if (a.kind == Species::creelback)
                return attack(a, loadSweep, a.last);
            if (has_escape(a.last, direct)) {
                if (a.kind == Species::skipper && !lane(a.feet, a.last)) {
                    skirt(a, direct);
                    return;
                }
                return attack(a, loadRush, a.last);
            }
        }
        // Reserve distinct flanks by pack slot. An enemy pinned by a shot
        // slides out of the lane first, then closes behind a different angle.
        Vec3 aim;
        float speed = spec.speed;
        if (!knows && a.group == 6 && a.kind == Species::shade &&
            (state_.view.rig & 2U) && !state_.view.riding) {
            // The clatter of an empty ore cage pulls the roost off the dry trail.
            aim = route[23] + sidestep * 1.5F;
            speed = 3.6F;
        } else if (!knows) {
            const auto arc = static_cast<float>(t % 3000U) * .004F + static_cast<float>(a.id);
            aim = a.home + Vec3{std::sin(arc), 0, std::cos(arc)} * 1.74F;
            speed = 1.35F;
        } else if (a.group < wood && (a.stalls >= 28 || std::abs(to.y) > 3.7F) && t < a.memory) {
            const auto rock = cover(a.group, a.slot % 2U ? -1 : 1);
            aim = rock + normalized(flat(rock - a.last)) * 2.17F;
        } else if (t < a.dodgeUntil && distance > 4.F) {
            aim = a.feet + direct + sidestep * 1.7F;
        } else if (distance < spec.reach && linedUp) {
            aim = a.feet + sidestep * 2.F - direct * (distance < 2.F ? 1.4F : 0.F);
        } else {
            const float spread = a.slot == 0 ? .13F : a.slot == 1 ? .49F : .34F;
            aim = a.last + sidestep * std::min(3.65F, distance * spread);
            // The last observation is a location. Once there, inspect the
            // other side rather than following an unseen actor's live pose.
            if (!linedUp && distance < 2.F)
                aim = a.last + right(a.facing) * sign * 2.8F;
        }
        auto dir = normalized(flat(aim - a.feet));
        if (a.kind != Species::skipper && a.stalls > 4 && a.stalls < 24)
            dir = right(dir) * sign;
        for (const auto &other : groups_[a.group].members) {
            if (!other.body || other.id == a.id)
                continue;
            const auto apart = flat(a.feet - other.feet);
            if (lengthSquared(apart) < 1.8F)
                dir += normalized(apart) * .96F;
        }
        if (lengthSquared(flat(aim - a.feet)) < .06F)
            dir = {};
        if (dir != Vec3{})
            a.facing = (a.kind == Species::creelback && linedUp) ? direct : normalized(dir);
        const bool moved = steer(a, dir, speed);
        if (moved)
            a.stalls = 0;
        else if (++a.stalls >= 90)
            a.stalls = 0;
    }
    void update(Actor &a) {
        const auto t = world_.time();
        if (a.health <= 0.F)
            return;
        if (!a.body) {
            // Longbow openings can originate two columns away. Requiring a
            // full player-spawn halo here would hide a perfectly visible foe.
            if (!world_.terrain().collision_ready(column(a.feet)))
                return;
            a.body = world_.spawn_mortal_entity(a.feet, {0.F, a.maximum, a.health});
            if (!a.body)
                return;
            a.started = t;
            a.nextAttack = t + 12;
        }
        if(a.group==tarn && state_.view.reveal) {
            a.started=t;
            a.nextAttack=t+72;
            return;
        }
        a.iced = actions_inhibited(world_, *a.body);
        if (a.iced) {
            phase(a, recover, 24);
            return;
        }
        if (a.kind == Species::shade && t >= a.pulse) {
            const auto victim =
                birch_demo::closest_encounter_player(world_, players_(), a.feet, [&](Vec3 p) {
                    return std::abs(p.y - a.feet.y) < 1.F &&
                           length(flat(p - a.feet)) <= auraRadius &&
                           clear(a.feet + up(1.17F), p + up(1.F));
                });
            if (victim && (a.group != tarn || entrant(*victim))) {
                (void)world_.apply_entity_hit(*a.body, *victim, birch::Attribute::health, -7.F);
                a.pulse = t + 90;
                if (ward_stunned(world_, *a.body)) {
                    phase(a, recover, 24);
                    return;
                }
            }
        }
        if (busy(a.action)) {
            act(a);
            return;
        }
        if (a.action == recover && t < a.until) {
            if (a.kind == Species::skipper)
                (void)steer(a, {}, 0.F);
            return;
        }
        sense(a);
        if (a.action == recover) {
            if (a.kind == Species::knock)
                exposed_.reset();
            a.nextAttack = t + (a.kind == Species::hart ? 69U : 25U);
        }
        const auto next = a.target ? pursue : prowl;
        if (a.action != next)
            phase(a, next, 0);
        chase(a);
    }
    void project(const Actor &a) {
        if (!a.body || a.health <= 0)
            return;
        const auto now = world_.time();
        const auto elapsed = static_cast<std::uint32_t>(now - a.started);
        auto &view = state_.view;
        const auto stage = a.group == tarn   ? view.phase
                           : a.group == pool ? view.snags
                                             : std::uint8_t{};
        view.enemies.push_back({a.id, a.serial, elapsed, a.kind, a.feet, a.aim,
                                std::atan2(a.facing.z, a.facing.x), a.health, a.maximum,
                                progress(a), a.action, stage, a.iced});
        if (a.kind == Species::hart && view.phase == 3) {
            // Same-time opposite fork. No entity, hit box, contact or wake.
            const auto mirror = hart * 2.F - a.feet;
            view.enemies.push_back({a.id | 0x80000000U, a.serial, elapsed, Species::echo, mirror,
                                    hart * 2.F - a.aim, std::atan2(-a.facing.z, -a.facing.x), 0.F,
                                    0.F, progress(a), a.action, stage, a.iced});
        }
    }
    void first_pass() {
        auto &view = state_.view;
        auto &herd = groups_[wood].members;
        const auto t = world_.time();
        view.charge = false;
        if ((view.openings & 8U) || state_.breakRoots || !nearby(wood, 23.F)) {
            if (!herd.empty())
                discard(wood);
            return;
        }
        if (herd.empty()) {
            if (t < woodReady_)
                return;
            // The first pass has the same locked warning, sweep and terrain
            // constraints as a Tarn charge. Baiting it off line leaves the
            // wall intact. This sighting has no separate health pool to farm.
            const Vec3 start = camps[wood] + Vec3{2.5F, 0, 0};
            for (const auto id : players_()) {
                if (!inside(id, wood, 17.F) || reserved(id))
                    continue;
                const auto p = world_.entities().get(id)->position;
                const auto delta = flat(p - start);
                if (delta.x < 2.F || p.x > roots.x + 1.F || std::abs(delta.z) > 3.5F ||
                    !clear(start + up(1.6F), p + up(1.F)) || !has_escape(p, normalized(delta)))
                    continue;
                auto body = world_.spawn_mortal_entity(start, {0, 1, 1});
                if (!body)
                    return;
                add(wood, Species::hart, start, 1.F);
                auto &a = herd.front();
                a.body = body;
                a.target = id;
                attack(a, loadRush, start + normalized(delta) * 11.F);
                break;
            }
            if (herd.empty())
                return;
        }
        auto &a = herd.front();
        if (a.body && a.target && active(*a.target)) {
            act(a);
            if (a.feet.x >= roots.x - .05F && std::abs(a.feet.z - roots.z) <= 1.85F) {
                state_.breakRoots = true;
                play_encounter_sound(world_, roots + up(1), EncounterSound::heavy);
            } else if (a.action == loadRush || a.action == rush) {
                view.charge = true;
                project(a);
                view.enemies.back().health = view.enemies.back().maximum = 0;
                return;
            }
        }
        discard(wood);
        woodReady_ = t + 150;
    }
    void special_groups() {
        auto &view = state_.view;
        auto &fish = groups_[pool];
        if (view.fishery == 2) {
            if (fish.members.empty())
                add(pool, Species::knock, oldKnock);
            else if (fish.members[0].health <= 0.F)
                view.fishery = 4;
            else if (fish.committed && !nearby(pool, 37.F)) {
                view.fishery = 1;
                view.snags = 0;
            }
        }
        if (view.fishery != 2 && !fish.members.empty()) {
            discard(pool);
            call_.reset();
            exposed_.reset();
        }
        if (view.phase == 0 || view.phase >= 4)
            return;
        auto &boss = groups_[tarn];
        if (!fighting_) {
            const auto count = std::ranges::count_if(
                state_.players, [](const auto &p) { return p.second.entered; });
            add(tarn, Species::hart, state_.trueTrack ? circuit[5] : hart,
                profile(Species::hart).health +
                    400.F * static_cast<float>(count > 0 ? count - 1 : 0));
            boss.members[0].waypoint = 1;
            if (state_.trueTrack) {
                auto &a = boss.members[0];
                a.waypoint = 6;
                a.facing = {1.F, 0.F, 0.F};
                phase(a, recover, 255);
            }
            fighting_ = true;
        }
        const auto hp = boss.members[0].health;
        if (hp <= 0.F || !nearby(tarn, 33.F)) {
            const bool won = hp <= 0.F;
            state_.finish_hunt(won);
            discard(tarn);
            fighting_ = false;
            return;
        }
        const auto fraction = hp / boss.members[0].maximum;
        if (fraction <= .65F && view.phase == 1) {
            view.phase = 2;
            add(tarn, Species::shade, boss.members[0].feet);
        }
        if (fraction <= .30F)
            view.phase = 3;
    }
    void sightings() {
        auto &view = state_.view;
        const auto t = static_cast<float>(world_.time() % 14400U) / 120.F;
        if (view.fishery == 3 && nearby(pool, 44.F)) {
            const auto a = t * .5235988F;
            const auto p = oldKnock + Vec3{std::cos(a) * 6.F, 0, std::sin(a) * 3.F};
            view.enemies.push_back({0x7ffffffdU,
                                    0,
                                    0,
                                    Species::knock,
                                    p,
                                    {},
                                    std::atan2(std::cos(a), -2.F * std::sin(a)),
                                    0,
                                    0,
                                    0,
                                    prowl,
                                    3,
                                    false});
        }
        if (view.phase || view.complete)
            return;
        if (!std::ranges::any_of(players_(), [&](Entity id) {
                return living(id) && length(world_.entities().get(id)->position - huntStart) < 38.F;
            }))
            return;
        // A fleeting glimpse before the ford. The reflected trail has no
        // physical wake or white tail, and carries no combat identity.
        const auto beat = std::fmod(t, 12.F);
        if (beat >= 3.F)
            return;
        for (unsigned i = 0; i < 2; ++i) {
            const auto p = huntStart + Vec3{-7.15F + 4.74F * beat, 0, i ? -1.65F : 1.65F};
            view.enemies.push_back({0x7ffffffaU + i,
                                    0,
                                    0,
                                    i ? Species::echo : Species::hart,
                                    p,
                                    {},
                                    0,
                                    0,
                                    0,
                                    0,
                                    pursue,
                                    0,
                                    false});
        }
    }

  public:
    void step() {
        if (!world_.ready())
            return;
        state_.view.enemies.clear();
        std::erase_if(flights_, [&](auto shot) { return !world_.entity_alive(shot.id); });
        for (auto &pack : groups_)
            for (auto &a : pack.members) {
                if (!a.body)
                    continue;
                a.health = world_.entity_health(*a.body).value_or(0.F);
                if (a.health <= 0.F)
                    retire(a);
            }
        special_groups();
        first_pass();
        sightings();
        for (unsigned i = 0; i < groups_.size(); ++i) {
            auto &pack = groups_[i];
            if (i == wood || pack.members.empty())
                continue;
            if (i < wood && pack.committed) {
                const bool wiped = !pack.participants.empty() &&
                                   std::ranges::all_of(pack.participants, [&](Entity id) {
                                       return world_.entity_dead(id);
                                   });
                if (wiped && std::ranges::any_of(pack.members,
                                                 [](const Actor &a) { return a.health > 0; })) {
                    discard(i);
                    populate(i);
                } else {
                    std::erase_if(pack.participants,
                                  [&](Entity id) { return !active(id) || !inside(id, i, 53.F); });
                    pack.committed = !pack.participants.empty();
                }
            }
            if (!nearby(i, 56.F)) {
                for (auto &a : pack.members)
                    if (a.body)
                        retire(a);
                continue;
            }
            for (auto &a : pack.members) {
                update(a);
                project(a);
            }
        }
    }
};
} // namespace dangerous_cavern::knockwater
