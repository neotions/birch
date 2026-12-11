#include "dangerous_encounters.hpp"
#include "dangerous_dungeon.hpp"
#include "birch/animation.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace birch_demo {
namespace {
using namespace birch;
constexpr float kTau = 2.F * std::numbers::pi_v<float>;
constexpr std::uint32_t kFollowThrough = 40, kShadeRearm = 90;
namespace dd = dangerous_dungeon;
constexpr float kShadeFaceHeight = 1.74F;
constexpr std::array kFlightAnchors{
    Vec3{122,48,143}, Vec3{186,23,110}, Vec3{187,42,205}, Vec3{52,49,112}
};

dd::EnemyProfile encounter_profile(dd::Mob kind, float intensity, bool superior) noexcept {
    auto spec = dd::profile(kind);
    if (intensity == 1.F && !superior)
        return spec;
    spec.health *= intensity * (superior ? 1.38F : 1.F);
    spec.damage *= (0.5F + intensity * 0.5F) * (superior ? 1.19F : 1.F);
    if (superior) {
        spec.recovery = spec.recovery * 4U / 5U;
        spec.leash += 1.F;
    }
    return spec;
}

std::string_view superior_name(dd::Mob kind) noexcept {
    constexpr std::array<std::string_view, 8> names{
        "Superior Night Shade", "Superior Cave Giant", "Superior Lantern Shade",
        "Superior Glassback", "Superior Spore Bell", "Superior Prism Shade",
        "Superior Cinderback", "Superior Highwayman"};
    return names[static_cast<std::size_t>(kind)];
}

constexpr Vec3 metres(float x, float y, float z) noexcept {
    return Vec3{x, y, z} * kWorldVoxelSize;
}


[[nodiscard]] constexpr Aabb centered(Vec3 center, Vec3 size) noexcept {
    return {center-size*.5F, center+size*.5F};
}

[[nodiscard]] bool alive(const WorldPlay &play, EntityHandle actor) noexcept {
    return !play.entity_dead(actor) && play.entities().health(actor).value_or(0.F) > 0.F;
}
[[nodiscard]] bool clear_line(const WorldPlay &play, Vec3 from, Vec3 to) {
    const auto delta = to-from;
    const auto d2 = lengthSquared(delta);
    if (d2 < 1e-6F)
        return true;
    const auto length = std::sqrt(d2);
    const auto trace = play.terrain().solid_ray(from, delta/length, length);
    return trace.status == QueryStatus::complete && !trace.hit && !trace.outsideWorld;
}

float seconds_at(GrowthTick tick, float alpha = 1.F) noexcept {
    const auto before = tick > 0 ? tick-1 : 0;
    return (static_cast<float>(before) + std::clamp(alpha, 0.F, 1.F)) /
           static_cast<float>(kWorldTicksPerSecond);
}

void body_part(std::vector<DangerousPart> &out, Vec3 origin, float yaw, Vec3 center,
               Vec3 size, Color color) {
    const auto c = std::cos(yaw), s = std::sin(yaw);
    out.push_back({origin + Vec3{center.x*c-center.z*s, center.y, center.x*s+center.z*c},
                   size, color, yaw});
}

std::array<DangerousPart, 5> shade_swarm(Vec3 origin, float seconds, float phase, Color tint) noexcept {
    std::array<DangerousPart, 5> parts{};
    const float time = seconds * kTau / 3.6F + phase;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto shard = static_cast<float>(i);
        const auto t = time + shard*kTau/static_cast<float>(parts.size());
        const auto h = .25F*std::sin(2.F*t + shard);
        // Keep the original five silhouettes orbiting the pulsing aura.
        parts[i] = {origin + Vec3{1.16F*std::cos(t), h, 1.16F*std::sin(t)},
                    {.20F+shard*.025F, .28F, .20F+shard*.025F},
                    {tint.r*.58F, tint.g*.55F, tint.b*.71F, .58F+shard*.055F}, 0.F};
    }
    return parts;
}

void draw_shade(std::vector<DangerousPart> &out, Vec3 p, float yaw, float seconds, float phase,
                float charge) {
    const float y = .13F*std::sin(seconds*kTau/2.8F + phase);
    constexpr Color ink{.14F, .10F, .23F, .82F};
    constexpr Color shroud{.27F, .18F, .43F, .70F};
    const auto eye = dd::casting_eye(dd::Mob::shade,charge);
    const Vec3 eyeSize{.017F,.049F+.066F*charge,.085F+.042F*charge};
    constexpr Color mouth{.06F, .043F, .091F, .91F};
    body_part(out,p,yaw,{0.F,1.71F+y,0.F},{.39F,.39F,.43F},ink);
    body_part(out,p,yaw,{0.F,1.35F+y,0.F},{.41F,.35F,.68F},shroud);
    body_part(out,p,yaw,{0.F,.99F+y,0.F},{.43F,.38F,.51F},ink);
    body_part(out,p,yaw,{0.F,.67F+y,0.F},{.40F,.27F,.56F},shroud);
    body_part(out,p,yaw,{0.F,.46F+y,0.F},{.26F,.16F,.39F},ink);
    body_part(out,p,yaw,{.205F,kShadeFaceHeight+y,-.098F},eyeSize,eye);
    body_part(out,p,yaw,{.205F,kShadeFaceHeight+y,.098F},eyeSize,eye);
    body_part(out,p,yaw,{.201F,1.638F+y,0.F},{.015F,.032F,.12F},mouth);
}

void draw_giant(std::vector<DangerousPart> &out, Vec3 p, float yaw, float seconds, float strike, float stride) {
    const auto breathe = .032F*std::sin(seconds*kTau/3.3F);
    const Color slate{.28F,.26F,.31F,1.F}, spine{.36F,.33F,.38F,1.F},
                shade{.20F,.177F,.215F,1.F}, cinder{.78F+.18F*strike,.39F+.17F*strike,.21F,1.F};
    // Seams read as slabs of broken slate with ember light underneath, not
    // a scaled-up human. Long asymmetrical arms silhouette the strike clearly.
    body_part(out,p,yaw,{-.09F,1.21F,0.F},{.78F,.54F,1.19F},shade);
    body_part(out,p,yaw,{-.12F,1.77F+breathe,0.F},{.95F,.67F,1.51F},slate);
    body_part(out,p,yaw,{-.19F,2.26F+breathe,0.F},{.97F,.57F,1.71F},spine);
    body_part(out,p,yaw,{.09F,2.60F+breathe,0.F},{.71F,.47F,.89F},shade);
    body_part(out,p,yaw,{.14F,2.74F+breathe,0.F},{.78F,.24F,.98F},slate);
    body_part(out,p,yaw,{-.37F,2.63F+breathe,.34F},{.55F,.61F,.30F},spine);
    body_part(out,p,yaw,{-.51F,2.42F+breathe,-.49F},{.38F,.46F,.34F},spine);
    for (const float side : {-1.F,1.F}) {
        const auto wide = side*.51F;
        const auto leg = stride*side;
        body_part(out,p,yaw,{-.1F+.16F*leg,.70F,wide},{.54F,.75F,.55F},slate);
        body_part(out,p,yaw,{.04F+.29F*leg,.21F+.11F*std::max(0.F,leg),wide},
                  {.81F,.42F,.64F},shade);
        const float lift = strike*(side > 0.F ? 1.F : .71F);
        const auto shoulder = side*1.0F;
        body_part(out,p,yaw,{-.04F,2.16F+breathe,shoulder},{.82F,.56F,.52F},spine);
        body_part(out,p,yaw,{.19F+.57F*lift-.16F*leg,1.64F+.47F*lift,shoulder+side*.10F},
                  {.63F,.76F,.55F},slate);
        body_part(out,p,yaw,{.30F+1.01F*lift-.28F*leg,1.13F+.76F*lift,shoulder+side*.17F},
                  {.71F,.64F,.59F},shade);
        body_part(out,p,yaw,{.454F,2.637F+breathe,side*.231F},{.020F,.066F,.146F},cinder);
    }
    body_part(out,p,yaw,{.392F,1.976F+breathe,.08F},{.020F,.052F,.62F},cinder);
}

float charge_at(std::optional<GrowthTick> impact, GrowthTick now, float alpha, unsigned windup) {
    if (!impact || !windup)
        return 0.F;
    const auto left = static_cast<double>(*impact)-static_cast<double>(now)+1.0-
                      static_cast<double>(std::clamp(alpha,0.F,1.F));
    const auto t = left > 0.0 ? 1.0-left/static_cast<double>(windup)
                              : 1.0+left/static_cast<double>(kFollowThrough);
    return AnimationTrack<float>{0.F,1.F,AnimationCurve::smooth}.sample(static_cast<float>(t));
}

Vec3 cast_origin(dd::Mob kind, Vec3 feet, float seconds, float phase) noexcept {
    if (dd::shade(kind))
        return feet + Vec3{0.F,kShadeFaceHeight+.13F*std::sin(seconds*kTau/2.8F+phase),0.F};
    return feet + dd::model_body(kind,seconds).offset + Vec3{0.F,.415F,0.F};
}

void draw_aura(std::vector<DangerousPart> &out, Vec3 feet, Color tint, float glow) {
    // Draw the actual outer damage radius, independently of the orbiting art.
    constexpr int segments = 24;
    for (int n = 0; n < segments; ++n) {
        const auto a = kTau*static_cast<float>(n)/static_cast<float>(segments);
        out.push_back({feet+Vec3{dd::auraRadius*std::cos(a),.16F,dd::auraRadius*std::sin(a)},
                       {.031F,.033F,.365F},{tint.r,tint.g,tint.b,.20F+.37F*glow},a});
    }
}
} // namespace

void append_shade_figure(std::vector<DangerousPart> &out, Vec3 feet, float yaw, float seconds,
                         float phase, float charge) {
    draw_shade(out, feet, yaw, seconds, phase, charge);
}

struct DangerousEncounters::PageQuest {
    ObjectiveHandle objective{};
    EntityHandle hubLedger;
    std::array<EntityHandle, dd::enemies.size()> guards{};
    std::array<std::optional<GrowthTick>, dd::reliquaries.size()> openedAt{};
    std::array<std::optional<EntityHandle>, dd::bookLeaves.size()> looseLeaves{};
    std::uint8_t collected{};

    [[nodiscard]] bool unlocked(const WorldPlay &play, std::size_t room) const noexcept {
        const auto &group = dd::reliquaries[room];
        for (std::size_t i = group.firstGuard; i < group.firstGuard + group.guardCount; ++i) {
            const auto health = play.entities().health(guards[i]);
            // A missing identity is not a kill, and must not unlock a chest.
            if (!health || *health > 0.F)
                return false;
        }
        return true;
    }

    [[nodiscard]] ObjectiveMarker marker(std::uint8_t bits) const {
        const std::string prefix = std::to_string(std::popcount(bits)) + "/5 pages  |  ";
        std::optional<std::size_t> openRoom;
        for (std::size_t i = 0; i < dd::reliquaries.size(); ++i) {
            if ((bits & dd::leaf_bit(i)) != 0 || !openedAt[i])
                continue;
            if (!openRoom || *openedAt[i] > *openedAt[*openRoom])
                openRoom = i;
        }
        if (!openRoom)
            return {kDangerousSpawn, prefix + "Find the five guarded chests"};
        // Point to the room where a page is visible, never to the hidden chest.
        const auto &room = dd::reliquaries[*openRoom];
        return {room.roomCenter, prefix + "Take the loose page (F) in " + room.roomName};
    }

    void open(WorldPlay &play, EntityHandle actor, std::size_t room) {
        if (actor != play.player_handle() || play.player_dead() || openedAt[room] ||
            !unlocked(play, room))
            return;
        const auto leaf = play.spawn_world_item(dd::bookLeaves[room].id, dd::page_in_chest(room));
        if (!leaf)
            return;
        looseLeaves[room] = *leaf;
        openedAt[room] = play.time();
        (void)play.set_objective_marker(objective, marker(collected));
    }

    [[nodiscard]] std::optional<std::size_t> find_leaf(EntityHandle item) const noexcept {
        for (std::size_t i = 0; i < looseLeaves.size(); ++i)
            if (looseLeaves[i] == item)
                return i;
        return {};
    }

    void take(WorldPlay &play, const WorldItemPickedUp &pickup) {
        const auto page = find_leaf(pickup.item);
        if (!page || pickup.actor != play.player_handle() || !play.owns_world_item(pickup.item))
            return;
        const auto next = static_cast<std::uint8_t>(collected | dd::leaf_bit(*page));
        if (next == dd::allPages) {
            if (!play.set_objective_state(objective, ObjectiveState::completed))
                return;
            (void)play.set_objective_marker(objective, std::nullopt);
        } else if (!play.set_objective_marker(objective, marker(next))) {
            return;
        }
        // WorldItemPickedUp is authoritative. The leaf now lives in the
        // book's quest record, not as a duplicate usable inventory object.
        if (!play.destroy_world_item(pickup.item))
            throw std::logic_error("Hollow Book page identity lost during pickup");
        looseLeaves[*page].reset();
        collected = next;
    }
};

EntityHandle DangerousEncounters::add_actor(WorldPlay &play, const dd::EnemySpec &enemy) {
    if (actorCount_ == actors_.size())
        throw std::logic_error("Too many authored combat actors");
    const auto kind = enemy.kind;
    if (static_cast<std::size_t>(kind) >= dd::enemyProfiles.size() ||
        !std::isfinite(enemy.yaw) || !std::isfinite(enemy.intensity) ||
        enemy.intensity < .5F || enemy.intensity > 2.F)
        throw std::logic_error("Invalid combat actor tuning");
    const auto spec = encounter_profile(kind, enemy.intensity, enemy.superior);
    const auto body = play.spawn_mortal_entity(enemy.feet, {0.F, spec.health, spec.health});
    if (!body)
        throw std::logic_error("Invalid Dangerous Realm actor");
    auto &actor = actors_[actorCount_++];
    actor.body = *body;
    actor.kind = kind;
    actor.home = enemy.feet;
    actor.intensity = enemy.intensity;
    actor.superior = enemy.superior;
    actor.previousYaw = actor.yaw = enemy.yaw;
    if (dd::caster(kind)) {
        actor.swarm = play.spawn_passive_entity(enemy.feet + Vec3{0.F, 1.17F, 0.F});
        if (!actor.swarm)
            throw std::logic_error("Invalid Shade swarm placement");
    }
    const auto idle = Vec3{std::cos(actor.yaw),0.F,std::sin(actor.yaw)};
    if (!play.attach_behavior(*body, play.player_handle(), 4U,
            [idle](const BehaviorObservation &v) -> std::optional<FaceIntent> {
                return FaceIntent{v.targetPosition ? *v.targetPosition-v.position : idle};
            }, idle) ||
        !play.configure_aggro(*body, {spec.notice,spec.lose,spec.leash,spec.noticeHold},
            [&play, aimHeight = kind == dd::Mob::giant ? 1.5F : dd::shell(kind) ? .60F : 1.2F]
            (const BehaviorObservation &view) {
                return view.targetPosition && clear_line(play, view.position+Vec3{0.F,aimHeight,0.F},
                                                        *view.targetPosition+Vec3{0.F,1.F,0.F});
            }))
        throw std::logic_error("Invalid Dangerous Realm aggro definition");
    return *body;
}

std::vector<EntityHandle> DangerousEncounters::add_room(WorldPlay &play,
                                                       std::span<const dd::EnemySpec> members) {
    if (pages_ || (!authoredRooms_ && actorCount_ != 0) || members.empty() ||
        members.size() > actors_.size() - actorCount_)
        throw std::logic_error("Invalid authored room roster");
    authoredRooms_ = true;
    std::vector<EntityHandle> handles;
    handles.reserve(members.size());
    for (const auto &member : members)
        handles.push_back(add_actor(play, member));
    return handles;
}

DangerousEncounters::DangerousEncounters(WorldPlay &play, std::span<const Vec3> nightShadeHomes) {
    set_standalone_actors(play, nightShadeHomes);
}

void DangerousEncounters::set_standalone_actors(WorldPlay &play, std::span<const Vec3> homes,
                                               std::optional<Vec3> highwayman) {
    if (pages_ || authoredRooms_)
        return; // Night sync must never retire authored encounter guards.
    for (std::size_t i = 0; i < actorCount_; ++i) {
        auto &actor = actors_[i];
        if (actor.swarm)
            (void)play.despawn_game_actor(*actor.swarm);
        (void)play.despawn_game_actor(actor.body);
        actor = {};
    }
    actorCount_ = 0;
    for (const auto feet : homes)
        add_actor(play, {dd::Mob::shade, feet});
    if (highwayman)
        add_actor(play, {dd::Mob::highwayman, *highwayman});
}

DangerousEncounters::DangerousEncounters(WorldPlay &play) : pages_(std::make_shared<PageQuest>()) {
    static_assert(std::tuple_size_v<decltype(actors_)> >= dd::enemies.size());
    for (std::size_t i = 0; i < dd::enemies.size(); ++i) {
        add_actor(play, dd::enemies[i]);
        pages_->guards[i] = actors_[i].body;
    }
    const auto ledger = play.spawn_passive_entity(play.definition().spawn() + Vec3{-1.16F,0.F,2.55F});
    if (!ledger)
        throw std::logic_error("Invalid Hollow Book waystone placement");
    pages_->hubLedger = *ledger;
    static const auto pageSchema = ItemAttributeSchema::create({});
    for (const auto &leaf : dd::bookLeaves)
        if (!play.register_world_item({.id = std::string{leaf.id}, .name = std::string{leaf.name},
                .schema = pageSchema,
                .action = [](ItemInstanceAttributes &, WorldItemAction) noexcept { return false; },
                .emitter = {}, .pickupHalf = dd::pageHalf,
                .pickupColor = {.97F,.86F,.62F,1.F}}))
            throw std::logic_error("Invalid Hollow Book page definition");

    const auto objective = play.create_objective("Recover the Hollow Book",
                                                 ObjectiveState::active, pages_->marker(0));
    if (!objective)
        throw std::logic_error("Could not register the Dangerous Realm page objective");
    pages_->objective = *objective;
    play.on_world_item_picked_up([&play, weak = std::weak_ptr<PageQuest>(pages_)](
            const EntityRegistry &, const WorldItemPickedUp &pickup, GameplayRules::Commands &out) {
        if (const auto quest = weak.lock(); quest && quest->find_leaf(pickup.item))
            out.emplace_back([&play, quest, pickup](EntityRegistry &) { quest->take(play, pickup); });
    });
    for (std::size_t i = 0; i < dd::reliquaries.size(); ++i) {
        const auto center = dd::chest_center(i);
        if (!play.add_interaction_prop(
                {"Page reliquary", {center-dd::chestHalf, center+dd::chestHalf},
                 {.24F,.14F,.105F,1.F}, {}},
                [&play, state = std::weak_ptr<PageQuest>(pages_), i](EntityHandle actor) {
                    if (const auto quest = state.lock())
                        quest->open(play, actor, i);
                }))
            throw std::logic_error("Invalid Dangerous Realm reliquary placement");
    }

    static_assert(kFlightAnchors.size() * 3U == std::tuple_size_v<decltype(drifters_)>);
    for (std::size_t i = 0; i < drifters_.size(); ++i) {
        const auto entity = play.spawn_passive_entity(kFlightAnchors[i / 3U] * kWorldVoxelSize);
        if (!entity)
            throw std::logic_error("Invalid Dangerous Realm flier placement");
        drifters_[i] = *entity;
    }
}

std::string_view DangerousEncounters::name(EntityHandle handle) const noexcept {
    for (std::size_t i = 0; i < actorCount_; ++i)
        if (actors_[i].body == handle)
            return actors_[i].superior ? superior_name(actors_[i].kind) : dd::profile(actors_[i].kind).name;
    return {};
}

unsigned DangerousEncounters::page_count() const noexcept {
    return static_cast<unsigned>(std::popcount(pages_ ? pages_->collected : std::uint8_t{}));
}

ObjectiveHandle DangerousEncounters::page_objective() const noexcept { return pages_ ? pages_->objective : ObjectiveHandle{}; }

void DangerousEncounters::step(WorldPlay &play) {
    if (!play.ready())
        return;
    const auto now = play.time();
    const auto localFeet = play.position();
    const auto localTorso = localFeet+Vec3{0.F,1.F,0.F};
    // The ambient flight groups scatter away from a close player, then settle.
    for (std::size_t i = 0; pages_ && i < drifters_.size(); ++i) {
        const auto anchor = kFlightAnchors[i / 3U] * kWorldVoxelSize;
        const auto target = lengthSquared(localTorso-anchor) < 12.F ? 1.F : 0.F;
        scatter_[i] += std::clamp(target-scatter_[i], -.006F, .022F);
    }
    // The void is part of this game's world, not an engine-wide respawn rule.
    if (pages_ && localFeet.y < 3.F*kWorldVoxelSize && !play.player_dead()) {
        for (auto &actor : actors_)
            actor.strikeAt.reset();
        play.return_to_spawn();
        return;
    }
    for (std::size_t i = 0; i < actorCount_; ++i) {
        auto &actor = actors_[i];
        const auto kind = actor.kind;
        const auto spec = encounter_profile(kind, actor.intensity, actor.superior);
        const auto *body = play.entities().get(actor.body);
        actor.previousYaw = actor.yaw;
        if (!body || !alive(play,actor.body))
            continue;
        auto target = std::optional{play.player_handle()};
        if (players_) {
            const auto players = players_();
            const auto permitted = [&](Vec3 feet) {
                return !targetEligible_ || targetEligible_(actor.body, feet);
            };
            const auto canKeep = [&](std::optional<EntityHandle> candidate) {
                if (!candidate || std::ranges::find(players, *candidate) == players.end())
                    return false;
                const auto *at = play.entities().get(*candidate);
                return at && alive(play, *candidate) && permitted(at->position);
            };
            if (actor.strikeAt && !canKeep(actor.strikeTarget))
                actor.strikeAt.reset();
            if (actor.strikeAt)
                target = actor.strikeTarget;
            else if (canKeep(actor.observed) && play.aggro_target(actor.body) == actor.observed)
                target = actor.observed;
            else
                target = closest_encounter_player(play, players, body->position, permitted);
            if (target != actor.observed) {
                actor.observed = target;
                (void)play.set_behavior_observed(actor.body, target);
            } else if (!target) {
                // Newly authored encounter entries initially observe the local
                // controller. Clear the unused body in a headless world.
                (void)play.set_behavior_observed(actor.body, {});
            }
        }
        const auto *targetBody = target ? play.entities().get(*target) : nullptr;
        const auto feet = targetBody ? targetBody->position : body->position;
        const auto torso = feet + Vec3{0.F,1.F,0.F};
        const bool targetAlive = target && alive(play, *target);
        const bool inhibited = actionInhibited_ && actionInhibited_(play, actor.body);
        if (inhibited) {
            if (!actor.inhibited)
                actor.inhibitedAt = now;
            actor.inhibited = true;
            // A frozen guard loses a pending attack, not the projectile from
            // a previous release. A short thaw window restores its telegraph.
            actor.strikeAt.reset();
            actor.readyAt = std::max(actor.readyAt, now + 18U);
            continue;
        }
        actor.inhibited = false;
        const bool giant = kind == dd::Mob::giant;
        const bool highwayman = kind == dd::Mob::highwayman;
        const bool engaged = targetAlive && play.aggro_target(actor.body) == target;
        auto facing = play.behavior_facing(actor.body);
        bool giantCanWindup = true;
        if (giant || highwayman) {
            const auto intent = actor.giant.step(play,actor.body,actor.home,engaged,
                                                actor.strikeAt.has_value(),highwayman,target);
            giantCanWindup = intent.canWindup;
            if (intent.facing)
                facing = intent.facing;
            body = play.entities().get(actor.body);
        }
        if ((spec.bolt || giant || highwayman) && actor.strikeAt && now <= *actor.strikeAt)
            facing = actor.lockedAim - body->position;
        if (facing) {
            const float goal = std::atan2(facing->z,facing->x);
            const float delta = std::remainder(goal-actor.yaw,kTau);
            const float turnPerTick = giant ? .033F : .065F;
            actor.yaw += std::clamp(delta,-turnPerTick,turnPerTick);
        }
        {
            const bool inReach = lengthSquared(feet-body->position) <= spec.reach*spec.reach;
            const auto origin = spec.bolt
                ? cast_origin(kind,body->position,seconds_at(now),static_cast<float>(i)*1.43F)
                : body->position + Vec3{0.F,kind == dd::Mob::giant ? 1.4F :
                                                  dd::model_body(kind,seconds_at(now)).offset.y,0.F};
            // Casting requires live sight at the start and release. Losing the
            // lane during wind-up cancels, without resetting the cooldown.
            const bool canCast = spec.bolt && engaged && inReach &&
                                 clear_line(play,origin,torso);
            if (spec.bolt && actor.strikeAt && now <= *actor.strikeAt && !canCast)
                actor.strikeAt.reset();
            if (actor.strikeAt && now == *actor.strikeAt) {
                // One impact per telegraph. A player who moves behind cover
                // or out of the authored attack cone during wind-up is safe.
                const auto towards = normalized(Vec3{feet.x-body->position.x,0.F,feet.z-body->position.z});
                const auto forward = Vec3{std::cos(actor.yaw),0.F,std::sin(actor.yaw)};
                if (canCast) {
                    const auto direction = normalized(actor.lockedAim-origin);
                    const auto player = *target;
                    // Aim is fixed when the telegraph begins. The engine
                    // checks the live player and terrain along the bolt's
                    // flight, so strafing and real cover beat this shot.
                    (void)play.launch_projectile({.actor = actor.body, .position = origin,
                        .velocity = direction * spec.bolt->speed, .lifetime = spec.bolt->lifetime,
                        .color = spec.bolt->color,
                        .light = PointLight{{},spec.bolt->radius,spec.bolt->light}},
                        [&play, player, players = players_, boxes = std::array<HitBox, 1>{}]() mutable
                            -> std::span<const HitBox> {
                            if (players) {
                                const auto active = players();
                                if (std::ranges::find(active, player) == active.end()) return {};
                            }
                            const auto *rider = play.entities().get(player);
                            if (!rider || !alive(play,player))
                                return {};
                            const auto p = rider->position;
                            boxes[0] = {player,0,{p+Vec3{-.27F,.08F,-.27F}, p+Vec3{.27F,1.61F,.27F}}};
                            return boxes;
                        },
                        [attacker = actor.body, player, damage = spec.damage, onMiss = attackAvoided_,
                         onPlayerMiss = playerAttackAvoided_, &play, players = players_](
                            const PointHit &hit, EntityRegistry &entities) {
                            if (hit.status == HitStatus::target && hit.entity == player &&
                                entities.health(player).value_or(0.F) > 0.F)
                                entities.applyHit(attacker, player, Attribute::health, -damage);
                            else if (resolved_projectile_miss(hit)) {
                                if (onPlayerMiss && alive(play, player)) {
                                    const auto active = players();
                                    if (std::ranges::find(active, player) != active.end()) onPlayerMiss(player);
                                } else if (onMiss) {
                                    onMiss();
                                }
                            }
                        });
                } else if (!spec.bolt && engaged && inReach && dot(forward,towards) >= spec.arc &&
                           clear_line(play,origin,torso)) {
                    (void)play.apply_entity_hit(actor.body, *target, Attribute::health, -spec.damage);
                } else if (!spec.bolt && targetAlive && (attackAvoided_ || playerAttackAvoided_)) {
                    const auto sight = play.terrain().solid_ray(origin, normalized(torso-origin), length(torso-origin));
                    if (sight.status == QueryStatus::complete && !sight.outsideWorld) {
                        if (playerAttackAvoided_) playerAttackAvoided_(*target);
                        else attackAvoided_();
                    }
                }
            }
            if (actor.strikeAt && now >= *actor.strikeAt + kFollowThrough)
                actor.strikeAt.reset();
            if (!actor.strikeAt && now >= actor.readyAt &&
                (spec.bolt ? canCast : engaged && inReach && giantCanWindup)) {
                // Offset caster cadence so the room doesn't fire in lockstep.
                actor.strikeAt = now + spec.windup + (spec.bolt ? 7U*static_cast<unsigned>(i%3U) : 0U);
                actor.readyAt = *actor.strikeAt + spec.recovery;
                actor.lockedAim = torso;
                actor.strikeTarget = target;
                if (attackTell_) attackTell_(play,origin,spec.bolt.has_value());
            }
        }
        // One pulse per Shade, not one hit per orbiting shard. The outline
        // drawn below is the same radius, and solid terrain blocks the pulse.
        if (!actor.swarm || !engaged || now < actor.auraReadyAt)
            continue;
        const auto *swarm = play.entities().get(*actor.swarm);
        const auto delta = feet-body->position;
        if (swarm && std::abs(delta.y) < 1.F &&
            delta.x*delta.x + delta.z*delta.z <= dd::auraRadius*dd::auraRadius &&
            clear_line(play,swarm->position,torso) &&
            play.apply_entity_hit(actor.body, *target, Attribute::health, -dd::auraDamage * (actor.superior ? 1.19F : 1.F)))
            actor.auraReadyAt = now+kShadeRearm;
    }
}

namespace {
void draw_highwayman(std::vector<DangerousPart> &out, Vec3 feet, float yaw, float strike, float stride) {
    // Facing is local +X. The raised arm and steel silhouette telegraph
    // the swing in torchlight without an emissive shader or extra light.
    constexpr Color cloak{.22F,.18F,.15F,1.F}, scarf{.47F,.21F,.16F,1.F};
    constexpr Color boots{.14F,.115F,.095F,1.F}, face{.54F,.39F,.29F,1.F};
    constexpr Color iron{.58F,.57F,.54F,1.F};
    const auto part = [&](Vec3 p, Vec3 size, Color c) { body_part(out,feet,yaw,p,size,c); };
    part({-.09F,1.08F,0.F},{.41F,.60F,.53F},cloak);
    part({-.24F,.86F,0.F},{.14F,.86F,.56F},cloak);
    part({.01F,1.56F,0.F},{.36F,.37F,.38F},face);
    part({-.08F,1.68F,0.F},{.44F,.32F,.45F},cloak);
    part({.113F,1.49F,0.F},{.17F,.16F,.39F},scarf);
    part({.04F,.85F,0.F},{.41F,.08F,.52F},boots);
    for (const float side : {-1.F,1.F}) {
        part({stride*.15F*side,.42F,side*.135F},{.21F,.83F,.23F},boots);
        part({.105F+stride*.15F*side,.11F,side*.135F},{.39F,.20F,.24F},boots);
    }
    part({-.02F,1.10F,-.33F},{.19F,.48F,.19F},cloak);
    const auto arm = Vec3{.10F+.26F*strike,1.08F+.49F*strike,.34F};
    part(arm,{.30F,.33F,.17F},cloak);
    part(arm+Vec3{.18F,.04F,.015F},{.15F,.14F,.14F},face);
    part(arm+Vec3{.30F,.065F,.015F},{.07F,.08F,.25F},boots);
    part(arm+Vec3{.52F,.065F,.015F},{.39F,.05F,.10F},iron);
}
} // namespace

std::span<const HitBox> DangerousEncounters::hit_boxes(const WorldPlay &play) const noexcept {
    std::size_t count = 0;
    for (std::size_t i = 0; i < actorCount_; ++i) {
        const auto &actor = actors_[i];
        const auto kind = actor.kind;
        const auto *body = play.entities().get(actor.body);
        if (!body || !alive(play,actor.body))
            continue;
        const auto p = body->position;
        if (kind == dd::Mob::giant) {
            targetBoxes_[count++] = {actor.body,0,centered(p+Vec3{0.F,1.F,0.F},{1.38F,1.98F,1.38F})};
            targetBoxes_[count++] = {actor.body,1,centered(p+Vec3{0.F,2.37F,0.F},{1.56F,1.02F,1.56F})};
        } else if (dd::shade(kind)) {
            targetBoxes_[count++] = shade_hit_box(actor.body,p);
        } else {
            const auto part = dd::model_body(kind, seconds_at(play.time()));
            const auto span = std::max(part.size.x, part.size.z);
            targetBoxes_[count++] = {actor.body,0,centered(p+part.offset,{span,part.size.y,span})};
        }
    }
    return {targetBoxes_.data(),count};
}

std::optional<PointLight> DangerousEncounters::cast_light(const WorldPlay &play, Vec3 eye,
                                                          float renderAlpha) const {
    std::optional<PointLight> closest;
    float best = 8.F*8.F;
    for (std::size_t i = 0; i < actorCount_; ++i) {
        const auto &actor = actors_[i];
        const auto kind = actor.kind;
        const auto &spec = dd::profile(kind);
        if (!spec.bolt || !actor.strikeAt || actor.inhibited || !alive(play,actor.body))
            continue;
        const auto *body = play.entities().get(actor.body);
        if (!body)
            continue;
        const auto charge = charge_at(actor.strikeAt,play.time(),renderAlpha,
                                      spec.windup+7U*static_cast<unsigned>(i%3U));
        if (charge <= .02F)
            continue;
        const auto origin = cast_origin(kind,body->position,seconds_at(play.time(),renderAlpha),
                                        static_cast<float>(i)*1.43F);
        const auto score = lengthSquared(eye-origin);
        if (score < best) {
            best = score;
            closest = PointLight{origin,1.2F+1.3F*charge,spec.bolt->light*(.68F*charge)};
        }
    }
    return closest;
}

std::optional<EnemyPose> DangerousEncounters::visual_pose(const WorldPlay &play, EntityHandle entity,
                                                               float renderAlpha) const {
    for (std::size_t i = 0; i < actorCount_; ++i)
        if (actors_[i].body == entity)
            return visual_pose_at(play, i, renderAlpha);
    return {};
}

std::optional<EnemyPose> DangerousEncounters::visual_pose_at(const WorldPlay &play, std::size_t i,
                                                           float renderAlpha) const {
    const auto &actor = actors_[i];
    const auto *body = play.entities().get(actor.body);
    if (!body || !alive(play, actor.body)) return {};
    const auto &spec = dd::profile(actor.kind);
    const auto now = play.time();
    static_assert(static_cast<unsigned>(dd::Mob::highwayman) + 1 == static_cast<unsigned>(EnemyModel::highwayman));
    EnemyPose pose{
        .model = static_cast<EnemyModel>(static_cast<unsigned>(actor.kind) + 1U),
        .origin = body->position,
        .yaw = std::lerp(actor.previousYaw, actor.yaw, std::clamp(renderAlpha, 0.F, 1.F)),
        .seconds = actor.inhibited ? seconds_at(actor.inhibitedAt) : seconds_at(now, renderAlpha),
        .phase = static_cast<float>(i) * 1.43F,
        .charge = charge_at(actor.strikeAt, now, renderAlpha,
                           spec.windup + (spec.bolt ? 7U * static_cast<unsigned>(i % 3U) : 0U)),
        .superior = actor.superior,
        .frozen = actor.inhibited,
        .windingUp = actor.strikeAt.has_value(),
    };
    if (actor.kind == dd::Mob::giant || actor.kind == dd::Mob::highwayman) {
        const bool frozenGiant = actor.inhibited && actor.kind == dd::Mob::giant;
        pose.committed = frozenGiant ? body->position : actor.giant.render_feet(body->position, renderAlpha);
        pose.walkPhase = frozenGiant ? 0.F : actor.giant.stride(renderAlpha);
    }
    if (const auto *swarm = actor.swarm ? play.entities().get(*actor.swarm) : nullptr) {
        pose.swarm = true;
        pose.committed = swarm->position;
        if (!actor.inhibited && play.aggro_target(actor.body)) {
            const auto remaining = actor.auraReadyAt > now ? actor.auraReadyAt - now : 0U;
            pose.aura = remaining == 0U ? .62F : std::clamp((static_cast<float>(remaining) - 66.F) / 24.F, 0.F, 1.F);
            pose.attacking = true;
        }
    }
    return pose;
}

void DangerousEncounters::append_model(std::vector<DangerousPart> &result, const EnemyPose &pose) {
    if (pose.model < EnemyModel::nightShade || pose.model > EnemyModel::highwayman) return;
    const auto kind = static_cast<dd::Mob>(static_cast<unsigned>(pose.model) - 1U);
    const auto p = pose.origin;
    const auto yaw = pose.yaw;
    const auto seconds = pose.seconds;
    const auto first = result.size();
    if (dd::shade(kind))
        append_shade_figure(result, p, yaw, seconds, pose.phase, pose.charge);
    else if (kind == dd::Mob::giant)
        draw_giant(result, pose.committed, yaw, seconds, pose.charge, pose.walkPhase);
    else if (kind == dd::Mob::highwayman)
        draw_highwayman(result, pose.committed, yaw, pose.charge, pose.walkPhase);
    else
        dd::draw_enemy(result, body_part, kind, p, yaw, seconds, pose.charge);
    if (pose.superior) {
        const bool large = kind == dd::Mob::giant;
        const float top = large ? 2.87F : dd::shade(kind)
            ? 1.95F + .13F * std::sin(seconds * kTau / 2.8F + pose.phase)
            : dd::model_body(kind, seconds).offset.y + .52F;
        constexpr Color ochre{.83F,.56F,.28F,1.F}, copper{.40F,.22F,.13F,1.F};
        for (float side : {-1.F,1.F}) {
            body_part(result,p,yaw,{-.08F,top-.07F,side*(large ? .46F : .23F)},
                      large ? Vec3{.28F,.27F,.27F} : Vec3{.12F,.19F,.13F},copper);
            body_part(result,p,yaw,{-.10F,top+.075F,side*(large ? .49F : .245F)},
                      large ? Vec3{.20F,.25F,.17F} : Vec3{.085F,.15F,.085F},ochre);
        }
    }
    if (pose.swarm) {
        if (const auto bolt = dd::profile(kind).bolt) {
            const auto parts = shade_swarm(pose.committed, seconds, pose.phase, bolt->color);
            result.insert(result.end(), parts.begin(), parts.end());
            if (pose.attacking) draw_aura(result, p, bolt->color, pose.aura);
        }
    }
    if (pose.frozen) {
        for (auto i = first; i < result.size(); ++i) {
            auto &color = result[i].color;
            color.r = std::lerp(color.r,.28F,.45F);
            color.g = std::lerp(color.g,.66F,.45F);
            color.b = std::lerp(color.b,.89F,.45F);
        }
    }
}

std::vector<DangerousPart> DangerousEncounters::sample(const WorldPlay &play, float renderAlpha) const {
    std::vector<DangerousPart> result;
    if (!play.ready())
        return result;
    result.reserve(actors_.size()*20U + drifters_.size()*3U + 80U);
    const auto now = play.time();
    const auto seconds = seconds_at(now, renderAlpha);
    for (std::size_t i = 0; i < actorCount_; ++i)
        if (const auto pose = visual_pose_at(play, i, renderAlpha))
            append_model(result, *pose);
    if (!pages_)
        return result;
    for (std::size_t i = 0; i < dd::reliquaries.size(); ++i) {
        const auto feet = dd::reliquaries[i].feet;
        constexpr Color wood{.36F,.22F,.145F,1.F}, trim{.53F,.37F,.195F,1.F};
        const auto opened = pages_->openedAt[i];
        const auto phase = opened ? static_cast<float>(now - *opened) / 28.F : 0.F;
        const auto slide = AnimationTrack<float>{0.F,1.F,AnimationCurve::smooth}.sample(phase);
        constexpr float front = -1.F;
        const auto lid = Vec3{0.F,.435F+slide*.25F, -front*.50F*slide};
        if (opened) {
            constexpr Color liner{.23F,.15F,.12F,1.F};
            result.push_back({feet+Vec3{0.F,.429F,0.F},{.81F,.026F,.50F},liner});
            for (const float side : {-1.F,1.F}) {
                result.push_back({feet+Vec3{side*.413F,.451F,0.F},{.055F,.075F,.595F},trim});
                result.push_back({feet+Vec3{0.F,.451F,side*.271F},{.82F,.075F,.049F},wood});
            }
        }
        result.push_back({feet+lid, {.88F,.105F,.59F}, wood});
        for (const float x : {-.31F,.31F}) {
            result.push_back({feet+lid+Vec3{x,.018F,0}, {.052F,.12F,.60F}, trim});
            result.push_back({feet+Vec3{x,.212F,front*.296F}, {.050F,.41F,.025F}, trim});
        }
        const auto gem = opened ? Color{.22F,.20F,.23F,1.F}
                                : pages_->unlocked(play,i) ? Color{.34F,.79F,.50F,1.F}
                                                          : Color{.78F,.30F,.19F,1.F};
        result.push_back({feet+Vec3{0,.286F,front*.302F}, {.12F,.12F,.043F}, trim});
        result.push_back({feet+Vec3{0,.286F,front*.329F}, {.061F,.064F,.024F}, gem});
    }
    // Raised ink and a red wax dot make each plain pickup slab read as a
    // loose page. Always use its authoritative position, not an animation
    // phase or a one-shot effect. Taking the item removes all of this art.
    for (const auto &page : pages_->looseLeaves) {
        if (!page || play.owns_world_item(*page))
            continue;
        const auto *object = play.entities().get(*page);
        if (!object)
            continue;
        const auto top = object->position + Vec3{0.F,dd::pageHalf.y+.002F,0.F};
        constexpr Color ink{.30F,.19F,.125F,1.F};
        for (int line = 0; line < 3; ++line)
            result.push_back({top+Vec3{0.F,0.F,-.060F+static_cast<float>(line)*.036F},
                              {line == 2 ? .092F : .135F, .004F,.009F}, ink});
        result.push_back({top+Vec3{.051F,.008F,.067F},{.040F,.016F,.034F},
                          {.59F,.17F,.12F,1.F}});
    }
    // The Survey Sill's ledger carries the same gold-paper motif as the reliquaries;
    // the Objective API supplies the wording without a floating tutorial.
    if (const auto *object = play.entities().get(pages_->hubLedger)) {
        const auto p = object->position;
        constexpr Color stone{.30F,.37F,.38F,1.F}, brass{.67F,.39F,.17F,1.F},
                        gold{.90F,.71F,.41F,1.F}, paper{.94F,.83F,.58F,1.F};
        result.push_back({p+Vec3{0.F,.103F,0.F},{.95F,.206F,.49F},stone});
        result.push_back({p+Vec3{0.F,.50F,0.F},{.67F,.74F,.30F},stone});
        result.push_back({p+Vec3{0.F,.94F,0.F},{.98F,.51F,.23F},stone});
        result.push_back({p+Vec3{0.F,1.205F,0.F},{1.04F,.072F,.31F},brass});
        result.push_back({p+Vec3{0.F,.978F,-.138F},{.65F,.32F,.045F},gold});
        for (const float side : {-1.F,1.F}) {
            result.push_back({p+Vec3{side*.163F,.974F,-.166F},{.276F,.242F,.037F},paper});
            for (const float y : {.932F, 1.003F})
                result.push_back({p+Vec3{side*.163F,y,-.189F},{.148F,.015F,.011F},brass});
        }
        result.push_back({p+Vec3{0.F,.974F,-.182F},{.022F,.272F,.027F},brass});
    }
    // Render true silhouettes and wingbeats over the fixed-tick group state.
    // The passive entities are never combat targets or damage sources.
    constexpr AnimationTrack<float> orbit{0.F, kTau};
    for (std::size_t i = 0; i < drifters_.size(); ++i) {
        const auto *entity = play.entities().get(drifters_[i]);
        if (!entity)
            continue;
        const auto cell = entity->position / kWorldVoxelSize;
        if (!play.terrain().resident(columnOf({static_cast<std::int64_t>(std::floor(cell.x)),
                                              static_cast<std::int64_t>(std::floor(cell.y)),
                                              static_cast<std::int64_t>(std::floor(cell.z))})))
            continue;
        const auto n = static_cast<float>(i);
        const auto phase = orbit.sample(std::fmod(seconds / (6.F+n*.16F) + n*.317F, 1.F));
        const auto wide = scatter_[i];
        const auto p = entity->position + Vec3{(1.08F+wide*.66F)*std::cos(phase),
            .31F*std::sin(phase*2.F)+wide*.73F, (.84F+wide*.44F)*std::sin(phase)};
        const auto flutter = .06F*std::sin(seconds*31.F+n);
        const Color glow = i < 6U ? Color{.49F,.87F,.73F,.85F} : Color{.87F,.62F,.79F,.84F};
        result.push_back({p,{.13F,.070F,.14F},glow,phase});
        const auto sway = Vec3{.11F*std::cos(phase),flutter,.11F*std::sin(phase)};
        result.push_back({p+sway,{.16F,.026F,.092F},glow,phase});
        result.push_back({p-sway,{.16F,.026F,.092F},glow,phase});
    }
    return result;
}

} // namespace birch_demo
