#include "game.hpp"
#include "arena.hpp"
#include "birch/content.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace bittitan {
namespace {
using enum ShotKind;
constexpr Color ice{.23F, .94F, 1.F, 1.F};
constexpr Color gold{1.F, .67F, .14F, 1.F};
constexpr Color violet{.78F, .36F, 1.F, 1.F};
constexpr Color ember{1.F, .28F, .07F, 1.F};
constexpr Color acid{.55F, 1.F, .16F, 1.F};
constexpr float reach = 140.F;
constexpr std::array<Frame, 5> frames{{
    {"Wisp",
     215.F,
     6.4F,
     1.42F,
     6.65F,
     1.62F,
     24,
     76,
     {{{"Pin carbine", ray, ice, 6, 9.F, 0.F},
       {"Fork arc", chain, ice, 240, 38.F, 13.F},
       {"Glass fan", scatter, violet, 200, 15.F, .058F},
       {"Leech lance", siphon, acid, 375, 42.F, 0.F}}}},
    {"Rivet",
     305.F,
     4.95F,
     1.65F,
     7.55F,
     1.36F,
     15,
     90,
     {{{"Rivet driver", ray, gold, 12, 20.F, 0.F},
       {"Fuse rocket", rocket, ember, 235, 67.F, 6.5F},
       {"Arc snare", snare, ice, 310, 27.F, 7.F},
       {"Repulsor", repulse, violet, 270, 46.F, 12.F}}}},
    {"Bastion",
     435.F,
     3.95F,
     1.88F,
     8.45F,
     1.12F,
     6,
     114,
     {{{"Slag cannon", shell, ember, 36, 43.F, 3.5F},
       {"Splinter bank", scatter, gold, 230, 23.F, .072F},
       {"Cinder torpedo", bomb, ember, 340, 96.F, 10.F},
       {"Fault hammer", nova, gold, 330, 89.F, 9.F}}}},
    {"Kestrel",
     245.F,
     15.F,
     2.25F,
     2.45F,
     1.F,
     32,
     86,
     {{{"Sunbolt", ray, gold, 7, 14.F, 0.F},
       {"Flare pod", rocket, ember, 208, 68.F, 6.3F},
       {"Prism fan", scatter, ice, 190, 15.F, .055F},
       {"Flash coil", snare, violet, 250, 33.F, 7.F}}}},
    {"Pilot",
     90.F,
     6.85F,
     .36F,
     1.72F,
     2.0F,
     28,
     86,
     {{{"AR", ray, gold, 6, 11.F, 0.F},
       {"Rocket Launcher", rocket, ember, 42, 108.F, 7.8F},
       {},
       {}}}},
}};
struct UnitSpec {
    float health, radius, height, speed, range;
    int charge, recovery, rounds;
};
constexpr std::array<UnitSpec, 3> units{{{30, .40F, 1.79F, 4.7F, 29, 27, 80, 3},
                                         {128, 1.48F, 6.85F, 3.35F, 36, 54, 109, 3},
                                         {192, 1.85F, 8.12F, 2.7F, 40, 72, 128, 1}}};
Vec3 look(float yaw, float pitch = 0.F) {
    const float flat = std::cos(pitch);
    return {std::sin(yaw) * flat, std::sin(pitch), -std::cos(yaw) * flat};
}
Vec3 horizontal(Vec3 vector) {
    return {vector.x, 0.F, vector.z};
}
// Birch's view basis uses cross(worldUp, forward) for screen-right.
Vec3 screen_right(float yaw) {
    return {-std::cos(yaw), 0.F, -std::sin(yaw)};
}
Vec3 raised(Vec3 point, float height) {
    return point + Vec3{0.F, height, 0.F};
}
Vec3 center(const Defender &m) {
    return raised(m.feet, .53F * m.height);
}
birch::Aabb body(Vec3 feet, float radius, float height, float padding) {
    return {{feet.x - radius - padding, feet.y - padding, feet.z - radius - padding},
            {feet.x + radius + padding, feet.y + height + padding, feet.z + radius + padding}};
}
int decay(int ticks) {
    return std::max(0, ticks - 1);
}
} // namespace

const Frame &frame(Chassis chassis) {
    return frames.at(static_cast<size_t>(chassis));
}

const PilotGun &pilot_gun(int slot) {
    static constexpr std::array<PilotGun, pilotSlots> rack{
        {{{"AR", ray, gold, 7, 14, 0}, 28, 78, 17, 1.F},
         {{"SMG", ray, ice, 4, 8, 0}, 38, 57, 11, 1.12F},
         {{"Sniper", ray, violet, 58, 102, 0}, 4, 122, 34, .82F},
         {{"LMG", ray, ember, 8, 19, 0}, 72, 151, 38, .74F},
         {{"DMR", ray, acid, 21, 39, 0}, 12, 84, 22, .94F},
         {{"Rocket Launcher", rocket, ember, 42, 108, 7.8F}, 1, 103, 28, .84F}}};
    return rack.at(slot);
}

Game::Game(Arena &arena, Chassis chassis) : arena_(arena) {
    restart(chassis);
}

void Game::restart(Chassis chassis) {
    if (gauntlet_)
        chassis = Chassis::pilot;
    const Vec3 spawn = gauntlet_ ? course::spawn : Arena::player_spawn();
    const Frame &spec = frame(chassis);
    birch::MotorConfig motor;
    motor.radius = spec.radius;
    motor.standing_height = spec.height;
    motor.max_speed = spec.speed;
    motor.jump_height = spec.jump;
    motor.ground_acceleration = chassis == Chassis::pilot ? 38.F : spec.speed * 1.25F;
    motor.air_acceleration = 19.F;
    motor.braking = chassis == Chassis::pilot ? 36.F : spec.speed * 1.75F;
    motor.gravity = 29.F;
    motor.step_height = .45F;
    arena_.reset_gates();
    motor_.reset();
    if (chassis != Chassis::aircraft) {
        const auto slide = chassis == Chassis::pilot
            ? std::optional{birch::SlideConfig{.height = 1.02F, .entry_speed = .68F,
                                              .drag = 8.5F, .duration = .71F}}
            : std::nullopt;
        motor_ = std::make_unique<birch::CharacterMotor>(arena_.physics(), motor, spawn, slide);
    }
    entities_ = birch::EntityRegistry(96);
    player_ = Player{};
    player_.chassis = chassis;
    player_.feet = motor_ ? motor_->position() : spawn;
    player_.flight.position = player_.feet + Vec3{0, 1.1F, 0};
    player_.firstPerson = chassis == Chassis::pilot;
    player_.pitch = chassis == Chassis::pilot ? .018F : -.115F;
    for (int i = 0; i < pilotSlots; ++i)
        player_.clips[i] = pilot_gun(i).magazine;
    player_.gait.advance(player_.feet, 0, spec.height, {}, chassis == Chassis::heavy);
    player_.armor = spec.armor;
    player_.ammo = spec.magazine;
    pilot_ = entities_.spawn({player_.feet});
    entities_.attachAttribute(pilot_, birch::Attribute::health, {0.F, spec.armor, spec.armor});
    defenders_.clear();
    coopPilots_.clear();
    projectiles_.clear();
    tracers_.clear();
    bursts_.clear();
    facts_.clear();
    sounds_ = {};
    phase_ = Phase::active;
    sector_ = kills_ = tick_ = 0;
    const auto previousBest = score_.best;
    score_ = {};
    score_.best = previousBest;
    if (gauntlet_) {
        for (size_t i = 0; i < plates_.size(); ++i)
            plates_[i] = entities_.spawn({course::plates[i]});
    } else
        deploy_defenders();
}

int Game::magazine() const {
    return player_.chassis == Chassis::pilot ? pilot_gun(player_.selected).magazine
                                             : frame(player_.chassis).magazine;
}
int Game::reload_duration() const {
    return player_.chassis == Chassis::pilot ? pilot_gun(player_.selected).reload
                                             : frame(player_.chassis).reloadTicks;
}
void Game::deploy_defenders() {
    constexpr Unit R = Unit::rifleman, L = Unit::lancer, B = Unit::bulwark;
    constexpr std::array<std::array<Unit, 4>, 3> forces{{{R, R, L, R}, {R, L, R, B}, {L, R, B, R}}};
    const auto positions = Arena::positions(sector_);
    for (int i = 0; i < 4; ++i) {
        Defender d;
        d.unit = forces[sector_][i];
        const auto &spec = units[static_cast<size_t>(d.unit)];
        d.feet = positions[i];
        d.id = entities_.spawn({d.feet});
        d.health = d.maxHealth = spec.health;
        d.radius = spec.radius;
        d.height = spec.height;
        entities_.attachAttribute(d.id, birch::Attribute::health, {0.F, d.health, d.health});
        d.destination = d.feet;
        d.stateTicks = 20 + 11 * i;
        d.yaw = 3.14F;
        d.gait.advance(d.feet, d.yaw, d.height, {}, d.unit == Unit::bulwark);
        defenders_.push_back(d);
    }
    sounds_.advance = true;
}
birch::CameraView Game::camera() const {
    const auto &spec = frame(player_.chassis);
    const Vec3 forward = look(player_.yaw + player_.aimDrift, player_.pitch + player_.aimKick);
    const Vec3 right = screen_right(player_.yaw);
    if (player_.chassis == Chassis::aircraft) {
        const Vec3 pivot = player_.flight.position + Vec3{0, .85F, 0};
        auto eye = player_.firstPerson
                       ? pivot
                       : arena_.physics().camera_sweep(
                             pivot, pivot - forward * 12.F + Vec3{0, 3.8F, 0}, .32F);
        return {eye, eye + forward, viewFov - 1.F, drawDistance};
    }
    const Vec3 pivot = raised(player_.feet, spec.height * .84F - player_.traversal.stance * .64F);
    // Cap the shoulder mount height so the tall chassis stays in frame on the
    // loading apron, where the shutter shortens the follow distance.
    const auto shoulder = raised(player_.feet, spec.height * .75F + .65F);
    const Vec3 desired = shoulder - forward * (spec.height * 1.93F) + right * (spec.radius * 1.85F);
    const Vec3 eye =
        player_.firstPerson ? pivot : arena_.physics().camera_sweep(pivot, desired, .32F);
    constexpr std::array<float, pilotSlots> aimedFov{61, 68, 30, 62, 45, 66};
    const float fov = player_.chassis == Chassis::pilot
                          ? std::lerp(73.F, aimedFov[player_.selected], player_.focus.phase())
                      : player_.firstPerson ? 73.F
                                            : 67.F;
    return {eye, eye + forward, std::clamp(fov + viewFov - 73.F, 16.F, 105.F), drawDistance};
}

Vec3 Game::muzzle() const {
    const Frame &spec = frame(player_.chassis);
    const Vec3 right = screen_right(player_.yaw);
    if (player_.chassis == Chassis::pilot) {
        const Vec3 eye = camera().eye;
        return arena_.physics().camera_sweep(
            eye,
            eye + right * .27F +
                look(player_.yaw + player_.aimDrift, player_.pitch + player_.aimKick) * .59F +
                Vec3{0, -.18F, 0},
            .06F);
    }
    if (player_.chassis == Chassis::aircraft) {
        const auto axes = birch::flight_frame(player_.flight);
        const auto center = player_.flight.position;
        return arena_.physics().camera_sweep(center, center + axes.forward * 3.9F + axes.up * .08F,
                                             .12F);
    }
    const bool casemate = player_.chassis == Chassis::heavy;
    const Vec3 pivot = raised(player_.feet, spec.height * (casemate ? .895F : .67F));
    // Retract the physical barrel at a wall so even a shoulder camera that
    // can see around a corner cannot launch a shot across that wall.
    const float lateral = casemate ? spec.height * .5F / 3.33F : spec.radius * .92F;
    const float barrel = casemate ? spec.height * 1.5F / 3.33F : 1.68F;
    const Vec3 desired =
        pivot + right * lateral +
        look(player_.yaw + player_.aimDrift, player_.pitch + player_.aimKick) * barrel;
    return arena_.physics().camera_sweep(pivot, desired, .15F);
}

birch::PointHit Game::trace(Vec3 from, Vec3 to, bool targetPlayer, float radius) const {
    const Vec3 travel = to - from;
    const auto solid = radius > 0.F ? arena_.physics().sweep_sphere(from, to, radius)
                                    : arena_.physics().raycast(from, travel);
    birch::RayQuery terrain;
    if (solid)
        terrain.hit =
            birch::RayHit{{}, solid->position, solid->normal, length(travel) * solid->fraction};
    std::array<birch::HitBox, 24> boxes{};
    size_t count = 0;
    if (targetPlayer) {
        const auto &spec = frame(player_.chassis);
        boxes[count++] = {pilot_, 0, body(player_.feet, spec.radius, body_height(), radius)};
    } else {
        if (gauntlet_)
            for (size_t i = 0; i < plates_.size(); ++i)
                if (!score_.down[i] && (i == course::count || score_.started >= 0))
                    boxes.at(count++) = {plates_[i], 0,
                                         body(course::plates[i], .43F, 1.76F, radius)};
        for (const Defender &unit : defenders_)
            if (unit.health > 0.F)
                boxes.at(count++) = {unit.id, 0, body(unit.feet, unit.radius, unit.height, radius)};
    }
    return birch::cast_point(from, to, birch::HitTime::snapshot, terrain, {boxes.data(), count});
}

void Game::damage(Defender &unit, float amount) {
    if (unit.shield)
        amount *= .35F;
    if (!entities_.applyHit(pilot_, unit.id, birch::Attribute::health, -amount))
        return;
    unit.health = *entities_.attribute(unit.id, birch::Attribute::health);
    player_.hitFlash = 9;
    unit.hitFlash = 7;
    sounds_.hit = true;
}

void Game::hurt(birch::EntityHandle source, float amount) {
    if (!entities_.applyHit(source, pilot_, birch::Attribute::health, -amount))
        return;
    player_.armor = *entities_.attribute(pilot_, birch::Attribute::health);
    player_.damageFlash = 12;
    sounds_.hurt = true;
}

void Game::burst(Vec3 point, Color color, float radius) {
    constexpr int duration = 22;
    if (bursts_.size() == 32)
        bursts_.erase(bursts_.begin());
    bursts_.push_back({point, color, radius, duration, duration});
}

void Game::strike_plate(size_t i) {
    if (score_.down[i] || (i < course::count && score_.started < 0))
        return;
    score_.down[i] = true;
    if (i < course::count)
        ++score_.hits;
    player_.hitFlash = 9;
    sounds_.hit = true;
    burst(course::plates[i] + Vec3{0, 1.2F, 0}, gold, .55F);
}
void Game::time_course(Vec3 previous) {
    auto feet = player_.feet;
    if (feet.y < -9.F) {
        phase_ = Phase::defeat;
        return;
    }
    if (score_.started < 0) {
        if (previous.z > 3.F && feet.z <= 3.F && std::abs(feet.x - course::origin) < 5.5F) {
            score_.started = tick_;
            sounds_.advance = true;
        }
        return;
    }
    score_.raw = tick_ - score_.started;
    if (score_.gate < static_cast<int>(course::splits.size())) {
        const auto gate = course::splits[score_.gate];
        if (previous.z > gate.z && feet.z <= gate.z && feet.y >= gate.minY &&
            std::abs(feet.x - course::origin - gate.x) <= gate.halfWidth)
            ++score_.gate;
    }
    const auto finish = course::finish;
    if (score_.gate == static_cast<int>(course::splits.size()) && previous.z > finish.z &&
        feet.z <= finish.z && std::abs(feet.x - course::origin - finish.x) <= finish.halfWidth &&
        feet.y >= finish.minY) {
        phase_ = Phase::victory;
        sounds_.advance = true;
        auto time = score_.adjusted();
        if (!score_.best || time < score_.best)
            score_.best = time;
    }
}
void Game::splash(Vec3 point, const Weapon &weapon) {
    burst(point, weapon.color, std::max(1.1F, weapon.radius * .49F));
    sounds_.blast = true;
    if (gauntlet_)
        for (size_t i = 0; i < plates_.size(); ++i) {
            auto delta = course::plates[i] + Vec3{0, 1, 0} - point;
            if (length(delta) <= weapon.radius && !arena_.physics().raycast(point, delta))
                strike_plate(i);
        }
    for (Defender &m : defenders_) {
        if (m.health <= 0.F)
            continue;
        const Vec3 delta = center(m) - point;
        const float distance = std::max(0.F, length(delta) - m.radius);
        if (distance > weapon.radius || arena_.physics().raycast(point, delta))
            continue;
        damage(m, weapon.damage * (1.F - .45F * distance / weapon.radius));
        if (weapon.kind == snare)
            m.stunTicks = 140;
        if (weapon.kind == repulse)
            m.knockback = normalized(horizontal(delta)) * 23.F;
    }
}

void Game::reload() {
    if (player_.reloadTicks == 0 && player_.ammo < magazine()) {
        player_.reloadTicks = reload_duration();
        sounds_.reload = true;
    }
}

void Game::fire(unsigned slot) {
    if (player_.cooldown[slot] > 0 || (slot == 0 && (player_.reloadTicks || player_.ammo == 0)))
        return;
    const Weapon &weapon = player_.chassis == Chassis::pilot ? pilot_gun(player_.selected).shot
                                                             : frame(player_.chassis).weapons[slot];
    player_.cooldown[slot] = weapon.cooldownTicks;
    if (slot == 0) {
        --player_.ammo;
        sounds_.primary = true;
    } else
        sounds_.ability = true;
    const Vec3 start = muzzle();
    if (weapon.kind == nova || weapon.kind == repulse) {
        splash(raised(player_.feet, 1.5F), weapon);
        return;
    }
    const auto view = camera();
    const Vec3 crosshair =
        trace(view.eye, view.eye + normalized(view.target - view.eye) * reach).point;
    const Vec3 axis = normalized(crosshair - start);
    if (weapon.kind == rocket || weapon.kind == bomb) {
        const bool heavy = weapon.kind == bomb;
        const auto id = entities_.spawn({start});
        projectiles_.push_back({id, heavy ? ProjectileKind::bomb : ProjectileKind::rocket, start,
                                axis * (heavy ? 26.F : 41.F), weapon.color, weapon.damage,
                                weapon.radius, heavy ? .72F : .44F, 240});
        return;
    }
    const Vec3 side = normalized(cross(axis, {0, 1, 0}));
    const Vec3 up = cross(side, axis);
    const int count = weapon.kind == scatter ? 7 : 1;
    for (int i = 0; i < count; ++i) {
        const float angle = static_cast<float>(i - 1) * std::numbers::pi_v<float> / 3.F;
        const Vec3 spread =
            i ? (std::cos(angle) * side + std::sin(angle) * up) * weapon.radius : Vec3{};
        const Vec3 direction = normalized(axis + spread);
        const auto hit = trace(start, start + direction * reach);
        constexpr std::array<float, 6> widths{.040F, .029F, .102F, .058F, .064F, .046F};
        constexpr std::array<int, 6> persistence{4, 3, 10, 5, 6, 6};
        const bool onFoot = player_.chassis == Chassis::pilot;
        tracers_.push_back({start, hit.point, weapon.color,
                            onFoot ? persistence[player_.selected] : (slot ? 8 : 5),
                            onFoot ? widths[player_.selected] : .046F});
        if (hit.status == birch::HitStatus::clear)
            continue;
        const Vec3 impact = hit.point - direction * .09F;
        if (weapon.kind == shell || weapon.kind == snare) {
            splash(impact, weapon);
            continue;
        }
        if (!hit.entity) {
            if (i == 0)
                burst(impact, weapon.color, .39F);
            continue;
        }
        if (gauntlet_) {
            const auto plate = std::ranges::find(plates_, *hit.entity);
            if (plate != plates_.end())
                strike_plate(static_cast<size_t>(plate - plates_.begin()));
            continue;
        }
        auto target = std::ranges::find(defenders_, *hit.entity, &Defender::id);
        if (target == defenders_.end())
            continue;
        damage(*target, weapon.damage);
        if (weapon.kind == siphon) {
            entities_.changeAttribute(pilot_, birch::Attribute::health, 24.F);
            player_.armor = *entities_.attribute(pilot_, birch::Attribute::health);
            tracers_.push_back({center(*target), raised(player_.feet, 1.7F), acid, 14});
        }
        if (weapon.kind == chain) {
            const Vec3 first = center(*target);
            for (Defender &m : defenders_) {
                const Vec3 delta = center(m) - first;
                if (m.id == target->id || m.health <= 0 ||
                    lengthSquared(delta) > weapon.radius * weapon.radius ||
                    arena_.physics().raycast(first, delta))
                    continue;
                damage(m, weapon.damage * .8F);
                tracers_.push_back({first, center(m), ice, 14});
            }
        }
    }
}

Vec3 Game::choose_position(const Defender &d, bool hide) const {
    const Vec3 target = raised(player_.feet, body_height() * .59F);
    Vec3 best = d.feet;
    float score = -1.e6F;
    const auto consider = [&](Vec3 pos) {
        const Vec3 eye = raised(pos, d.height * .76F), delta = target - eye;
        const bool visible = !arena_.physics().raycast(eye, delta);
        // Prefer an offset firing position, then retreat behind a real blocker
        // while the launcher cycles. Candidate paces belong to this set piece.
        const float distance = length(horizontal(pos - d.feet));
        const float range = length(horizontal(target - pos));
        float value = (visible != hide ? 90.F : 0.F) - .68F * distance -
                      .65F * std::abs(range - (d.unit == Unit::rifleman ? 15.F : 24.F));
        if (distance < 3.F)
            value -= 24.F;
        for (const auto &peer : defenders_)
            if (peer.id != d.id && lengthSquared(horizontal(pos - peer.destination)) < 10.F)
                value -= 18.F;
        if (value > score) {
            score = value;
            best = pos;
        }
    };
    for (auto pos : Arena::positions(sector_))
        consider(pos);
    return best;
}
void Game::enemy_shot(Defender &d) {
    const Vec3 chest = raised(d.feet, d.height * .74F);
    const Vec3 axis = normalized(d.lockedAim - chest);
    const auto &spec = units[static_cast<size_t>(d.unit)];
    // Both target and physical weapon port must be visible on the release tick.
    const Vec3 port = chest + axis * (d.radius + .18F);
    if (arena_.physics().raycast(chest, port - chest) ||
        arena_.physics().raycast(port, d.lockedAim - port))
        return;
    const auto id = entities_.spawn({port});
    const bool shell = d.unit == Unit::bulwark;
    const float speed = shell ? 18.F : (d.unit == Unit::lancer ? 25.F : 42.F);
    projectiles_.push_back({id, shell ? ProjectileKind::hostileShell : ProjectileKind::pulse, port,
                            axis * speed, shell ? ember : (d.unit == Unit::lancer ? violet : gold),
                            shell ? 24.F : (d.unit == Unit::lancer ? 6.F : 2.6F),
                            shell ? 4.7F : 0.F,
                            shell ? .58F : (d.unit == Unit::lancer ? .28F : .14F),
                            static_cast<int>((spec.range + 23.F) / speed * 60.F)});
    projectiles_.back().source = d.id;
    sounds_.incoming = true;
    sounds_.hostilePort = port;
}
void Game::update_defenders() {
    const Vec3 target = raised(player_.feet, body_height() * .59F);
    for (auto &d : defenders_) {
        if (d.health <= 0)
            continue;
        d.hitFlash = decay(d.hitFlash);
        d.guard.retarget(d.shield);
        d.guard.advance(stepSeconds);
        d.brace.retarget(d.tactic == Tactic::windup || d.shield);
        d.brace.advance(stepSeconds);
        d.recoil.retarget(d.tactic == Tactic::volley && d.stateTicks <= 3);
        d.recoil.advance(stepSeconds);
        if (d.stunTicks) {
            --d.stunTicks;
            d.velocity = {};
            continue;
        }
        const auto &spec = units[static_cast<size_t>(d.unit)];
        const Vec3 origin = raised(d.feet, d.height * .74F), delta = target - origin;
        const bool visible = lengthSquared(delta) < spec.range * spec.range &&
                             !arena_.physics().raycast(origin, delta);
        const auto begin_move = [&](bool hide) {
            d.destination = choose_position(d, hide);
            d.nextPath = 0;
            ++d.maneuvers;
        };
        --d.stateTicks;
        if (d.tactic == Tactic::maneuver) {
            if (visible && d.stateTicks <= 0) {
                d.tactic = Tactic::windup;
                d.stateTicks = spec.charge;
                d.lockedAim = target;
            } else if (lengthSquared(horizontal(d.destination - d.feet)) < 1.F ||
                       d.stateTicks < -110) {
                begin_move(false);
                d.stateTicks = 24;
            }
        } else if (d.tactic == Tactic::windup) {
            if (!visible) {
                d.tactic = Tactic::maneuver;
                begin_move(false);
                d.stateTicks = 20;
            } else if (d.stateTicks <= 0) {
                d.tactic = Tactic::volley;
                d.salvo = spec.rounds;
                d.stateTicks = 0;
            } else if (d.stateTicks > spec.charge / 3)
                d.lockedAim = target;
        } else if (d.tactic == Tactic::volley && d.stateTicks <= 0) {
            if (visible)
                enemy_shot(d);
            if (--d.salvo == 0 || !visible) {
                d.tactic = Tactic::recover;
                d.stateTicks = spec.recovery;
                d.shield = d.unit == Unit::bulwark;
                begin_move(true);
            } else
                d.stateTicks = d.unit == Unit::lancer ? 12 : 7;
        } else if (d.tactic == Tactic::recover && d.stateTicks <= 0) {
            d.shield = false;
            d.tactic = Tactic::maneuver;
            begin_move(false);
            d.stateTicks = 28;
        }
        const Vec3 old = d.feet;
        Vec3 travel = d.knockback * stepSeconds;
        d.knockback *= .9F;
        if (d.tactic == Tactic::maneuver || d.tactic == Tactic::recover) {
            if (--d.nextPath <= 0 || lengthSquared(horizontal(d.feet - d.waypoint)) < .16F) {
                d.waypoint = arena_.next_waypoint(d.feet, d.destination);
                d.nextPath = 24;
            }
            const auto leg = horizontal(d.waypoint - d.feet);
            float pace = spec.speed;
            // The Lancer spends the first beat of recovery on a short powered
            // sidestep to its chosen firing or cover position.
            if (d.unit == Unit::lancer && d.tactic == Tactic::recover &&
                d.stateTicks > spec.recovery - 24)
                pace *= 1.8F;
            travel += normalized(leg) * std::min(length(leg), pace * stepSeconds);
        }
        const Vec3 mid = raised(d.feet, d.radius + .15F);
        if (lengthSquared(travel) > .000001F &&
            !arena_.physics().sweep_sphere(mid, mid + travel, d.radius)) {
            d.feet += travel;
            entities_.setPosition(d.id, d.feet);
        }
        d.velocity = (d.feet - old) / stepSeconds;
        d.stride += length(d.feet - old);
        const auto facing = visible ? delta : (lengthSquared(travel) > .000001F ? travel : delta);
        d.yaw += std::clamp(std::remainder(std::atan2(facing.x, -facing.z) - d.yaw, 6.2831853F),
                            -.052F, .052F);
        if (d.unit != Unit::rifleman)
            d.gait.advance(d.feet, d.yaw, d.height, d.velocity, d.unit == Unit::bulwark);
    }
}
void Game::update_projectiles() {
    for (Projectile &p : projectiles_) {
        const Vec3 end = p.position + p.velocity * stepSeconds;
        const bool hostile =
            p.kind == ProjectileKind::pulse || p.kind == ProjectileKind::hostileShell;
        const auto hit = trace(p.position, end, hostile, p.size * .5F);
        --p.life;
        if (hit.status == birch::HitStatus::clear && p.life > 0) {
            p.position = end;
            entities_.setPosition(p.id, end);
            continue;
        }
        const Vec3 point = hit.point - normalized(p.velocity) * .025F;
        if (hostile) {
            if (hit.entity == pilot_)
                hurt(p.id, p.damage);
            else if (p.kind == ProjectileKind::hostileShell) {
                const Vec3 diff =
                    raised(player_.feet, frame(player_.chassis).height * .48F) - point;
                if (length(diff) < p.radius && !arena_.physics().raycast(point, diff))
                    hurt(p.id, p.damage * .55F);
            }
            if (p.life > 0) {
                burst(point, p.color, p.kind == ProjectileKind::hostileShell ? 2.8F : .29F);
                if (p.kind == ProjectileKind::hostileShell)
                    sounds_.blast = true;
            }
        } else {
            splash(point, {"", shell, p.color, 0, p.damage, p.radius});
        }
        p.life = 0;
        entities_.destroy(p.id);
    }
    std::erase_if(projectiles_, [](const Projectile &p) { return p.life == 0; });
}

void Game::fly(const Input &input) {
    // The stock motion proposal drives pitch, bank, heading and takeoff roll.
    // Kestrel's arcade governor holds cruise speed and a selected flight level.
    static constexpr birch::FlightTuning tuning{
        4,    22,   9,   22,    .45F,  .36F, .90F, 4,    3,  0,    .45F, .14F, .9F,  2,     2,
        .65F, 1.4F, .8F, .014F, .004F, .04F, 6,    1.4F, 12, 1.8F, 5,    6,    .12F, 1.35F, .82F};
    auto &state = player_.flight;
    float speed = std::hypot(state.velocity.x, state.velocity.z);
    if (state.grounded && input.lift < -.5F) {
        player_.airborne = false;
        return;
    }
    if (!state.grounded || input.forward > .1F || input.jump)
        player_.airborne = true;
    if (state.grounded && !player_.airborne)
        return;
    const float lower =
        sector_ == 2 ? -145.F
                     : (arena_.gate_height(sector_) >= 10.F ? Arena::checkpoints[sector_ + 1] + 3.F
                                                            : Arena::checkpoints[sector_] + 3.F);
    const auto nose = birch::flight_frame(state).forward;
    const Vec3 probe = state.position + nose * 12.F;
    float bank = -input.right;
    if (!state.grounded && (probe.z < lower + 3.F || probe.z > 44.F || std::abs(probe.x) > 47.F)) {
        const Vec3 home{0, 0, (lower + 39.F) * .5F};
        const Vec3 dir = home - state.position;
        const float angle = std::remainder(std::atan2(dir.x, -dir.z) - state.heading, 6.2831853F);
        bank = angle >= 0 ? 1.F : -1.F;
    }
    float pitch = state.grounded ? .9F : input.lift * .65F;
    auto next =
        birch::step_flight_motion(state,
                                  {.power = std::clamp(.74F + input.forward * .24F, .35F, 1.F),
                                   .pitch = pitch,
                                   .roll = bank,
                                   .yaw = bank},
                                  tuning, stepSeconds);
    if (!next.grounded) {
        const float wanted = 15.F + input.forward * 5.F;
        speed = std::lerp(std::max(speed, 8.F), wanted, .025F);
        const auto frame = birch::flight_frame(next);
        auto flat = normalized(horizontal(frame.forward));
        const bool landing = input.lift < -.5F;
        player_.cruiseHeight =
            std::clamp(player_.cruiseHeight + input.lift * 7.F * stepSeconds, 1.15F, 27.F);
        const float vertical =
            landing ? -4.F
                    : std::clamp((player_.cruiseHeight - state.position.y) * 1.10F, -4.4F, 7.F);
        next.velocity = flat * speed + Vec3{0, std::lerp(state.velocity.y, vertical, .075F), 0};
        next.position = state.position + next.velocity * stepSeconds;
        if (landing && next.position.y <= 1.20F && Arena::on_deck(next.position, 4.F)) {
            next.position.y = 1.22F;
            next.grounded = true;
            next.velocity = {};
            next.bank = next.pitch = 0;
            player_.airborne = false;
            player_.cruiseHeight = 10.F;
        }
        if (!next.grounded && next.position.y < 1.20F) {
            next.position.y = 1.20F;
            next.velocity.y = 0;
        }
    } else {
        next.position.y = 1.22F;
        next.velocity.y = 0;
    }
    // Sweep the fuselage and both wingtips through static and moving geometry.
    const auto fa = birch::flight_frame(state), fb = birch::flight_frame(next);
    bool blocked =
        next.position.z < lower || next.position.z > 49.F || std::abs(next.position.x) > 53.F;
    for (auto offset :
         {Vec3{0, 0, 2.6F}, Vec3{4.5F, 0, 0}, Vec3{-4.5F, 0, 0}, Vec3{0, .2F, -3.F}, Vec3{}}) {
        const auto a = state.position + fa.transform(offset),
                   b = next.position + fb.transform(offset);
        if (lengthSquared(b - a) > .0000001F && arena_.physics().sweep_sphere(a, b, .45F))
            blocked = true;
    }
    if (blocked) {
        next.position = state.position;
        if (!state.grounded) {
            // Deflect into a clear heading; the flight can recover from an obstructed approach.
            next.heading = state.heading + (bank >= 0 ? 1.F : -1.F) * .075F;
            next.velocity = birch::flight_frame(next).forward * std::max(8.F, speed * .92F);
        } else {
            next.velocity = {};
            player_.airborne = false;
        }
    }
    player_.yaw += std::remainder(next.heading - state.heading, 6.2831853F);
    state = next;
    player_.velocity = state.velocity;
    player_.feet = state.position - Vec3{0, 1.1F, 0};
    player_.thrust.retarget(!state.grounded || player_.airborne);
    player_.thrust.advance(stepSeconds);
    entities_.setPosition(pilot_, player_.feet);
}
float Game::body_height() const {
    return motor_ ? motor_->height() : frame(player_.chassis).height;
}
void Game::move_pilot(const Input &in, Vec3 direction, birch::MotorMovementGuard limits) {
    auto &motion = player_.traversal;
    const auto velocity = motor_->velocity();
    const auto flat = horizontal(velocity);
    float speed = length(flat);
    const float base = frame(Chassis::pilot).speed;
    bool grounded = motor_->grounded(), jump = in.jump;
    birch::MotorMedium medium;
    bool sprint = in.sprint;
    if (sprint)
        medium.speed_scale = 1.565F;
    if (grounded) {
        motion.wallSpent = false;
        motion.carryTicks = 0;
        motion.chargedNormal = {};
        motion.airJumpUsed = false;
        motion.wallTicks = 0;
        motion.wallSide = 0;
    }
    if (!motor_->sliding())
        direction *= std::min(1.F, pilot_gun(player_.selected).handling);
    medium.slide_allowed = player_.firstPerson;
    const bool mayRun = !grounded && !motion.low && in.forward > .30F && speed > 4.1F;
    int side = 0;
    Vec3 normal{};
    float plane{};
    if (mayRun) {
        const auto right = screen_right(player_.yaw);
        const Vec3 chest = player_.feet + Vec3{0, 1.F, 0};
        for (int sign : {-1, 1}) {
            const auto lateral = right * static_cast<float>(sign) * .79F;
            const auto hit = arena_.physics().raycast(chest, lateral);
            if (!hit || std::abs(hit->normal.y) > .12F ||
                dot(hit->normal, normalized(lateral)) > -.62F)
                continue;
            // Long, vertical contact is required. A bollard edge cannot sustain a run.
            const auto next = arena_.physics().raycast(
                chest + normalized(flat) * .64F + Vec3{0, .17F, 0}, lateral);
            if (!next || dot(next->normal, hit->normal) < .96F)
                continue;
            const float contactPlane = dot(hit->normal, hit->position);
            if (motion.wallSpent && dot(motion.wallNormal, hit->normal) > .55F &&
                (!gauntlet_ || std::abs(motion.wallPlane - contactPlane) < .45F))
                continue;
            side = sign;
            normal = hit->normal;
            plane = contactPlane;
            break;
        }
    }
    constexpr int carryWindow = 15;
    auto detach = [&](Vec3 surface, bool push) {
        motion.exitTangent = normalized(flat - surface * dot(flat, surface));
        const float outward = push ? 6.45F : 2.75F;
        Vec3 impulse = surface * std::max(0.F, outward - dot(flat, surface));
        if (push)
            impulse.y = 7.25F - velocity.y;
        motor_->add_impulse(impulse);
        motion.carryTicks = carryWindow;
        if (push)
            jump = false;
    };
    if (motion.wallSide && (!side || side != motion.wallSide || motion.wallTicks >= 75)) {
        if (gauntlet_)
            detach(motion.wallNormal, jump);
        motion.wallSide = 0;
        motion.wallSpent = true;
        side = 0;
    }
    if (side) {
        if (!motion.wallSide) {
            motion.wallSpent = false;
            motion.carryTicks = 0;
            motion.wallSpeed = std::clamp(speed, 5.4F, 11.F);
            motion.wallTicks = 0;
        }
        motion.wallSide = side;
        motion.wallNormal = normal;
        motion.wallPlane = plane;
        ++motion.wallTicks;
        auto tangent = normalized(flat - normal * dot(flat, normal));
        if (dot(tangent, look(player_.yaw)) < .28F) {
            if (gauntlet_)
                detach(normal, jump);
            motion.wallSpent = true;
            motion.wallSide = 0;
        } else if (jump) {
            if (gauntlet_)
                detach(normal, true);
            else {
                motor_->add_impulse(normal * 5.3F + Vec3{0, 7.1F - velocity.y, 0});
                direction = normalized(tangent * motion.wallSpeed + normal * 5.3F);
                medium.speed_scale = motion.wallSpeed / base;
            }
            motion.wallSide = 0;
            motion.wallSpent = true;
            jump = false;
        } else {
            direction = normalized(tangent - normal * .08F);
            motion.wallSpeed = std::max(5.0F, motion.wallSpeed - .016F);
            medium.speed_scale = motion.wallSpeed / base;
            sprint = false;
            const float descend = -.28F - static_cast<float>(motion.wallTicks) * .016F;
            motor_->add_impulse({0, (descend - velocity.y) * .14F + 29.F * stepSeconds, 0});
        }
    }
    // Three consecutive attached ticks constitute a landing. Keep the plane
    // through probe dropouts; only a different confirmed wall or floor rearms it.
    if (gauntlet_ && motion.wallSide && motion.wallTicks == 3 &&
        (dot(motion.chargedNormal, normal) < .96F ||
         std::abs(motion.chargedPlane - plane) > .45F)) {
        motion.airJumpUsed = false;
        motion.chargedNormal = normal;
        motion.chargedPlane = plane;
    }
    if (gauntlet_ && motion.carryTicks) {
        // Keep along-wall speed while strafe takes over. Reverse input is immediate;
        // neutral input leaves free flight to the motor rather than braking to zero.
        if (lengthSquared(direction) > .0001F) {
            const Vec3 current = horizontal(motor_->velocity());
            Vec3 wish = direction * (medium.speed_scale * base);
            const float weight = static_cast<float>(motion.carryTicks) / carryWindow;
            for (Vec3 axis : {motion.exitTangent, motion.wallNormal}) {
                const float demand = dot(wish, axis);
                if (demand >= -1.F)
                    wish += axis * (weight * std::max(0.F, dot(current, axis) - demand));
            }
            medium.speed_scale = length(wish) / base;
            direction = normalized(wish);
        }
        --motion.carryTicks;
    }
    if (jump && !grounded) {
        if (!motion.airJumpUsed) {
            motor_->add_impulse({0, 10.3F - motor_->velocity().y, 0});
            motion.airJumpUsed = true;
        }
        jump = false;
    }
    if (gauntlet_ && !grounded && !motion.wallSide && motor_->velocity().y < 0.F)
        motor_->add_impulse({0, -34.F * stepSeconds, 0});
    motor_->fixed_step({.direction = direction, .jump_pressed = jump, .sprint = sprint,
                        .slide_pressed = in.slide}, stepSeconds, limits, medium);
    motion.low = motor_->lowered();
    motion.sliding = motor_->sliding();
    motion.lean = std::lerp(motion.lean, static_cast<float>(motion.wallSide) * .115F, .16F);
    if (std::abs(motion.lean) < .001F)
        motion.lean = 0;
    // A low collision shape sets the maximum eye height immediately; rise eases
    // only after standing clearance is accepted by the stock motor.
    motion.stance = motion.low ? 1.F : std::lerp(motion.stance, 0.F, .20F);
}
void Game::move_player(const Input &input) {
    if (player_.chassis == Chassis::aircraft) {
        fly(input);
        return;
    }
    const auto &spec = frame(player_.chassis);
    const birch::MotorMovementGuard limits{
        this, [](void *ctx, Vec3, Vec3 to, float radius) {
            const auto &g = *static_cast<Game *>(ctx);
            if (g.gauntlet_)
                return std::abs(to.x - course::origin) < 13.F && to.z < 17.F && to.z > -301.F;
            if (!Arena::on_deck(to, radius))
                return false;
            return g.sector_ >= 2 || g.arena_.gate_height(g.sector_) >= 10.F ||
                   to.z > Arena::checkpoints[g.sector_] + radius + .3F;
        }};
    Vec3 direction = look(player_.yaw) * input.forward + screen_right(player_.yaw) * input.right;
    if (lengthSquared(direction) > 1.F)
        direction = normalized(direction);
    if (player_.chassis == Chassis::pilot)
        move_pilot(input, direction, limits);
    else {
        if (input.jump && motor_->grounded() && !player_.jumpPrep)
            player_.jumpPrep = player_.chassis == Chassis::light    ? 6
                               : player_.chassis == Chassis::medium ? 9
                                                                    : 12;
        const bool launch = player_.jumpPrep && --player_.jumpPrep == 0 && motor_->grounded();
        motor_->fixed_step({direction, launch, input.sprint}, stepSeconds, limits);
    }
    const bool touchdown = player_.airborne && motor_->grounded();
    player_.airborne = !motor_->grounded();
    const Vec3 feet = motor_->position();
    player_.stride += length(horizontal(feet - player_.feet));
    player_.velocity = (feet - player_.feet) / stepSeconds;
    player_.feet = feet;
    const float turn = player_.chassis == Chassis::heavy ? .027F : .042F;
    player_.hullYaw +=
        std::clamp(std::remainder(player_.yaw - player_.hullYaw, 6.2831853F), -turn, turn);
    sounds_.footfall = player_.chassis != Chassis::pilot &&
                       player_.gait.advance(feet, player_.hullYaw, spec.height, player_.velocity,
                                            player_.chassis == Chassis::heavy);
    sounds_.footfall |= touchdown && player_.chassis != Chassis::pilot;
    entities_.setPosition(pilot_, feet);
}
void Game::step(const Input &input) {
    sounds_ = {};
    if (input.restart) {
        restart(player_.chassis);
        return;
    }
    if (phase_ != Phase::active)
        return;
    ++tick_;
    player_.yaw = std::remainder(player_.yaw - input.yawDelta, 2.F * std::numbers::pi_v<float>);
    player_.pitch = std::clamp(player_.pitch + input.pitchDelta, -1.35F, 1.35F);
    const bool onFoot = player_.chassis == Chassis::pilot;
    if (input.toggleCamera && !onFoot)
        player_.firstPerson = !player_.firstPerson;
    if (onFoot && input.weapon >= 0 && input.weapon < pilotSlots &&
        input.weapon != player_.selected) {
        player_.clips[player_.selected] = player_.ammo;
        player_.previousWeapon = player_.selected;
        player_.selected = input.weapon;
        player_.ammo = player_.clips[player_.selected];
        player_.reloadTicks = 0;
        player_.equipTicks = pilot_gun(input.weapon).equip;
    }
    player_.focus.retarget(onFoot && input.focus && !player_.reloadTicks && !player_.equipTicks);
    player_.focus.advance(stepSeconds);
    const Vec3 previousFeet = player_.feet;
    player_.aimKick *= .90F;
    player_.aimDrift *= .86F;
    move_player(input);
    player_.damageFlash = decay(player_.damageFlash);
    player_.hitFlash = decay(player_.hitFlash);
    for (int &cooldown : player_.cooldown)
        cooldown = decay(cooldown);
    for (auto &burst : bursts_)
        --burst.life;
    for (auto &tracer : tracers_) {
        ++tracer.age;
        --tracer.life;
    }
    std::erase_if(bursts_, [](const Burst &b) { return b.life == 0; });
    std::erase_if(tracers_, [](const Tracer &t) { return t.life == 0; });
    if (player_.reloadTicks && --player_.reloadTicks == 0)
        player_.ammo = magazine();
    if (input.reload)
        reload();
    player_.equipTicks = decay(player_.equipTicks);
    if (input.fire && !player_.equipTicks)
        fire(0);
    if (player_.ammo == 0)
        reload();
    for (unsigned slot = 0; slot < input.ability.size(); ++slot)
        if (!onFoot && input.ability[slot])
            fire(slot + 1);
    if (sounds_.primary || sounds_.ability) {
        constexpr std::array<float, 6> pilotImpulse{.022F, .012F, .098F, .029F, .043F, .062F};
        const float impulse =
            onFoot ? pilotImpulse[player_.selected]
                   : (sounds_.ability ? .046F : .016F + .011F * static_cast<int>(player_.chassis));
        player_.aimKick = std::min(.135F, player_.aimKick + impulse);
        player_.aimDrift =
            std::clamp(player_.aimDrift + (++player_.shotIndex % 3 == 0 ? -.22F : .14F) * impulse,
                       -.027F, .027F);
    }
    if (!gauntlet_)
        update_defenders();
    update_projectiles();
    std::erase_if(defenders_, [this](const Defender &m) {
        if (m.health > 0.F)
            return false;
        entities_.destroy(m.id);
        burst(center(m), ember, m.unit == Unit::rifleman ? .55F : m.radius * 2.9F);
        sounds_.blast = true;
        ++kills_;
        return true;
    });
    if (gauntlet_)
        time_course(previousFeet);
    else if (player_.armor <= 0.F) {
        phase_ = Phase::defeat;
    } else if (defenders_.empty()) {
        if (sector_ < 2)
            arena_.lift_gate(sector_);
        if (player_.feet.z <= Arena::checkpoints[sector_] &&
            (sector_ == 2 || arena_.gate_height(sector_) >= 10.F)) {
            if (sector_ == 2) {
                if (std::abs(player_.feet.x) <= 18.F)
                    phase_ = Phase::victory;
            } else {
                ++sector_;
                deploy_defenders();
                entities_.changeAttribute(pilot_, birch::Attribute::health,
                                          frame(player_.chassis).armor * .26F);
                player_.armor = *entities_.attribute(pilot_, birch::Attribute::health);
            }
        }
    }
    player_.kick.retarget(sounds_.primary || sounds_.ability);
    player_.kick.advance(stepSeconds);
    player_.impact.retarget(player_.damageFlash > 6 || sounds_.footfall);
    player_.impact.advance(stepSeconds);
    entities_.drainFacts(facts_);
}

void Game::keep_single_defender_for_coop() {
    while (defenders_.size() > 1) {
        entities_.destroy(defenders_.back().id);
        defenders_.pop_back();
    }
}

bool Game::spawn_coop_pilot(std::uint64_t actorId, Vec3 spawnFeet) {
    if (coopPilots_.contains(actorId))
        return false;
    const Frame &spec = frame(Chassis::pilot);
    birch::MotorConfig cfg{};
    cfg.radius = spec.radius;
    cfg.standing_height = spec.height;
    cfg.max_speed = spec.speed;
    cfg.jump_height = spec.jump;
    cfg.ground_acceleration = 38.F;
    cfg.air_acceleration = 19.F;
    cfg.braking = 36.F;
    cfg.gravity = 29.F;
    cfg.step_height = .45F;
    const auto slide = birch::SlideConfig{.height = 1.02F, .entry_speed = .68F, .drag = 8.5F, .duration = .71F};
    CoopPilotState p;
    p.actorId = actorId;
    p.motor = std::make_unique<birch::CharacterMotor>(arena_.physics(), cfg, spawnFeet, slide);
    p.feet = p.motor->position();
    p.entity = entities_.spawn({p.feet});
    entities_.attachAttribute(p.entity, birch::Attribute::health, {0.F, spec.armor, spec.armor});
    p.ammo = pilot_gun(0).magazine; // Real AR magazine (28 rounds).
    coopPilots_.emplace(actorId, std::move(p));
    return true;
}

bool Game::set_coop_pilot_input(std::uint64_t actorId, float forward, float right, float yaw, float pitch,
                                bool menuOpen) {
    const auto it = coopPilots_.find(actorId);
    if (it == coopPilots_.end() || !it->second.alive)
        return false;
    auto &p = it->second;
    p.menuOpen = menuOpen;
    p.yaw = yaw;
    p.pitch = pitch;
    p.inputForward = menuOpen ? 0.F : std::clamp(forward, -1.F, 1.F);
    p.inputRight = menuOpen ? 0.F : std::clamp(right, -1.F, 1.F);
    return true;
}

CoopShotOutcome Game::fire_coop_pilot_ar(std::uint64_t actorId, Vec3 aimDir) {
    const auto it = coopPilots_.find(actorId);
    if (it == coopPilots_.end() || !it->second.alive || it->second.menuOpen)
        return CoopShotOutcome::rejected;
    auto &p = it->second;
    const auto &ar = pilot_gun(0); // Real BitTitan AR spec: 28 rounds, 7-tick cooldown, 14 dmg.
    if (p.ammo <= 0 || p.fireCooldown > 0 || p.reloadTicks > 0)
        return CoopShotOutcome::rejected;
    const float lenSq = aimDir.x * aimDir.x + aimDir.y * aimDir.y + aimDir.z * aimDir.z;
    if (!std::isfinite(lenSq) || lenSq < 1.e-6F)
        return CoopShotOutcome::rejected;
    const Vec3 dir = aimDir / std::sqrt(lenSq);

    // Authoritative AR commit: spend 1 round, set real cooldown, advance gameplay recoil once.
    --p.ammo;
    p.fireCooldown = ar.shot.cooldownTicks;
    p.recoilPitch += .018F;

    const Vec3 eye = raised(p.feet, frame(Chassis::pilot).height * .84F);
    const auto hit = trace(eye, eye + dir * 120.F, /*targetPlayer=*/false, 0.F);
    if (hit.status == birch::HitStatus::blocked)
        return CoopShotOutcome::hit_cover;
    if (hit.status == birch::HitStatus::target) {
        for (auto &d : defenders_) {
            if (d.id == hit.entity) {
                const bool wasAlive = d.health > 0.F;
                damage(d, ar.shot.damage);
                const bool aliveAfter =
                    std::ranges::any_of(defenders_, [&](const Defender &u) { return u.id == hit.entity && u.health > 0.F; });
                return (wasAlive && !aliveAfter) ? CoopShotOutcome::defender_defeated
                                                 : CoopShotOutcome::hit_defender;
            }
        }
    }
    return CoopShotOutcome::miss;
}

bool Game::reload_coop_pilot_ar(std::uint64_t actorId) {
    const auto it = coopPilots_.find(actorId);
    if (it == coopPilots_.end() || !it->second.alive || it->second.menuOpen)
        return false;
    auto &p = it->second;
    const auto &ar = pilot_gun(0);
    if (p.reloadTicks > 0 || p.ammo >= ar.magazine)
        return false;
    p.reloadTicks = ar.reload;
    return true;
}

void Game::step_coop_60hz() {
    ++tick_;
    for (auto &[_, p] : coopPilots_) {
        if (!p.alive || !p.motor)
            continue;
        Vec3 direction{};
        if (!p.menuOpen) {
            const Vec3 fwd = horizontal(look(p.yaw, 0.F));
            const Vec3 right = screen_right(p.yaw);
            direction = fwd * p.inputForward + right * p.inputRight;
        }
        p.motor->fixed_step({.direction = direction}, stepSeconds, {});
        p.feet = p.motor->position();
        entities_.setPosition(p.entity, p.feet);
        if (p.fireCooldown > 0)
            --p.fireCooldown;
        if (p.reloadTicks > 0) {
            --p.reloadTicks;
            if (p.reloadTicks == 0)
                p.ammo = pilot_gun(0).magazine;
        }
    }
    update_projectiles();
}

const CoopPilotState *Game::coop_pilot(std::uint64_t actorId) const noexcept {
    const auto it = coopPilots_.find(actorId);
    return it != coopPilots_.end() ? &it->second : nullptr;
}

const Defender *Game::primary_defender() const noexcept {
    return defenders_.empty() ? nullptr : &defenders_.front();
}

} // namespace bittitan
