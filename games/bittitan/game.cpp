#include "game.hpp"
#include "arena.hpp"
#include "birch/content.hpp"
#include "eden.hpp"
#include "harbor_flight.hpp"
#include "pilot_motion.hpp"
#include <random>
#include <iostream>
#include <utility>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <limits>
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
constexpr float launchGravity = 29.F;
// Scale launch and drop together so the arc doubles at each fuse tick, even on high throws.
constexpr float grenadeRangeScale = 2.F;
constexpr unsigned fieldContact = 0xEDE;
float gravity_scale(const Arena &arena, Vec3 feet) {
    if (arena.olympus())
        return .8F;
    if ((arena.heavenfall() && feet.z > 47.F) ||
        (arena.first_light() && feet.z < -44.F && feet.x > 18 && feet.x < 73))
        return .65F;
    return arena.eden() ? eden::gravity(feet) : 1.F;
}
struct WalkerDrive {
    float walkResponse, jetClimb;
    int braceTicks;
};
constexpr std::array<WalkerDrive, 3> drives{{
    {.11F, 7.2F, 6},  // Vector
    {.14F, 6.5F, 9},  // Orion
    {.17F, 5.8F, 12}, // Sledge
}};
constexpr WalkerDrive walker_drive(Chassis c) {
    if (c == Chassis::ares)
        return {.16F, 5.9F, 11};
    if (c == Chassis::ion || c == Chassis::viper)
        return {.14F, 6.5F, 9};
    return c == Chassis::lynx ? WalkerDrive{.14F, 6.8F, 8} : drives.at(static_cast<size_t>(c));
}
constexpr int fuelPerTick = 2;

struct FallProfile {
    float acceleration, terminal, landing, braking;
    bool glide{};
};
constexpr FallProfile walkerFall{14.F, 10.5F, 5.5F, 14.F};
constexpr int pilotBoostTicks = 10;
constexpr float pilotBoostAccel = 14.5F;

// Preserve the launch impulse. As the walker tips over the apex, let
// air resistance ease the fall toward a finite speed. Jet braking still
// works immediately, and the motor resolves all displacement and contacts.
void cushion_fall(birch::CharacterMotor &motor, const Arena &arena, FallProfile fall) {
    const float vy = motor.velocity().y;
    if (motor.grounded() || vy > 0.F)
        return;
    const float ratio = std::clamp(-vy / fall.terminal, 0.F, 1.F);
    // Normal drops and unpowered walker jets ease out of the apex too.
    // Double jumps already use their own time-based glide profile.
    const float ramp = std::clamp(ratio * 2.F, 0.F, 1.F);
    const float curve = ramp * ramp * (3.F - 2.F * ramp);
    const float onset = !fall.glide ? std::lerp(.44F, 1.F, curve) : 1.F;
    const float scale = gravity_scale(arena, motor.position());
    const float acceleration = scale * fall.acceleration * onset * (1 - ratio * ratio);
    float next = std::max(vy - acceleration * stepSeconds, -fall.terminal);
    // Brake on approach to a real floor, including roofs and raised decks.
    if (next < -fall.landing) {
        const auto floor =
            arena.physics().raycast(motor.position() + Vec3{0, .05F, 0}, {0, -4.F, 0});
        if (floor && floor->normal.y > .62F) {
            const float limit =
                std::sqrt(fall.landing * fall.landing + 2.F * fall.braking * 4.F * floor->fraction);
            next = std::max(next, std::min(vy + 18.F * stepSeconds, -limit));
        }
    }
    motor.add_impulse({0, next - vy + scale * launchGravity * stepSeconds, 0});
}
constexpr float titanHealthScale = 5.F;
constexpr float titanDamageScale = 3.F;
constexpr unsigned cockpitRegion = 1, hullRegion = 2, headRegion = 3;
constexpr float headshotMultiplier = 1.25F;
constexpr float weakPointMultiplier = 1.5F;
constexpr float vectorRange = 35.F;
constexpr float buckshotRange = 50.F;
constexpr float buckshotDamage = 10.F * scatterPellets;
static_assert(std::max(vectorRange, buckshotRange) <= Tracer::instantRange);
// All playable values are final. The NPC roster keeps its independent legacy scaling.
// Slots are primary, Ordinance, Tactical and Defensive. Core has its own resource.
constexpr std::array<Frame, deploymentCount> frames{{
    {"Vector",
     2000,
     9.4F,
     1.42F,
     6.65F,
     1.62F,
     48,
     76,
     3,
     {{{"Twin Carbines", ray, ice, 3, 15, 0, WeaponId::pinCarbine},
       {"Shotgun Blast", scatter, gold, 420, 50, .080F, WeaponId::shotgun},
       {"Extended Dash", dashBoost, violet, 1320, 0, 0},
       {"Conversion", conversion, ice, 1200, 0, 0}}},
     500,
     "Overdrive"},
    {"Orion",
     3000,
     6.6F,
     1.65F,
     7.55F,
     1.36F,
     30,
     90,
     2,
     {{{"Rivet driver", ray, gold, 6, 30, 0, WeaponId::rivetDriver},
       {"Missile Salvo", salvo, ember, 720, 75, 4, WeaponId::salvo},
       {"Instant Reload", refresh, violet, 1680, 0, 0},
       {"Shield Lance", drain, {.1F, .45F, 1.F, 1.F}, 840, 400, 0, WeaponId::drain}}},
     1000,
     "Escalation"},
    {"Sledge",
     5000,
     5.5F,
     1.88F,
     8.45F,
     1.12F,
     6,
     114,
     1,
     {{{"Slag cannon", shell, ember, 36, 240, 4.25F, WeaponId::slagCannon},
       {"Cluster Missile", cluster, gold, 960, 250, 6, WeaponId::cluster},
       {"Titan Mines", bomb, ember, 1200, 500, 5, WeaponId::mine},
       {"Weapon Shield", barrier, ice, 1440, 0, 0}}},
     1500,
     "TACTICAL NUKE"},
    {"Dart",
     2500,
     17,
     2.25F,
     2.45F,
     1,
     32,
     86,
     1,
     {{{"Sunbolt gun", ray, gold, 12, 60, 2.5F, WeaponId::sunboltGun},
       {"Missile", rocket, ember, 208, 204, 6.3F, WeaponId::missile},
       {"Napalm Bomb", napalm, ember, 1080, 100, 15, WeaponId::napalm},
       {"Cloak", cloak, violet, 900, 0, 0}}},
     1000},
    {"Pilot",
     100,
     6.85F,
     .36F,
     1.72F,
     2,
     28,
     86,
     0,
     {{{"AR", ray, gold, 6, 11, 0, WeaponId::ar},
       {"Rocket Launcher", rocket, ember, 42, 108, 7.8F, WeaponId::rocketLauncher},
       {},
       {}}}},
    {"Goliath",
     5000,
     12,
     4.5F,
     3.3F,
     1,
     12,
     120,
     0,
     {{{"Rattler", rattler, gold, 2, 8, 1.5F, WeaponId::rattler},
       {"Cycle gun", cycle, gold, 0, 0, 0},
       {"Thermal", thermal, violet, 1500, 0, 0},
       {"Skyshield", shield, ice, 1080, 0, 0}}},
     1500,
     "EMP"},
    {"Lynx",
     2500,
     6.2F,
     1.46F,
     7.45F,
     1,
     5,
     115,
     1,
     {{{"Longbow", longbow, violet, 60, 400, 0, WeaponId::longbow},
       {"Skybreaker", seeker, ice, 300, 240, 5, WeaponId::skybreaker},
       {"Recon Scan", scan, ice, 1320, 0, 250},
       {"Cloak", cloak, violet, 900, 0, 0}}},
     1000,
     "Mortar Barrage"},
    {"Ares",
     4000,
     5.8F,
     1.78F,
     7.85F,
     1.22F,
     400,
     180,
     1,
     {{{"Minigun", ray, gold, 1, 500.F / 60.F, 0, WeaponId::minigun},
       {"EMP Impact Grenade", impactEmp, ice, 900, 1000, 16, WeaponId::emp},
       {"Lockdown", lockdown, gold, 0, 0, 0},
       {"Shield Overcharge", shieldOvercharge, ice, 1800, 0, 0}}},
     1500,
     "Barrage Core"},
    {"Quasar",
     3000,
     6.6F,
     1.65F,
     7.55F,
     1.36F,
     40,
     90,
     2,
     {{{"Splitter Rifle", ray, {.20F, .68F, 1.F, 1.F}, 7, 22, 0, WeaponId::splitterRifle},
       {"Laser Shot", laserShot, {.16F, .62F, 1.F, 1.F}, 60, 300, 0, WeaponId::laserShot},
       {"Tripwire", tripwire, {.18F, .66F, 1.F, 1.F}, 600, 400, 5, WeaponId::tripwire},
       {"Vortex Shield", vortex, {.18F, .78F, 1.F, 1.F}, 15, 0, 0, WeaponId::vortexShield}}},
     1000,
     "Laser Core"},
    {"Viper",
     3000,
     6.9F,
     1.65F,
     7.55F,
     1.36F,
     48,
     96,
     2,
     {{{"Twin Flak", ray, gold, 6, 36, 8, WeaponId::flak},
       {"Hydra", seeker, ember, 240, 220, 6, WeaponId::hydra},
       {"Air Search Radar", scan, ice, 1080, 0, ViperKit::radar},
       {"Jammer", jammer, violet, 900, 0, ViperKit::jammer}}},
     1000,
     "Skyfall Core"},
}};
// A grunt spends one three-round magazine per burst. The reload runs from
// the last round to the next permitted burst start, all on the 60 Hz clock.
constexpr int gruntBurstPeriod = 120, gruntRounds = 3, gruntRoundSpacing = 7;
constexpr PilotGun gruntServiceRifle{
    {"Grunt Service Rifle", ray, gold, gruntRoundSpacing, 10.F, 0, WeaponId::gruntServiceRifle},
    gruntRounds,
    gruntBurstPeriod - (gruntRounds - 1) * gruntRoundSpacing,
    17,
    1.F,
    PilotSight::reflex,
    1.25F,
    {.031F, .82F, .131F, .072F}};

struct UnitSpec {
    float health, radius, height, speed, range;
    int charge, recovery, rounds;
};
constexpr std::array<UnitSpec, 5> units{
    {{80, .40F, 1.79F, 4.7F, 29, 27, 50, gruntRounds},
     {128 * titanHealthScale, 1.48F, 6.85F, 3.35F, 36, 54, 109, 3},
     {192 * titanHealthScale, 1.85F, 8.12F, 2.7F, 40, 72, 128, 1},
     // Heavenfall uses roster dimensions with the solo encounter's durability and pacing.
     {128 * titanHealthScale, frames[0].radius, frames[0].height, 3.35F, 36, 54, 109, 3},
     {192 * titanHealthScale, frames[2].radius, frames[2].height, 2.7F, 40, 72, 128, 1}}};

// Resolve against the shot that left the muzzle, even if the pilot has
// changed slots while the round was travelling.
constexpr bool can_damage_titan(Chassis source, ShotKind kind) {
    return source != Chassis::pilot || kind == rocket || kind == seeker || kind == laser;
}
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
void apply_impulse(birch::CharacterMotor &motor, Vec3 delta) {
    constexpr float maxStep = 90.F;
    const float lenSq = lengthSquared(delta);
    if (lenSq <= maxStep * maxStep) {
        motor.add_impulse(delta);
        return;
    }
    const float len = std::sqrt(lenSq);
    const int steps = static_cast<int>(std::ceil(len / maxStep));
    const Vec3 chunk = delta / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i)
        motor.add_impulse(chunk);
}
} // namespace

std::string_view weapon_name(WeaponId id) {
    static constexpr std::array<std::string_view, weaponCount> names{
        "",
        "AR",
        "SMG",
        "Sniper",
        "LMG",
        "Rail DMR",
        "Rocket",
        "Sparrow",
        "Heavy AR",
        "Charge Rifle",
        "Twin Carbines",
        "Fork arc",
        "Glass fan",
        "Leech lance",
        "Rivet driver",
        "Fuse rocket",
        "Arc snare",
        "Repulsor",
        "Slag cannon",
        "Splinter bank",
        "Cinder torpedo",
        "Fault hammer",
        "Sunbolt gun",
        "Missile",
        "Rattler",
        "Hammer",
        "Colossus",
        "Longbow",
        "Skybreaker",
        "Pistol",
        "Shotgun Blast",
        "Missile Salvo",
        "Shield Lance",
        "Cluster Missile",
        "Titan Mines",
        "TACTICAL NUKE",
        "Mortar Barrage",
        "Napalm Bomb",
        "EMP",
        "Minigun",
        "Light AR",
        "Splitter Rifle",
        "Laser Shot",
        "Tripwire",
        "Vortex Shield",
        "Laser Core",
        gruntServiceRifle.shot.name,
        "Side Winder",
        "Melee",
        "Trample",
        "Drop shield",
        pilotGrenade.name,
        "XM64 Compact",
        "Model 2097",
        "F-303B",
        stickyGrenade.name,
        "M6 Magnum",
        "Twin Flak",
        "Hydra",
        "Skyfall",
    };
    const auto index = static_cast<size_t>(id);
    return index < names.size() ? names[index] : std::string_view{};
}

const Frame &frame(Chassis chassis) {
    return frames.at(static_cast<size_t>(chassis));
}

const PilotGun &pilot_gun(int slot) {
    static constexpr std::array<PilotGun, pilotSlots> rack{
        {{{"AR", ray, gold, 6, 25.F, 0, WeaponId::ar},
          28,
          78,
          17,
          1.F,
          PilotSight::reflex,
          1.25F,
          {.031F, .82F, .131F, .072F}},
         {{"SMG", ray, gold, 4, 25.F, 0, WeaponId::smg},
          38,
          57,
          11,
          1.12F,
          PilotSight::irons,
          1.12F,
          {.018F, .75F, .084F, .051F}},
         {{"Sniper", ray, violet, 58, 100.F, 0, WeaponId::sniper},
          4,
          122,
          34,
          .82F,
          PilotSight::scope,
          5.F,
          {.108F, .89F, .215F, .143F},
          true},
         {{"LMG", ray, ember, 8, 33.4F, 0, WeaponId::lmg},
          72,
          151,
          38,
          .74F,
          PilotSight::prism,
          3.F,
          {.038F, .87F, .163F, .095F}},
         {{"Rail DMR", ray, {.12F, .88F, 1.F, 1.F}, 18, 60.F, 0, WeaponId::dmr},
          12,
          84,
          22,
          .94F,
          PilotSight::marksman,
          1.8F,
          {.072F, .77F, .198F, .084F},
          true, 100, 1, 0, 5},
         {{"Rocket Launcher", rocket, ember, 42, 108, 7.8F, WeaponId::rocketLauncher},
          1,
          103,
          28,
          .84F,
          PilotSight::launcher,
          1.14F,
          {.062F, .89F, .17F, .104F}},
         {{"Sparrow", seeker, ice, 90, 155.F, 4.F, WeaponId::sparrow},
          1,
          150,
          32,
          .8F,
          PilotSight::launcher,
          1.7F,
          {.062F, .89F, .16F, .091F}},
         {{"Heavy AR", ray, ember, 9, 33.4F, 0, WeaponId::heavyAr},
          24,
          92,
          23,
          .91F,
          PilotSight::reflex,
          1.45F,
          {.046F, .86F, .172F, .108F},
          false,
          125},
         {{"Charge Rifle", laser, {1.F, .045F, .017F, 1.F}, 54, 390, 0, WeaponId::chargeRifle},
          4,
          126,
          30,
          .83F,
          PilotSight::marksman,
          1.8F,
          {.086F, .85F, .21F, .064F}},
         {{"Pistol", ray, gold, 1, 33.4F, 0, WeaponId::pistol},
          12,
          54,
          8,
          1.2F,
          PilotSight::irons,
          1.12F,
          {.024F, .78F, .072F, .058F},
          true},
         {{"Light AR", ray, {.18F, .92F, 1.F, 1.F}, 5, 20.F, 0, WeaponId::lightAr},
          33,
          66,
          14,
          1.07F,
          PilotSight::reflex,
          1.20F,
          {.016F, .74F, .078F, .042F}},
         {{"Side Winder", rocket, ember, 10, 33.4F, 0.F, WeaponId::sideWinder},
          30,
          103,
          23,
          .90F,
          PilotSight::launcher,
          1.14F,
          {.041F, .82F, .106F, .055F}},
         {{"XM64 Compact", ray, {1.F, .64F, .22F, 1.F}, 6, 25.F, 0, WeaponId::xm64Compact},
          30,
          72,
          12,
          1.10F,
          PilotSight::reflex,
          1.15F,
          {.014F, .75F, .082F, .039F},
          false,
          125},
         // The outer pellets sit 32 cm off the sight line at 10 m, inside a Pilot's chest.
         {{"Model 2097", scatter, {1.F, .48F, .16F, 1.F}, 48, buckshotDamage, .032F,
           WeaponId::model2097},
          6,
          144,
          21,
          .96F,
          PilotSight::irons,
          1.12F,
          {.096F, .87F, .208F, .128F},
          true},
         // Bullpup 3-round burst railgun: 900 RPM inside the burst (4 ticks), 16-tick cycle pause.
         {{"F-303B", ray, {.16F, .84F, 1.F, 1.F}, 4, 34.F, 0, WeaponId::f303b},
          30,
          84,
          18,
          .98F,
          PilotSight::reflex,
          1.35F,
          {.024F, .81F, .122F, .056F},
          true,
          100,
          3,
          16, 5},
         {{"M6 Magnum", ray, {1.F, .43F, .10F, 1.F}, 22, 55.F, 0, WeaponId::magnum},
          6,
          102,
          13,
          1.04F,
          PilotSight::irons,
          1.24F,
          {.080F, .79F, .206F, .147F},
          true, 100, 1, 0, 5}}};
    return rack.at(slot);
}

const PilotGun &Player::infantry_gun() const {
    if (DominationMatch::grunt(actor))
        return gruntServiceRifle;
    return pilot_gun(selected);
}

// Single authoritative damage-range table for pilot ballistic weapons (distance in game metres).
std::span<const DamageBand> pilot_damage_bands(WeaponId id) noexcept {
    constexpr float end = std::numeric_limits<float>::infinity();
    static constexpr DamageBand magnum[]{{24, 55}, {60, 38}, {end, 25}};
    static constexpr DamageBand pistol[]{{10, 33.4F}, {end, 25}};
    static constexpr DamageBand rifle[]{{40, 25}, {end, 20}};
    static constexpr DamageBand lmg[]{{end, 33.4F}};
    static constexpr DamageBand sniper[]{{end, 100}};
    static constexpr DamageBand dmr[]{{100, 60}, {end, 33.4F}};
    static constexpr DamageBand smg[]{{10, 25}, {40, 20}, {end, 16.7F}};
    static constexpr DamageBand heavy[]{{50, 33.4F}, {end, 25}};
    static constexpr DamageBand light[]{{35, 20}, {end, 16.7F}};
    static constexpr DamageBand compact[]{{18, 25}, {45, 20}, {end, 14.3F}};
    // The loadout compares whole shots. Only pellets that connect contribute at impact.
    static constexpr DamageBand buckshot[]{
        {15, buckshotDamage}, {25, 7.5F * scatterPellets}, {35, 5.F * scatterPellets},
        {buckshotRange, 2.5F * scatterPellets}, {end, 0}};
    static constexpr DamageBand burstRail[]{{45, 34}, {end, 25}};
    switch (id) {
    case WeaponId::pistol:
        return pistol;
    case WeaponId::magnum:
        return magnum;
    case WeaponId::ar:
        return rifle;
    case WeaponId::lmg:
        return lmg;
    case WeaponId::sniper:
        return sniper;
    case WeaponId::dmr:
        return dmr;
    case WeaponId::smg:
        return smg;
    case WeaponId::heavyAr:
        return heavy;
    case WeaponId::lightAr:
        return light;
    case WeaponId::xm64Compact:
        return compact;
    case WeaponId::model2097:
        return buckshot;
    case WeaponId::f303b:
        return burstRail;
    default:
        return {};
    }
}

float pilot_weapon_damage(WeaponId id, float baseDamage, float distanceMeters) noexcept {
    for (const auto &band : pilot_damage_bands(id))
        if (distanceMeters <= band.throughMeters)
            return band.damage;
    return baseDamage;
}

LookAngles::LookAngles(const Player &p)
    : yaw(p.yaw), pitch(p.pitch), drift(p.aimDrift), kick(p.aimKick) {}

void LookAngles::turn_pilot(float yawDelta, float pitchDelta, bool openAirspace) {
    // Spend opposing input on visible recoil first. Only excess travel moves the
    // resting angle, so recovery cannot repeat a correction the player already made.
    const auto compensate = [](float delta, float &offset) {
        const float used = std::clamp(-delta, std::min(0.F, offset), std::max(0.F, offset));
        offset -= used;
        return delta + used;
    };
    yaw = flight::wrap(yaw + compensate(-yawDelta, drift));
    pitch = flight::ground_pitch(pitch, compensate(pitchDelta, kick), openAirspace);
    // A kick near the upper stop must never carry the camera past vertical.
    kick = std::min(kick, flight::ground_pitch_limit(openAirspace) - pitch);
}

void LookAngles::apply(Player &p) const {
    p.yaw = yaw;
    p.pitch = pitch;
    p.aimDrift = drift;
    p.aimKick = kick;
}

float Player::recoil_retention() const {
    if (chassis == Chassis::pilot)
        return infantry_gun().recoil.retention;
    return chassis == Chassis::goliath && colossusCooldown > colossusCycle - 14 ? .69F : .90F;
}

float Player::pilot_ads() const {
    if (chassis != Chassis::pilot)
        return 0.F;
    // Settle on the axis exactly, without waiting for the spring's long tail.
    constexpr birch::AnimationTrack<float> raise{0, 1, birch::AnimationCurve::smooth};
    float phase = focus.phase() / .93F;
    if (equipTicks) {
        const float stow = 1.F - static_cast<float>(equipTicks) / float(pilot_gun(selected).equip);
        phase = std::min(phase, 1.F - stow / .43F);
    }
    return raise.sample(phase);
}

Game::Game(Arena &arena, Chassis chassis, Loadout assaultKit) : arena_(&arena) {
    if (arena.assault() && assaultKit.valid())
        assaultKit_ = assaultKit;
    if (arena.breakers() && assaultKit.valid())
        match_.roster[1].next = assaultKit;
    gauntlet_ = arena.layout() == Arena::Layout::training;
    restart(chassis);
}

void Game::set_arena(Arena &next) {
    // Destroy every motor bound to the previous PhysicsWorld before rebinding.
    motor_.reset();
    hoists_.reset();
    assault_.reset();
    squad_.clear();
    passengers_ = {};
    coopPilots_.clear();
    shift_ = {};
    firstLight_.reset();
    arena_ = &next;
}

void Game::start_second_shift() {
    if (arena_->layout() != Arena::Layout::olympus)
        return;
    shift_.ticks = 0;
    restart(Chassis::pilot);
}

void Game::restart(Chassis chassis) {
    convoys_ = {};
    drill_ = false;
    doubles_.clear();
    abilities_ = {};
    scans_ = {};
    revealedUntil_.fill(0);
    if (shift_.ticks >= 0)
        shift_ = SecondShift{0};
    if (arena_->olympus()) {
        match_.flags = {};
        match_.map = DominationMatch::Map::olympus;
        if (!domination()) {
            if (!hoists_)
                hoists_ = std::make_unique<std::array<olympus::Hoist, 2>>();
            for (int i = 0; i < 2; ++i)
                (*hoists_)[i].sync(arena_->physics(), olympus::Car(0, i));
        }
    }
    if (arena_->first_light()) {
        firstLight_.reset();
        firstLight_ = std::make_unique<FirstLight>(arena_->physics());
    }
    if (gauntlet_ || arena_->olympus() || superflat() || firstLight_)
        chassis = Chassis::pilot;
    const Vec3 spawn = firstLight_ ? Vec3{firstLight_->train_x(), 10.08F, 53.F}
                       : shift_.ticks >= 0 ? SecondShift::landing
                       : arena_->olympus() ? Arena::olympus_spawn()
                       : gauntlet_ ? course::spawn
                       : firing_range()
                           ? (chassis == Chassis::pilot ? campus::arrival : campus::pad)
                           : Arena::player_spawn();
    entities_ = birch::EntityRegistry(open_airspace() ? 4096 : 96);
    if (arena_->layout() == Arena::Layout::title)
        return;
    if (!basin()) {
        reset_player(chassis, spawn);
    }
    effects_.clear();
    fieldReservations_ = 0;
    defenders_.clear();
    drones_.clear();
    relay_ = {};
    coopPilots_.clear();
    projectiles_.clear();
    tracers_.clear();
    bursts_.clear();
    deaths_.clear();
    facts_.clear();
    sounds_ = {};
    phase_ = Phase::active;
    kills_ = tick_ = 0;
    const auto previousBest = score_.best;
    score_ = {};
    score_.best = previousBest;
    if (basin()) {
        // The client only needs presentation state. The host populates the basin.
        squad_.clear();
        reinforcements_.clear();
        allies_.clear();
        if(arena_->assault()) start_assault();
        if (arena_->breakers())
            start_breakers(match_.live() && match_.bombs.roundWinner >= 0);
        return;
    }
    if (firing_range()) {
        populate_range();
        return;
    }
    if (gauntlet_) {
        for (size_t i = 0; i < plates_.size(); ++i)
            plates_[i] = entities_.spawn({course::plates[i]});
    } else if (arena_->layout() == Arena::Layout::fixture)
        spawn_test_squad();
}

bool Game::basin() const {
    return arena_->basin();
}
bool Game::firing_range() const {
    return arena_->range();
}
bool Game::superflat() const {
    return arena_->superflat();
}
void Game::reset_player(Chassis chassis, Vec3 spawn) {
    const Frame &spec = frame(chassis);
    birch::MotorConfig motor;
    motor.radius = spec.radius;
    motor.standing_height = spec.height;
    motor.max_speed = spec.speed;
    motor.jump_height = spec.jump;
    // The course has its own acceleration and braking. Both modes share
    // launch, descent, wall grip and grapple tuning.
    const bool pilot = chassis == Chassis::pilot;
    if (pilot) {
        motor.ground_acceleration = gauntlet_ ? 38.F : 82.F;
        motor.air_acceleration = gauntlet_ ? 19.F : 28.F;
        motor.braking = gauntlet_ ? 36.F : 91.F;
    } else if (!is_aircraft(chassis)) {
        const auto &drive = walker_drive(chassis);
        motor.ground_acceleration = spec.speed / drive.walkResponse;
        motor.air_acceleration = 29.F;
        motor.braking = motor.ground_acceleration * 1.5F;
    }
    motor.gravity = launchGravity;
    motor.step_height = .45F;
    motor_.reset();
    if (!is_aircraft(chassis)) {
        const auto slide =
            chassis == Chassis::pilot
                ? std::optional{birch::SlideConfig{
                      .height = 1.02F, .entry_speed = .68F, .drag = 8.5F, .duration = .71F}}
                : std::nullopt;
        motor_ = std::make_unique<birch::CharacterMotor>(arena_->physics(), motor, spawn, slide);
    }
    // Deploy on the pad. A press on the first tick should launch from
    // the floor instead of spending the air jump on the small spawn gap.
    if (motor_)
        for (int i = 0; i < 10 && !motor_->grounded(); ++i)
            motor_->fixed_step({}, stepSeconds);
    player_ = Player{};
    player_.chassis = chassis;
    player_.lurch.stamina = spec.lurchCharges * Lurch::charge;
    player_.feet = motor_ ? motor_->position() : spawn;
    player_.flight.position = player_.feet + Vec3{0, 1.1F, 0};
    if (chassis == Chassis::goliath) {
        // Stagger the five possible entries along the waterfront, clear of the runway.
        player_.flight.position = firing_range()
                                      ? Vec3{-180.F, flight::gunshipEntry, 110.F}
                                      : Vec3{-500.F, flight::gunshipEntry, 100.F + spawn.x * 6.F};
        player_.feet = player_.flight.position - Vec3{0, 1.1F, 0};
        player_.flight.grounded = false;
        player_.airborne = true;
        player_.cruiseHeight = player_.flight.position.y;
        player_.cruiseSpeed = spec.speed;
        player_.velocity = player_.flight.velocity = {0, 0, -spec.speed};
    } else if (firing_range() && chassis == Chassis::aircraft) {
        player_.flight.position = {0.F, 42.F, 120.F};
        player_.feet = player_.flight.position - Vec3{0, 1.1F, 0};
        player_.flight.grounded = false;
        player_.airborne = true;
        player_.cruiseHeight = player_.flight.position.y;
        player_.cruiseSpeed = 48.F;
        player_.flight.heading = 0.F;
        player_.yaw = 0.F;
        player_.velocity = player_.flight.velocity = {0, 0, -48.F};
    }
    player_.firstPerson = !is_aircraft(chassis);
    player_.pitch = chassis == Chassis::pilot ? .018F : -.115F;
    if (arena_->olympus() && !domination()) {
        player_.yaw = player_.hullYaw = Arena::olympusYaw;
        player_.pitch = Arena::olympusPitch;
        if (shift_.ticks >= 0) {
            player_.yaw = player_.hullYaw = std::numbers::pi_v<float> * .5F;
            player_.pitch = 0;
        }
    }
    for (int i = 0; i < pilotSlots; ++i)
        player_.clips[i] = pilot_gun(i).magazine;
    player_.gait.advance(player_.feet, 0, spec.height, {}, chassis == Chassis::heavy);
    player_.armor = spec.armor;
    if (!pilot)
        player_.shields.charge = spec.shield;
    player_.ammo = spec.magazine;
    pilot_ = entities_.spawn({player_.feet});
    entities_.attachAttribute(pilot_, birch::Attribute::health, {0.F, spec.armor, spec.armor});
}

int Game::magazine() const {
    return player_.magazine();
}
int Game::reload_duration() const {
    return player_.chassis == Chassis::pilot ? player_.infantry_gun().reload
                                             : frame(player_.chassis).reloadTicks;
}
void Game::spawn_test_squad() {
    constexpr std::array forces{Unit::rifleman, Unit::rifleman, Unit::lancer, Unit::rifleman};
    const auto positions = Arena::positions(0);
    for (int i = 0; i < 4; ++i)
        spawn_unit(forces[i], positions[i], 20 + 11 * i);
}
Defender defender_template(Unit unit) {
    Defender d;
    d.unit = unit;
    const auto &spec = units[static_cast<size_t>(unit)];
    d.health = d.maxHealth = spec.health;
    if (unit != Unit::rifleman)
        d.shields.charge = TitanShield::capacity(spec.health);
    d.radius = spec.radius;
    d.height = spec.height;
    return d;
}
void Game::spawn_unit(Unit unit, Vec3 position, int delay) {
    auto d = defender_template(unit);
    if (basin()) {
        // Find a clear spawn beside station supports, street furniture and cargo.
        // The server uses the same collision meshes as the local city preview.
        const auto origin = position;
        for (int attempt = 0; attempt <= 64; ++attempt) {
            const float angle = float(attempt) * 2.399963F;
            const float range = 2.F * std::sqrt(float(attempt));
            position = origin + Vec3{range * std::cos(angle), 0, range * std::sin(angle)};
            position.y = arena_->ground(position.x, position.z) + .12F;
            const auto probe = raised(position, d.radius + .6F);
            if (!arena_->physics().sweep_sphere(probe, probe + Vec3{0, .45F, 0}, d.radius))
                break;
            if (attempt == 64)
                throw std::runtime_error("No clear reinforcement footprint");
        }
    }
    d.feet = d.home = position;
    d.id = entities_.spawn({d.feet});
    entities_.attachAttribute(d.id, birch::Attribute::health, {0.F, d.health, d.health});
    d.destination = d.feet;
    d.stateTicks = delay;
    d.yaw = 3.14F;
    d.gait.advance(d.feet, d.yaw, d.height, {}, unit_chassis(d.unit) == Chassis::heavy);
    defenders_.push_back(d);
}
birch::CameraView Game::camera(const Input &pending) const {
    if (firstLight_ && firstLight_->reel >= 0)
        return firstLight_->boarding_view(viewFov);
    if (campaign_shot())
        return shift_.camera(viewFov);
    const auto &spec = frame(player_.chassis);
    LookAngles aim(player_);
    // Preview only the input that has not yet been consumed by the fixed step.
    if ((player_.chassis == Chassis::pilot || basin() || arena_->olympus() ||
         is_aircraft(player_.chassis)) &&
        player_.armor > 0 && (pending.yawDelta != 0 || pending.pitchDelta != 0))
        aim = flight::predict_look(player_, pending.yawDelta, pending.pitchDelta,
                                   !basin() || pending.freeLook, open_airspace());
    const float sightPitch = player_.orbit ? std::clamp(aim.pitch + aim.kick, flight::orbitPitchMin,
                                                        flight::orbitPitchMax)
                                           : aim.pitch + aim.kick;
    const Vec3 forward = look(aim.yaw + aim.drift, sightPitch);
    if (player_.armor <= 0 && player_.killCamTicks > 0 && !player_.wreckTicks) {
        // Keep the eye at the victim so roofs still occlude the flyover.
        const auto pivot = raised(player_.feet, spec.height * .47F);
        const float distance = player_.chassis == Chassis::pilot ? 3.F : 17.F;
        const auto eye = arena_->physics().camera_sweep(
            pivot, pivot - look(player_.yaw) * distance + Vec3{0, distance * .35F, 0}, .32F);
        const auto delta = player_.killCamTarget - eye;
        const int panStart = domination() && !match_.deathmatch ? DominationMatch::deathViewTicks
                             : is_aircraft(player_.chassis)     ? 210 - Player::wreckDuration
                                                               : 186;
        const float t = std::clamp(float(panStart - player_.killCamTicks) / 66.F, 0.F, 1.F);
        const float smooth = t * t * (3.F - 2.F * t);
        const float yaw =
            lengthSquared(delta) > 1.e-6F ? std::atan2(delta.x, -delta.z) : player_.yaw;
        const float pitch = lengthSquared(delta) > 1.e-6F
                                ? std::atan2(delta.y, std::hypot(delta.x, delta.z))
                                : -.337F;
        const auto direction = look(player_.yaw + flight::wrap(yaw - player_.yaw) * smooth,
                                    std::lerp(-.337F, std::clamp(pitch, -1.53F, 1.53F), smooth));
        return {eye, eye + direction, std::lerp(70.F, 42.F, smooth), drawDistance};
    }
    if (player_.armor <= 0 && player_.chassis != Chassis::pilot) {
        const auto target = raised(player_.feet, spec.height * .47F);
        const bool aircraft = is_aircraft(player_.chassis);
        const float distance = player_.chassis == Chassis::goliath ? 38.F : aircraft ? 23.F : 17.F;
        const auto axis = look(aircraft ? player_.flight.heading : player_.yaw);
        const auto eye = arena_->physics().camera_sweep(
            target, target - axis * distance + Vec3{0, distance * .35F, 0}, .32F);
        return {eye, target, 70.F, drawDistance};
    }
    if (is_aircraft(player_.chassis)) {
        const bool heavy = player_.chassis == Chassis::goliath;
        const auto &profile = heavy ? flight::goliath : flight::dart;
        const auto &state = player_.flight;
        const Vec3 pivot = raised(state.position, heavy ? 1.5F : .85F);
        Vec3 eye;
        if (heavy && player_.orbit)
            eye = arena_->physics().camera_sweep(state.position, flight::side_mount(player_), .22F);
        else if (player_.firstPerson)
            eye = heavy ? arena_->physics().camera_sweep(
                              pivot, pivot + birch::flight_frame(state).forward * 7.5F, .3F)
                        : pivot;
        else
            eye = arena_->physics().camera_sweep(
                pivot, raised(pivot - forward * profile.chaseDistance, heavy ? 6.F : 2.6F), .32F);
        const float fov = viewFov - 1.F;
        constexpr float halfAngle = std::numbers::pi_v<float> / 360.F;
        const float focused =
            heavy ? std::atan(std::tan(fov * halfAngle) / gunshipZoom.at(player_.selected)) /
                        halfAngle
                  : fov * .58F;
        const float rush = !heavy && player_.lurch.active && basin()
                               ? std::min(6.F, float(player_.lurch.active) * .25F)
                               : 0.F;
        return {eye, eye + forward, std::lerp(fov + rush, focused, player_.focus.phase()),
                drawDistance};
    }
    const Vec3 eye = raised(player_.feet, spec.height * .84F - player_.traversal.stance * .64F);
    if (player_.chassis == Chassis::pilot) {
        // Keep magnification consistent across the player's field-of-view settings.
        const auto &gun =
            player_.equipTicks ? pilot_gun(player_.previousWeapon) : player_.infantry_gun();
        constexpr float halfAngle = std::numbers::pi_v<float> / 360.F;
        const float aimed =
            std::atan(std::tan(viewFov * halfAngle) / gun.magnification) / halfAngle;
        const float rush = gauntlet_ ? 0.F : player_.thrust.phase() * 3.F;
        const float zoom =
            std::clamp(std::lerp(viewFov + rush, aimed, player_.pilot_ads()), 16.F, 105.F);
        birch::CameraView view{eye, eye + forward, zoom, drawDistance};
        view.roll = player_.traversal.lean;
        if (firstLight_)
            firstLight_->shake(view);
        return view;
    }
    if (player_.chassis == Chassis::lynx) {
        constexpr float halfAngle = std::numbers::pi_v<float> / 360.F;
        const float zoomed =
            std::atan(std::tan(viewFov * halfAngle) / (player_.selected ? 12.F : 3.F)) / halfAngle;
        return {eye, eye + forward, std::lerp(viewFov, zoomed, player_.focus.phase()),
                drawDistance};
    }
    const float fov = std::lerp(73.F, 38.F, player_.focus.phase());
    const float rush = gauntlet_ ? 0.F : player_.thrust.phase() * 3.F * (1 - player_.focus.phase());
    return {eye, eye + forward, std::clamp(fov + rush + viewFov - 73.F, 16.F, 105.F), drawDistance};
}

Vec3 Game::firing_origin(Vec3 pivot, Vec3 end, float radius) const {
    const auto actual = arena_->physics().camera_sweep(pivot, end, radius);
    if (!arena_->eden())
        return actual;
    const float t = eden::curtain(pivot, actual);
    return t > 1 ? actual : pivot + (actual - pivot) * (t * .98F);
}
Vec3 Game::muzzle() const {
    const Frame &spec = frame(player_.chassis);
    const Vec3 right = screen_right(player_.yaw);
    if (player_.chassis == Chassis::pilot) {
        const Vec3 eye = raised(player_.feet, spec.height * .84F - player_.traversal.stance * .64F);
        return firing_origin(
            eye,
            eye + right * .27F +
                look(player_.yaw + player_.aimDrift, player_.pitch + player_.aimKick) * .59F +
                Vec3{0, -.18F, 0},
            .06F);
    }
    if (player_.chassis == Chassis::goliath) {
        const auto center = player_.flight.position;
        const auto mount = player_.orbit
                               ? flight::side_mount(player_)
                               : center + birch::flight_frame(player_.flight).forward * 9.F;
        return firing_origin(center, mount, .22F);
    }
    if (player_.chassis == Chassis::aircraft) {
        const auto axes = birch::flight_frame(player_.flight);
        const auto center = player_.flight.position;
        return firing_origin(center, center + axes.forward * 3.9F + axes.up * .08F, .12F);
    }
    const bool casemate = player_.chassis == Chassis::heavy;
    const Vec3 pivot = raised(player_.feet, spec.height * (casemate ? .895F : .67F));
    // Retract the physical barrel at a wall so the offset muzzle cannot shoot through it.
    const float lateral =
        casemate ? spec.height * .5F / 3.33F
                 : spec.radius *
                       (player_.leftBarrel ? -.92F : .92F);
    const float barrel = casemate ? spec.height * 1.5F / 3.33F : 1.68F;
    const Vec3 desired =
        pivot + right * lateral +
        look(player_.yaw + player_.aimDrift, player_.pitch + player_.aimKick) * barrel;
    return firing_origin(pivot, desired, .15F);
}

birch::PointHit Game::trace(Vec3 from, Vec3 to, bool targetPlayer, float radius,
                            birch::EntityHandle shooter,
                            std::span<const birch::EntityHandle> pierced,
                            float infantryPadding, float airFuse) const {
    // Only hostile airborne hulls can trigger the proximity fuse. Keep terrain
    // and ground hit boxes at their physical sizes.
    int shooterActor = player_.actor;
    if (airFuse > 0 && basin())
        for (const auto &[id, member] : squad_)
            if (member.entity == shooter) {
                shooterActor = member.player.actor;
                break;
            }
    const Vec3 travel = to - from;
    const auto solid = radius > 0.F ? arena_->physics().sweep_sphere(from, to, radius)
                                    : arena_->physics().raycast(from, travel);
    birch::RayQuery terrain;
    if (solid)
        terrain.hit =
            birch::RayHit{{}, solid->position, solid->normal, length(travel) * solid->fraction};
    // Harbor long casts can cross several patrol districts. Short sweeps
    // still broad-phase locally before constructing the hit proxies.
    // Each outpost has three two-region infantry and up to two four-region walkers.
    std::array<birch::HitBox,
               Arena::grid * Arena::grid * 14 + Drone::capacity + 32 + FieldEffect::capacity>
        boxes;
    size_t count = 0;
    const auto infantry = [&](birch::EntityHandle id, Vec3 feet, float width, float height) {
        // Keep the helmet a fixed size as the motor lowers the stance. Buckshot's
        // extra tolerance belongs to the torso only, never to a headshot.
        const float neck = height - .31F;
        auto torso = body(feet, width, neck, radius + infantryPadding);
        torso.max.y = feet.y + neck + radius;
        boxes.at(count++) = {id, 0, torso};
        boxes.at(count++) = {id, headRegion, body(raised(feet, neck), .19F, .38F, radius)};
    };
    const auto walker = [&](birch::EntityHandle id, Vec3 feet, Chassis chassis, float yaw,
                            float width, float h) {
        // The legs stay under the motor while the shoulders turn with the cab.
        const auto cab = weak_point(chassis, width, h);
        const float cosine = std::cos(yaw), sine = std::sin(yaw);
        const auto part = [&](unsigned region, Vec3 lo, Vec3 hi) {
            // Birch rotates around each box center. Place that center on the turret first.
            const auto v = (lo + hi) * .5F;
            const auto center =
                feet + Vec3{v.x * cosine - v.z * sine, v.y, v.x * sine + v.z * cosine};
            const auto half = (hi - lo) * .5F + Vec3{radius, radius, radius};
            boxes.at(count++) = {id, region, {center - half, center + half}, {}, false, yaw};
        };
        part(cockpitRegion, cab.min, cab.max);
        boxes.at(count++) = {id, hullRegion, body(feet, width, cab.min.y, radius)};
        const float span = h * (chassis == Chassis::light   ? .20F
                                : chassis == Chassis::heavy ? .30F
                                                            : .34F);
        const float top = h * (chassis == Chassis::ares ? .99F : .88F);
        part(hullRegion, {-span, h * .54F, -h * .18F}, {cab.min.x, top, h * .18F});
        part(hullRegion, {cab.max.x, h * .54F, -h * .18F}, {span, top, h * .18F});
    };
    birch::PointHit airHit;
    const auto vehicle = [&](birch::EntityHandle id, const Player &p, float height) {
        const auto &spec = frame(p.chassis);
        if (p.chassis == Chassis::pilot) {
            infantry(id, p.feet, spec.radius, height);
            return;
        }
        if (!is_aircraft(p.chassis)) {
            walker(id, p.feet, p.chassis, p.yaw, spec.radius, height);
            return;
        }
        // Cast in the aircraft's own frame so the canopy and wings follow
        // bank and pitch as well as heading. The segment fraction is invariant.
        const auto axes = birch::flight_frame(p.flight);
        const auto local = [&](Vec3 point) {
            const auto d = point - p.flight.position;
            return Vec3{dot(d, axes.right), dot(d, axes.up), dot(d, axes.forward)};
        };
        std::array<birch::HitBox, 4> parts;
        size_t size = 0;
        const auto part = [&](unsigned zone, Vec3 center, Vec3 half) {
            const bool friendly = shooterActor && p.actor &&
                                  DominationMatch::team(shooterActor) == DominationMatch::team(p.actor);
            const float pad = radius + (p.flight.grounded || friendly ? 0.F : airFuse);
            half += Vec3{pad, pad, pad};
            parts.at(size++) = {id, zone, {center - half, center + half}};
        };
        const auto cab = weak_point(p.chassis, spec.radius, height);
        part(cockpitRegion, (cab.min + cab.max) * .5F, (cab.max - cab.min) * .5F);
        if (p.chassis == Chassis::goliath) {
            part(hullRegion, {}, {2.1F, 1.8F, 6.8F});
            part(hullRegion, {0, -.45F, 8.F}, {1.75F, 1.25F, 1.2F});
            part(hullRegion, {0, 1.3F, .6F}, {13.1F, 1.1F, 2.1F});
        } else {
            part(hullRegion, {}, {.94F, .42F, 4.15F});
            part(hullRegion, {0, 0, -1.55F}, {4.69F, .24F, 1.4F});
            part(hullRegion, {0, .44F, -3.55F}, {1.9F, .8F, .58F});
        }
        auto hit = birch::cast_point(local(from), local(to), birch::HitTime::snapshot, {},
                                     {parts.data(), size}, pierced);
        if (hit.entity && (!airHit.entity || hit.fraction < airHit.fraction)) {
            airHit = hit;
            airHit.point = from + travel * hit.fraction;
        }
    };
    if (open_airspace()) {
        for (const auto &[actor, slot] : squad_) {
            const auto &spec = frame(slot.player.chassis);
            if (slot.player.armor <= 0 || slot.entity == shooter)
                continue;
            vehicle(slot.entity, slot.player, slot.motor ? slot.motor->height() : spec.height);
        }
    }
    if (assault_) {
        for (const auto &t : assault_->targets)
            if (t.hp > 0 && assault_->deployed(t))
                boxes.at(count++) = {t.entity, 0, {t.pos - t.half, t.pos + t.half}};
    }
    for (const auto &tank : tanks())
        if (tank.hp > 0) {
            const auto half = tank.half + Vec3{radius, radius, radius};
            boxes.at(count++) = {tank.entity, 0, {tank.site.pos - half, tank.site.pos + half}};
        }
    if (targetPlayer && !basin()) {
        vehicle(pilot_, player_, body_height());
    }
    for (const auto &t : transports_)
        if (t.active()) {
            const float yaw = t.yaw(), bank = t.bank();
            const auto local = [&](Vec3 p) {
                const auto v = p - t.position;
                const float z = v.z * std::cos(yaw) - v.x * std::sin(yaw);
                return Vec3{v.x * std::cos(yaw) + v.z * std::sin(yaw),
                            v.y * std::cos(bank) + z * std::sin(bank),
                            z * std::cos(bank) - v.y * std::sin(bank)};
            };
            std::array<birch::HitBox, 5> parts;
            size_t size = 0;
            const auto part = [&](Vec3 center, Vec3 half) {
                const float pad = radius + (t.team == DominationMatch::team(shooterActor) ? 0.F : airFuse);
                half += Vec3{pad, pad, pad};
                parts.at(size++) = {t.id, hullRegion, {center - half, center + half}};
            };
            if (t.carrier) {
                part({-1, 0, 0}, {11.5F, 3, 5});
                part({11, 0, 0}, {1.3F, 2, 2.35F});
                part({3, 4, 0}, {2, 1.25F, 2.25F});
                for (float s : {-1.F, 1.F})
                    part({-9, 4, 3 * s}, {1.5F, 2, .75F});
            } else {
                part({}, {6.1F, 2.25F, 2.65F});
                const float tilt = t.fan_angle();
                for (float s : {-1.F, 1.F})
                    part({0, 1, 6.35F * s},
                         {.58F + 2.8F * std::sin(tilt), .58F + 2.8F * std::cos(tilt), 3.45F});
            }
            auto hit = birch::cast_point(local(from), local(to), birch::HitTime::snapshot, {},
                                         {parts.data(), size}, pierced);
            if (hit.entity && (!airHit.entity || hit.fraction < airHit.fraction)) {
                airHit = hit;
                airHit.point = from + travel * hit.fraction;
            }
        }
    if (!targetPlayer) {
        if (gauntlet_ && !drill_)
            for (size_t i = 0; i < plates_.size(); ++i)
                if (!score_.down[i] && (i == course::count || score_.started >= 0))
                    boxes.at(count++) = {plates_[i], 0,
                                         body(course::plates[i], .43F, 1.76F, radius)};
        const float range = length(travel) + 12.F;
        for (const auto &d : drones_) {
            if (d.id == shooter || d.health <= 0 ||
                lengthSquared(d.position - from) > range * range)
                continue;
            const float r = d.radius() + (d.friendly(shooterActor) ? 0.F : airFuse);
            boxes.at(count++) = {d.id, 0, body(raised(d.position, -r), r, r * 2.F, radius)};
        }
        for (const Defender &unit : defenders_) {
            if (unit.health <= 0.F || (basin() && lengthSquared(unit.feet - from) > range * range))
                continue;
            if (unit.unit == Unit::rifleman)
                infantry(unit.id, unit.feet, unit.radius, unit.height);
            else
                walker(unit.id, unit.feet,
                       unit_chassis(unit.unit), unit.yaw,
                       unit.radius, unit.height);
        }
    }
    if (!targetPlayer)
        for (const auto &mine : effects_)
            if (mine.kind == FieldKind::mine && mine.durability > 0) {
                auto pad = Vec3{.42F + radius, .32F + radius, .42F + radius};
                boxes.at(count++) = {mine.entity, 0, {mine.point - pad, mine.point + pad}};
            }
    for (const auto &c : convoys_) {
        const float yaw = c.heading() - flight::halfPi;
        auto box = [&](birch::EntityHandle id, Vec3 center, Vec3 half, unsigned part = hullRegion) {
            if (id == shooter)
                return;
            half += Vec3{radius, radius, radius};
            boxes.at(count++) = {id, part, {center - half, center + half}, {}, false, yaw};
        };
        if (c.mule.active()) {
            const auto &m = c.mule;
            box(m.id, raised(m.position, .58F), {5, .58F, 1.42F});
            box(m.id, raised(m.position - c.forward * 3.65F, 1.9F), {1.35F, 1.15F, 1.42F});
            for (int j = m.released; j < m.count; ++j)
                box(m.id, raised(c.load(j), .83F), {1.55F, .83F, 1.05F});
        }
        for (const auto &p : c.units)
            if (p.hull > 0) {
                box(p.id, raised(p.feet, .56F), {1.55F, .56F, 1.05F});
                box(p.id, raised(p.feet, 1.39F), {.76F, .34F, .7F});
                box(p.id, raised(p.feet - c.forward * 1.56F, .7F), {.05F, .32F, .62F},
                    cockpitRegion);
            }
    }
    const auto ground = birch::cast_point(from, to, birch::HitTime::snapshot, terrain,
                                          {boxes.data(), count}, pierced);
    auto nearestHit = ground;
    if (airHit.entity && (ground.status == birch::HitStatus::clear ||
                          (ground.fraction - airHit.fraction) * length(travel) > .0001F))
        nearestHit = airHit;
    if (arena_->eden() || shooter.generation || targetPlayer)
        blocked_by_barrier(from, to, shooter, radius, &nearestHit);
    return nearestHit;
}

void Game::award(int points, AwardSource source) {
    player_.points += points;
    record_award(player_.awards, {points, tick_, player_.chain.record(tick_, 0), 0, source});
}

// A cockpit hit only amplifies the portion that gets through the shield.
static float region_damage(float amount, unsigned region, const TitanShield &shield) {
    if (region == headRegion)
        return amount * headshotMultiplier;
    if (region == cockpitRegion && amount > shield.charge)
        return shield.charge + (amount - shield.charge) * weakPointMultiplier;
    return amount;
}

// During an attack the shooter is in player_, with an empty slot in squad_.
// Save the handle before hurt_member temporarily borrows the victim's state.
float Game::hit_player(SquadMember &slot, float amount, ShotKind kind, bool direct, unsigned region,
                       Vec3 incoming, WeaponId weapon) {
    if (player_.friendly(slot.player) || slot.player.armor <= 0 || slot.player.shieldTicks ||
        slot.entity == pilot_)
        return 0.F;
    if (weapon != WeaponId::dropShield && is_aircraft(player_.chassis) &&
        !is_aircraft(slot.player.chassis) && sheltered(slot.player.feet))
        return 0.F;
    // Keep the full walker arsenal against Dart and low passes. In the orbit
    // band only Lynx has a reliable matchup. A near miss never counts as a
    // Fuse rocket or Slag cannon hit on a wing.
    if (weapon != WeaponId::dropShield && slot.player.chassis == Chassis::goliath &&
        slot.player.flight.position.y >= flight::orbitFloor) {
        if (player_.chassis == Chassis::light)
            return 0.F;
        if (player_.chassis == Chassis::medium &&
            (!direct || (kind != rocket && kind != salvo && kind != drain)))
            return 0.F;
        if (player_.chassis == Chassis::ion &&
            (!direct || (kind != laserShot && kind != laserCore && kind != vortexReturn)))
            return 0.F;
        if (player_.chassis == Chassis::heavy) {
            if (!direct || kind != shell)
                return 0.F;
            amount *= .5F;
        }
    }
    const auto source = pilot_;
    const bool previousCritical = slot.player.critical || slot.player.lastStand;
    const float before = slot.player.armor + slot.player.ares.overshield;
    const auto result = hurt_member(slot, source, amount, direct ? region : 0, incoming,
                                    kind == pilotEmp);
    if (!result)
        return 0.F;
    const bool disabled = !previousCritical && (slot.player.critical || slot.player.lastStand);
    // A reserve hull appears after the hit. Subtracting it would report negative damage.
    const float effective =
        disabled ? before : before - (slot.player.armor + slot.player.ares.overshield);
    player_.hits.confirm(tick_, *result, effective);
    if (firing_range())
        for (auto &target : rangeTargets_)
            if (target.actor == static_cast<std::uint64_t>(slot.player.actor)) {
                activeLane_ = target.lane;
                target.flash = 14;
                break;
            }
    sounds_.hit = true;
    if (domination() && slot.player.chassis == Chassis::goliath) {
        slot.player.lastAttacker = source;
        slot.player.attackedAt = tick_;
        slot.player.lastAttackWeapon = weapon;
    }
    if (disabled) {
        slot.player.disabledBy = source;
        slot.player.disablingWeapon = weapon;
    }
    // A timed aircraft loss can resolve after the attacker has moved. Preserve
    // the disabling hit's camera target without awarding a kill before ejection.
    if (disabled || slot.player.armor <= 0) {
        auto &victim = slot.player;
        victim.killer = source;
        victim.killCamTarget = is_aircraft(player_.chassis)
                                   ? player_.flight.position
                                   : raised(player_.feet, frame(player_.chassis).height * .65F);
        victim.killerName = player_.callsign;
        victim.killWeapon = weapon;
        victim.killGun = kind == colossus ? 2 : kind == hammer ? 1 : 0;
    }
    if (slot.player.armor <= 0) {
        auto &victim = slot.player;
        const bool infantry = victim.chassis == Chassis::pilot;
        const bool occupied =
            !infantry && (team_match() ? victim.actor <= DominationMatch::seats : !victim.parked);
        credit_titan(!infantry ? Player::killCharge + (occupied ? Player::pilotCharge : 0)
                     : DominationMatch::grunt(victim.actor) ? Player::gruntCharge
                                                            : Player::pilotCharge, weapon);
        if (team_match()) {
            const int value = DominationMatch::grunt(victim.actor) ? 1
                              : victim.chassis == Chassis::pilot   ? 5
                                                                   : 10;
            grant_points(player_.actor, victim.actor, value, weapon, victim.chassis);
            if (occupied)
                grant_points(player_.actor, victim.actor, 5, weapon);
        }
    }
    if (slot.player.armor <= 0) {
        if (!team_match())
            award(slot.player.chassis == Chassis::pilot ? 5 : slot.player.parked ? 10 : 15,
                  slot.player.chassis == Chassis::pilot ? AwardSource::pilot : AwardSource::titan);
        auto &victim = slot.player;
        if (victim.killer.generation)
            victim.killCamTicks = (is_aircraft(victim.chassis) && !victim.wreckTicks)
                                      ? 210 - Player::wreckDuration
                                      : 210;
    }
    return effective;
}

void Game::damage(Defender &unit, float amount, unsigned region, bool pulse, WeaponId weapon) {
    if (unit.health <= 0)
        return;
    if (unit.shield && !pulse)
        amount *= .35F;
    else
        amount = region_damage(amount, region, unit.shields);
    const bool shielded = unit.shield || unit.shields.charge >= amount;
    if (!entities_.applyHit(pilot_, unit.id, birch::Attribute::health, -amount))
        return;
    const float before = unit.health;
    unit.health = *entities_.attribute(unit.id, birch::Attribute::health);
    if (unit.unit != Unit::rifleman && unit.shields.absorb(before - unit.health))
        burst(center(unit), ice, unit.height * .59F, Contact::shieldBreak);
    player_.hits.confirm(tick_,
                         shielded                      ? HitKind::shield
                         : region == headRegion        ? HitKind::headshot
                         : unit.unit == Unit::rifleman ? HitKind::normal
                         : region == cockpitRegion    ? HitKind::titanCritical
                                                       : HitKind::titan,
                         amount);
    if (unit.health <= 0) {
        award(unit.unit == Unit::rifleman ? 1 : 10,
              unit.unit == Unit::rifleman ? AwardSource::grunt : AwardSource::titan);
        credit_titan(unit.unit == Unit::rifleman ? Player::gruntCharge : Player::killCharge, weapon);
    }
    unit.hitFlash = 7;
    sounds_.hit = true;
}

void Player::record_damage(Vec3 toward, int tick) {
    if (lengthSquared(toward) < .0001F)
        return;
    const Vec3 direction = normalized(toward);
    // Refresh a burst from one side without crowding out crossfire.
    auto last = std::ranges::find_if(incoming, [&](const DamageBearing &hit) {
        return !hit.visible(tick) || dot(hit.direction, direction) > .91F;
    });
    if (last == incoming.end())
        --last;
    std::move_backward(incoming.begin(), last, last + 1);
    incoming.front() = {direction, tick};
}

std::optional<HitKind> Game::hurt(birch::EntityHandle source, float amount, unsigned region,
                                  Vec3 incoming, bool pulse) {
    if ((!pulse && player_.dome) || player_.critical)
        return {};
    // The moving doors are drawn from the match clock, outside the static
    // collision mesh. Don't let splash enter a closed express car.
    if (!pulse && arena_->downtown() && player_.ridingLift &&
        city_layout::hq::in_shaft(player_.feet.x, player_.feet.y, player_.feet.z, 0))
        return {};
    if (player_.chassis == Chassis::ares) {
        if (player_.armor <= 0 || !std::isfinite(amount) || amount <= 0.F ||
            !entities_.alive(source))
            return {};
        auto &kit = player_.ares;
        const auto direction = horizontal(incoming);
        if (!pulse && kit.deployed && !kit.transition && lengthSquared(direction) > .0001F &&
            dot(normalized(direction), look(player_.yaw)) >= .5F)
            amount *= .6F;
        if (kit.overshield > 0) {
            const float soaked = std::min(amount, kit.overshield);
            kit.overshield -= soaked;
            amount -= soaked;
            if (!amount) {
                player_.record_damage(incoming, tick_);
                player_.lastDamage = int(std::ceil(soaked));
                player_.damageFlash = 12;
                sounds_.hurt = true;
                return HitKind::shield;
            }
        }
    }
    if (!pulse && player_.conversionTicks && player_.armor > 0 && std::isfinite(amount) && amount > 0 &&
        source != pilot_ && entities_.alive(source)) {
        restore_shield(amount);
        return {};
    }
    amount = region_damage(amount, region, player_.shields);
    if (player_.armor <= 0 || player_.shieldTicks || amount <= 0.F || !std::isfinite(amount) ||
        !entities_.applyHit(source, pilot_, birch::Attribute::health, -amount))
        return {};
    const bool shielded = player_.shields.charge >= amount;
    // Use the arriving shot, even if its owner has moved or despawned.
    player_.record_damage(incoming, tick_);
    resolve_damage(false);
    if (shielded)
        return HitKind::shield;
    if (player_.chassis == Chassis::pilot)
        return region == headRegion ? HitKind::headshot : HitKind::normal;
    return region == cockpitRegion && !is_aircraft(player_.chassis) ? HitKind::titanCritical
                                                                  : HitKind::titan;
}

// Weapon hits and terrain impacts both commit to the registry before producing
// a single shield transition, damage cue and (on lethal damage) destruction.
void Game::resolve_damage(bool crash, bool lethal) {
    const float before = player_.armor;
    player_.armor = *entities_.attribute(pilot_, birch::Attribute::health);
    const bool aircraft = is_aircraft(player_.chassis);
    player_.lastDamage = static_cast<int>(std::ceil(before - player_.armor));
    if (player_.shields.absorb(before - player_.armor, aircraft)) {
        break_shield(player_);
        sounds_.shieldBreak = true;
    }
    player_.damageFlash = aircraft ? Player::airHitDuration : 12;
    sounds_.hurt = true;
    if (player_.armor <= 0)
        player_.beamCharge = 0;
    if (player_.armor > 0 || player_.chassis == Chassis::pilot)
        return;
    if ((team_match() || arena_->roam()) && !lethal && !crash && !player_.critical &&
        !player_.lastStand && !player_.parked && player_.actor <= DominationMatch::seats) {
        if (!aircraft) {
            player_.lastStand = true;
            repair_player(float(player_.maxHull()));
            return;
        }
        player_.critical = 180;
        repair_player(frame(player_.chassis).hull() * .2F);
        player_.shieldTicks = player_.cloakTicks = player_.barrierTicks = player_.conversionTicks =
            0;
        player_.salvoTicks = player_.scanTicks = player_.dashBoostTicks = 0;
        return;
    }
    player_.ares = {};
    if (player_.chassis == Chassis::ares)
        player_.spin = 0;
    player_.ion = {};
    player_.reset_core();
    if (aircraft) {
        player_.crashed = crash;
        if (crash) {
            player_.killCamTicks = 0;
            player_.killer = {};
        }
        player_.collisionWarning = false;
        player_.wreckTicks = basin() ? Player::wreckDuration : 0;
        player_.velocity = player_.flight.velocity = {};
        player_.orbit = player_.airborne = player_.freeLook = false;
        player_.shieldTicks = player_.flareTicks = player_.muzzleFlash = player_.lurch.active = 0;
        player_.tracking = player_.targetCount = player_.lockTicks = 0;
    }
    titan_death(player_.feet, aircraft ? player_.flight.heading : player_.yaw, player_.chassis,
                false, pilot_);
}

void Game::break_shield(Player &victim) {
    const auto &spec = frame(victim.chassis);
    const bool airborne = is_aircraft(victim.chassis);
    victim.breakFlash = Burst::breakTicks;
    burst(airborne ? victim.flight.position : raised(victim.feet, spec.height * .53F), ice,
          airborne ? spec.radius * 1.6F : spec.height * .59F, Contact::shieldBreak);
}

void Game::recharge(birch::EntityHandle id, TitanShield &shields, float &total, float maximum,
                    bool aircraft, float playerCapacity) {
    if (shields.delay) {
        --shields.delay;
        return;
    }
    const float capacity = playerCapacity < 0 ? TitanShield::capacity(maximum) : playerCapacity;
    if (shields.charge >= capacity || total <= 0.F || total >= maximum)
        return;
    const float rate = playerCapacity < 0 ? maximum / 600.F : capacity / (aircraft ? 360.F : 180.F);
    const float health = total - shields.charge;
    const float gap = capacity - shields.charge;
    entities_.changeHealth(id, gap <= rate + .05F ? gap : rate);
    total = *entities_.attribute(id, birch::Attribute::health);
    shields.charge = std::min(capacity, total - health);
}

// Deliberate recovery (Leech lance) heals the hull first.
void Game::repair_player(float amount) {
    if (player_.lastStand)
        amount = std::min(
            amount, std::max(0.F, player_.maxHull() + player_.shields.charge - player_.armor));
    entities_.changeHealth(pilot_, amount);
    player_.armor = *entities_.attribute(pilot_, birch::Attribute::health);
    if (player_.chassis != Chassis::pilot) {
        const float health = float(player_.maxHull());
        player_.shields.charge = std::max(player_.shields.charge, player_.armor - health);
    }
}

void Game::burst(Vec3 point, Color color, float radius, Contact contact, float scale) {
    const int duration = Burst::scaled_lifetime(contact, scale);
    if (bursts_.size() >= 32) {
        // Preserve major explosions and jammer activation through a volley of hit sparks.
        const auto replace = std::ranges::find_if(bursts_, [](const Burst &b) {
            return b.contact != Contact::jamWave && b.scale <= 1.F;
        });
        bursts_.erase(replace == bursts_.end() ? bursts_.begin() : replace);
    }
    bursts_.push_back({point, color, radius, duration, duration, contact, scale});
}

void Game::strike_plate(size_t i) {
    if (score_.down[i] || (i < course::count && score_.started < 0))
        return;
    score_.down[i] = true;
    if (i < course::count)
        ++score_.hits;
    player_.hits.confirm(tick_);
    sounds_.hit = true;
    burst(course::plates[i] + Vec3{0, 1.2F, 0}, gold, .55F);
}
void Game::time_course(Vec3 previous) {
    auto feet = player_.feet;
    if (feet.y < course::fallLimit) {
        phase_ = Phase::defeat;
        return;
    }
    if (score_.started < 0) {
        if (previous.z > course::start.z && feet.z <= course::start.z) {
            score_.started = tick_;
            sounds_.advance = true;
        }
        return;
    }
    score_.raw = tick_ - score_.started;
    // A wall kick or a wide swing can clear the entire deck. Count the
    // crossing over its full flight path so a missed post never ruins a lap.
    if (score_.gate < static_cast<int>(course::splits.size())) {
        const float z = course::splits[score_.gate];
        if (previous.z > z && feet.z <= z)
            ++score_.gate;
    }
    const auto finish = course::finish;
    if (score_.gate == static_cast<int>(course::splits.size()) && previous.z > finish.z &&
        feet.z <= finish.z) {
        if (feet.y < finish.y - .5F ||
            std::abs(feet.x - course::origin - finish.x) > finish.halfWidth) {
            phase_ = Phase::defeat;
            return;
        }
        phase_ = Phase::victory;
        sounds_.advance = true;
        auto time = score_.adjusted();
        if (!score_.best || time < score_.best)
            score_.best = time;
    }
}
// Override the base value per direct target, before shield/weak-point resolution.
// Keep the payload intact for other actors on the same beam or blast.
float titan_direct(const Weapon &weapon) {
    switch (weapon.id) {
    case WeaponId::chargeRifle:
        return 400;
    case WeaponId::sideWinder:
        return 50;
    case WeaponId::rocketLauncher:
        return 600;
    case WeaponId::sparrow:
        return 500;
    default:
        return weapon.damage;
    }
}

static float blast_damage(const Weapon &weapon) {
    switch (weapon.id) {
    case WeaponId::slagCannon:
        return 155;
    case WeaponId::salvo:
        return 45;
    case WeaponId::sunboltGun:
        return 18;
    case WeaponId::rattler:
        return 3;
    default:
        return weapon.damage;
    }
}
void Game::splash(Vec3 point, const Weapon &weapon, birch::EntityHandle direct, unsigned region,
                  Vec3 incoming) {
    if (weapon.id == WeaponId::hydra) {
        air_burst(point, weapon, direct);
        return;
    }
    if (assault_ && direct.generation && assault_hit(direct, weapon.damage)) return;
    if (damage_mine(direct, weapon.damage))
        return;
    if (weapon.kind == impactEmp)
        return emp_impact(point, weapon, direct);
    if (direct.generation)
        hit_convoy(direct, titan_direct(weapon), weapon.id);
    const bool fragBlast = weapon.kind == frag || weapon.kind == sticky;
    const bool damagesTitans = !fragBlast && can_damage_titan(player_.chassis, weapon.kind);
    const float radial = blast_damage(weapon);
    if (!tanks().empty())
        damage_tanks(direct, titan_direct(weapon), point, weapon.radius, radial);
    const auto splashDamage = [&](float distance) {
        const float falloff = fragBlast ? 1.F : .45F;
        return radial * (1.F - falloff * distance / weapon.radius);
    };
    if (weapon.radius > 0)
        for (auto &e : effects_) {
            if (e.kind != FieldKind::mine || e.durability <= 0)
                continue;
            const float dist = length(e.point - point);
            if (dist <= weapon.radius && !arena_->physics().raycast(point, e.point - point) &&
                !blocked_by_barrier(point, e.point, pilot_))
                damage_mine(e.entity, splashDamage(dist));
        }
    burst(point, weapon.color,
          weapon.kind == colossus ? 14.F : std::max(1.1F, weapon.radius * .49F));
    sounds_.blast = true;
    for (auto &t : transports_)
        if (t.active()) {
            if (t.id == direct)
                hit_transport(t, titan_direct(weapon));
            else if (weapon.radius > 0 && length(t.position - point) <= weapon.radius &&
                     !arena_->physics().raycast(point, t.position - point) &&
                     !blocked_by_barrier(point, t.position, pilot_))
                hit_transport(t, splashDamage(length(t.position - point)));
        }
    if (weapon.id == WeaponId::sideWinder) {
        for (auto &[id, slot] : squad_)
            if (slot.entity == direct)
                hit_player(slot, slot.player.chassis == Chassis::pilot ? weapon.damage : 50.F,
                           rocket, true, region == headRegion ? region : 0, incoming, weapon.id);
        for (auto &d : defenders_)
            if (d.id == direct)
                damage(d, d.unit == Unit::rifleman ? weapon.damage : 50.F, region == headRegion ? region : 0);
        for (auto &d : drones_)
            if (d.id == direct)
                damage(d, 50.F);
        return;
    }
    if (gauntlet_ && !drill_)
        for (size_t i = 0; i < plates_.size(); ++i) {
            auto delta = course::plates[i] + Vec3{0, 1, 0} - point;
            if (length(delta) <= weapon.radius && !arena_->physics().raycast(point, delta))
                strike_plate(i);
        }
    for (auto &[actor, slot] : squad_) {
        const auto &p = slot.player;
        if (p.armor <= 0 || (!damagesTitans && p.chassis != Chassis::pilot))
            continue;
        if (player_.friendly(p))
            continue;
        if (direct == slot.entity && weapon.kind == colossus && p.shieldTicks) {
            slot.player.shieldTicks = 0;
            break_shield(slot.player);
            slot.cues.shieldBreak = true;
            player_.hits.confirm(tick_, HitKind::shield);
            sounds_.hit = true;
            continue;
        }
        const auto &spec = frame(p.chassis);
        if (direct == slot.entity && weapon.kind == colossus && p.chassis != Chassis::pilot) {
            // A direct round deals one full hull, without a cockpit multiplier.
            // The normal shield path absorbs as much of that hit as it can.
            hit_player(slot, spec.hull(), colossus, true, 0, incoming, weapon.id);
            continue;
        }
        const auto delta =
            raised(p.feet, (slot.motor ? slot.motor->height() : spec.height) * .5F) - point;
        const float distance = std::max(0.F, length(delta) - spec.radius);
        if (direct == slot.entity)
            hit_player(slot, p.chassis == Chassis::pilot ? weapon.damage : titan_direct(weapon),
                       weapon.kind, true, region, incoming, weapon.id);
        else if (distance <= weapon.radius && !arena_->physics().raycast(point, delta) &&
                 !blocked_by_barrier(point, point + delta, pilot_))
            hit_player(slot, splashDamage(distance), weapon.kind, false, 0, incoming, weapon.id);
    }
    for (Drone &d : drones_) {
        if (d.health <= 0 || fragBlast)
            continue;
        if (direct == d.id && (weapon.kind == rocket || weapon.kind == seeker))
            damage(d, d.health);
        else if (length(d.position - point) <= weapon.radius + d.radius() &&
                 !arena_->physics().raycast(point, d.position - point) &&
                 (!arena_->eden() || eden::curtain(point, d.position) > 1))
            damage(d, direct == d.id ? weapon.damage : radial);
    }
    for (Defender &m : defenders_) {
        if (m.health <= 0.F || (!damagesTitans && m.unit != Unit::rifleman))
            continue;
        if (direct == m.id && weapon.kind == colossus && m.unit != Unit::rifleman) {
            m.shield = false;
            damage(m, TitanShield::hull(m.maxHealth));
            continue;
        }
        if (direct == m.id && m.unit != Unit::rifleman) {
            damage(m, titan_direct(weapon), region);
            continue;
        }
        const Vec3 delta = center(m) - point;
        const float distance = std::max(0.F, length(delta) - m.radius);
        if (distance > weapon.radius || arena_->physics().raycast(point, delta) ||
            blocked_by_barrier(point, point + delta, pilot_))
            continue;
        damage(m, splashDamage(distance), direct == m.id ? region : 0);
        if (weapon.kind == snare)
            m.stunTicks = 140;
        if (weapon.kind == repulse)
            m.knockback = normalized(horizontal(delta)) * 23.F;
    }
}

void Game::reload() {
    if (player_.infinite_belt())
        return;
    if (player_.chassis == Chassis::goliath) {
        if (player_.selected == 1 && !player_.hammerReload && player_.hammerAmmo < 12) {
            player_.hammerReload = 120;
            sounds_.reload = true;
        }
        return;
    }
    if (player_.reloadTicks == 0 && player_.ammo < magazine()) {
        player_.reloadTicks = reload_duration();
        player_.burstRemaining = 0;
        player_.queuedShotTick = -1;
        sounds_.reload = true;
    }
}

// Test sight separately from projectile collision. Bullets and blasts pass through mist.
bool Game::smoke_obscures(Vec3 eye, Vec3 delta) const {
    const float distanceSq = lengthSquared(delta);
    if (distanceSq < 1.F)
        return false;
    for (const auto &field : effects_) {
        if (field.kind != FieldKind::smoke)
            continue;
        const int age = tick_ - field.start;
        const float scale = std::clamp(std::min(age / 60.F, (smokeDuration - age) / 90.F), 0.F, 1.F);
        const float radius = smokeGrenade.radius * scale;
        auto center = raised(field.point, .32F * radius) - eye;
        auto path = delta;
        path.y *= 1.6F;
        center.y *= 1.6F;
        const float t = std::clamp(dot(center, path) / lengthSquared(path), 0.F, 1.F);
        if (lengthSquared(center - path * t) < radius * radius)
            return true;
    }
    return false;
}

#include "air_npcs.inc"
#include "airspace.inc"
#include "viper.inc"
#include "titan_abilities.inc"
#include "titan_fields.inc"

void Game::cast_laser(const Weapon &weapon) {
    constexpr float range = 420.F;
    const auto view = camera();
    const auto start = view.eye, end = start + normalized(view.target - start) * range;
    const bool charging = player_.beamCharge != 0;
    const float progress = float(player_.beamCharge) / chargeTicks;
    Tracer beam(start, end, weapon.color, 0, charging ? .014F + progress * .016F : .24F);
    beam.source = pilot_;
    beam.payload = weapon;
    beam.trail = charging ? Trail::targeting : Trail::beam;
    beam.localLaunch = !basin();
    beam.life = charging ? 1 : Tracer::beamTicks;
    // Recast the same segment with previously struck actors excluded. This
    // pierces overlapping hulls, never damaging a cab and hull separately.
    std::array<birch::EntityHandle, 4> pierced{};
    for (size_t i = 0; i < pierced.size(); ++i) {
        const auto hit = trace(start, end, false, 0.F, pilot_, std::span{pierced}.first(i));
        beam.to = beam.previous = hit.point;
        if (charging || hit.status == birch::HitStatus::clear)
            break;
        impact(beam, hit);
        if (!hit.entity)
            break;
        pierced[i] = *hit.entity;
        if (!i) {
            // Only the leading segment starts at the viewer's animated barrel.
            // Keep the exit ray fixed on the first hit, even under high zoom.
            tracers_.push_back(beam);
            beam.from = hit.point;
            beam.localLaunch = false;
            beam.source = {};
        }
    }
    tracers_.push_back(beam);
}

void Game::fire(unsigned slot) {
    if (player_.chassis == Chassis::goliath) {
        use_gunship(slot);
        return;
    }
    if (player_.cooldown[slot] > 0 ||
        (slot == 0 && !player_.infinite_belt() && (player_.reloadTicks || player_.ammo == 0)))
        return;
    const auto *pilotGun = player_.chassis == Chassis::pilot ? &player_.infantry_gun() : nullptr;
    Weapon weapon = pilotGun ? pilotGun->shot : frame(player_.chassis).weapons[slot];
    if (pilotGun)
        weapon.cooldownTicks = pilotGun->cooldown_after(player_.ammo - 1);
    if (weapon.id == WeaponId::minigun && !player_.minigun_ready())
        return;
    if (player_.jamUntil > tick_ && (weapon.kind == scan || weapon.kind == cloak || weapon.kind == jammer))
        return;
    if (weapon.id == WeaponId::hydra) {
        if (launch_hydra()) {
            player_.cooldown[slot] = weapon.cooldownTicks;
            sounds_.ability = true;
        }
        return;
    }
    if (weapon.name.empty() || (weapon.kind == seeker && player_.lockTicks < Player::lockTime))
        return;
    if (weapon.kind == laser) {
        if (++player_.beamCharge < chargeTicks) {
            cast_laser(weapon);
            return;
        }
        player_.beamCharge = 0;
    }
    if ((weapon.kind == napalm || weapon.kind == cluster) &&
        (effects_.size() + fieldReservations_ >= FieldEffect::capacity ||
         (weapon.kind == napalm && player_.flight.grounded)))
        return;
    if (weapon.id == WeaponId::mine && !drop_mines())
        return;
    if (weapon.kind == laserShot) {
        if (player_.ion.energy < IonKit::laserCost || player_.ion.vortex ||
            player_.ion_core_active())
            return;
        player_.ion.energy -= IonKit::laserCost;
        player_.cooldown[slot] = weapon.cooldownTicks;
        player_.cloakTicks = 0;
        sounds_.ability = true;
        fire_laser_shot(weapon);
        return;
    }
    if (weapon.kind == tripwire) {
        if (player_.ion.energy < IonKit::tripwireCost || player_.ion.vortex ||
            player_.ion_core_active() || !drop_tripwire())
            return;
        player_.ion.energy -= IonKit::tripwireCost;
        player_.cooldown[slot] = weapon.cooldownTicks;
        sounds_.ability = true;
        return;
    }
    if (weapon.kind == vortex)
        return; // Handled on the pre-fire kit path in update_kit().
    player_.cooldown[slot] = weapon.cooldownTicks;
    if (slot) {
        sounds_.ability = true;
        switch (weapon.kind) {
        case jammer:
            jam_airspace();
            return;
        case shieldOvercharge:
            player_.ares.overshield = AresKit::capacity;
            player_.ares.overTicks = AresKit::overDuration;
            return;
        case cloak:
            player_.cloakTicks = 360;
            player_.markedTicks = 0;
            return;
        case dashBoost:
            player_.dashBoostTicks = 600;
            return;
        case conversion:
            player_.conversionTicks = 240;
            return;
        case barrier:
            player_.barrierTicks = 420;
            return;
        case scan:
            player_.scanTicks = 480;
            return;
        case refresh:
            player_.cooldown[1] = player_.cooldown[3] = 0;
            return;
        case bomb:
            return; // Pair committed atomically above.
        case drain:
            shield_lance(weapon);
            return;
        case salvo:
            player_.salvoTicks = 31;
            launch_salvo();
            return;
        default:
            break;
        }
    }
    player_.cloakTicks = 0;
    if ((player_.chassis == Chassis::light || player_.chassis == Chassis::viper) && !slot) {
        player_.leftBarrel = !player_.leftBarrel;
        player_.cooldown[0] = player_.primary_cycle();
    }
    if (slot == 0) {
        if (!player_.infinite_belt())
            --player_.ammo;
        if (pilotGun && pilotGun->burst > 1) {
            if (player_.burstRemaining > 0)
                --player_.burstRemaining;
            else
                player_.burstRemaining = player_.ammo % pilotGun->burst;
        }
        player_.muzzleFlash = std::max(2, std::min(6, weapon.cooldownTicks - 1));
        sounds_.primary = true;
    } else
        sounds_.ability = true;
    if (weapon.kind == laser) {
        cast_laser(weapon);
        return;
    }
    // Trace pilot bullets from the sight so the lowered, right-offset muzzle
    // cannot clip a ledge or corner that the sight clears.
    const auto view = camera();
    const bool pilotScatter = pilotGun && weapon.kind == scatter;
    // AI burst accuracy is tuned for convergence from the physical barrel.
    const bool bot = player_.actor > 0 && size_t(player_.actor) < bots_.size() &&
                     !bots_[player_.actor].humanInput;
    const bool sightLine = pilotScatter || (pilotGun && weapon.kind == ray && !bot);
    Vec3 start = sightLine ? view.eye : muzzle();
    if (weapon.kind == scatter && !pilotGun) {
        const auto origin = raised(player_.feet, frame(player_.chassis).height * .62F);
        start = firing_origin(origin, origin + look(player_.yaw, player_.pitch) * 1.5F, .1F);
    }
    if (weapon.kind == napalm) {
        const auto &air = player_.flight;
        start =
            firing_origin(air.position, air.position - birch::flight_frame(air).up * 1.15F, .25F);
        const auto id = entities_.spawn({start});
        projectiles_.push_back({id,
                                ProjectileKind::heavyRound,
                                start,
                                horizontal(air.velocity) + Vec3{0, -5, 0},
                                ember,
                                weapon.damage,
                                weapon.radius,
                                .56F,
                                420,
                                pilot_,
                                {},
                                napalm,
                                weapon.id,
                                field_source(FieldKind::napalm, start)});
        ++fieldReservations_;
        return;
    }
    const bool dart = open_airspace() && player_.chassis == Chassis::aircraft;
    const bool onFoot = player_.chassis == Chassis::pilot;
    const float range = pilotScatter                      ? buckshotRange
                        : weapon.id == WeaponId::flak     ? ViperKit::range
                        : weapon.kind == scatter          ? vectorRange
                        : weapon.kind == seeker && onFoot ? 720.F
                        : weapon.kind == rocket || weapon.kind == cluster || weapon.kind == seeker
                            ? 480.F
                        : weapon.kind == longbow || (onFoot && player_.selected == 2) ? 800.F
                                                                                      : 640.F;
    const Vec3 sight = normalized(view.target - view.eye);
    const Vec3 axis = dart ? birch::flight_frame(player_.flight).forward
                      : sightLine
                          ? sight
                          : normalized(trace(view.eye, view.eye + sight * range).point - start);
    if (weapon.kind == impactEmp) {
        const auto id = entities_.spawn({start});
        projectiles_.push_back({id,
                                ProjectileKind::heavyRound,
                                start,
                                (axis * 58.F + Vec3{0, 5.F, 0}) * grenadeRangeScale,
                                weapon.color,
                                weapon.damage,
                                weapon.radius,
                                .38F,
                                240,
                                pilot_,
                                {},
                                impactEmp,
                                weapon.id});
        return;
    }
    if (weapon.kind == rocket || weapon.kind == cluster || weapon.kind == seeker) {
        const bool heavy = weapon.kind == cluster;
        const bool guided =
            weapon.kind == seeker || (dart && player_.lockTicks >= Player::lockTime);
        const bool vsGoliath =
            guided && onFoot && std::ranges::any_of(squad_, [&](const auto &entry) {
                return entry.second.entity == player_.lockTarget &&
                       entry.second.player.chassis == Chassis::goliath;
            });
        const auto id = entities_.spawn({start});
        const bool mini = weapon.id == WeaponId::sideWinder;
        const float speed = mini ? 82.F : heavy ? 78.F : guided ? 170.F : 123.F;
        int life = vsGoliath                                      ? 320
                   : basin() && player_.chassis != Chassis::pilot ? 205
                   : guided                                       ? 180
                                                                  : 80;

        projectiles_.push_back({id, heavy ? ProjectileKind::heavyRound : ProjectileKind::rocket,
                                start, axis * speed, weapon.color, weapon.damage, weapon.radius,
                                mini    ? .44F / 3.F
                                : heavy ? .72F
                                        : .44F,
                                life, pilot_, guided ? player_.lockTarget : birch::EntityHandle{},
                                weapon.kind, weapon.id});
        if (heavy) {
            projectiles_.back().pendingField = field_source(FieldKind::cluster, start);
            ++fieldReservations_;
        }
        if (guided) {
            player_.lockTicks = 0;
            player_.lockTarget = {};
        }
        return;
    }
    const Vec3 side = normalized(cross(axis, {0, 1, 0}));
    const Vec3 up = cross(side, axis);
    const bool splitShot = slot == 0 && player_.chassis == Chassis::ion &&
                           player_.focus.phase() > .45F && player_.ion.energy >= IonKit::splitCost;
    if (splitShot) {
        player_.ion.energy -= IonKit::splitCost;
        weapon.damage = 16.F;
    }
    const int count = pilotScatter              ? scatterPellets
                      : weapon.kind == scatter    ? vectorPellets
                      : splitShot               ? 3
                      : player_.infinite_belt() ? 2
                                                : 1;
    // Interceptors and mines consume individual payloads. Vector's ability
    // already specifies its damage per pellet.
    if (pilotScatter)
        weapon.damage /= count;
    for (int i = 0; i < count; ++i) {
        const float angle = static_cast<float>(i) * 2.39996323F;
        Vec3 spread = splitShot ? side * (float(i - 1) * .024F)
                      : i       ? (std::cos(angle) * side + std::sin(angle) * up) *
                                (weapon.radius * std::sqrt(float(i) / (count - 1)))
                          : Vec3{};
        if (weapon.id == WeaponId::minigun) {
            // Uniform area on a disk. At 50 m the mobile cone covers a 2.25 m radius.
            unsigned n = (unsigned(tick_) * 2 + i) ^ (unsigned(player_.actor) * 0x9e3779b9u);
            n = (n ^ (n >> 16)) * 0x7feb352du;
            n = (n ^ (n >> 15)) * 0x846ca68bu;
            n ^= n >> 16;
            const float azimuth = float(n & 65535) * (6.2831853F / 65536.F);
            const float radius =
                std::sqrt(float(n >> 16) / 65536.F) * (player_.ares.deployed ? .036F : .045F);
            spread = (side * std::cos(azimuth) + up * std::sin(azimuth)) * radius;
        }
        const Vec3 direction = normalized(axis + spread);

        constexpr std::array<float, pilotSlots> widths{.040F, .029F, .102F, .058F, .064F,
                                                       0.F,   0.F,   .069F, 0.F,   .026F,
                                                       .034F, 0.F,   .031F, .022F, .046F, .061F};
        constexpr std::array<int, pilotSlots> persistence{4, 3, 10, 5, 6, 0, 0,
                                                          6, 0, 3,  4, 0, 3, 3, 5, 6};
        const bool sunbolt = player_.chassis == Chassis::aircraft;
        tracers_.push_back({start, start + direction * range, weapon.color,
                            onFoot ? persistence[player_.selected] : (slot ? 8 : 5),
                            onFoot    ? widths[player_.selected]
                            : sunbolt ? .20F
                                      : .046F,
                            sunbolt ? 9.F : 0.F});
        auto &round = tracers_.back();
        round.source = pilot_;
        round.payload = weapon;
        if (slot == 0 && !is_aircraft(player_.chassis)) {
            round.localLaunch = !basin();
            if (onFoot)
                round.trail = Trail::pilot;
            else {
                // Keep speed, drag and the swept interval independent of the visible wake.
                switch (player_.chassis) {
                case Chassis::viper:
                    round.trail = Trail::orion;
                    round.span = 20.F;
                    round.width = .16F;
                    break;
                case Chassis::ares:
                    round.trail = Trail::vector;
                    round.span = 4.4F;
                    round.width = .045F;
                    break;
                case Chassis::light:
                    round.trail = Trail::vector;
                    round.span = 3.8F;
                    round.width = .044F;
                    break;
                case Chassis::medium:
                    round.trail = Trail::orion;
                    round.span = 6.F;
                    round.width = .079F;
                    break;
                case Chassis::heavy:
                    round.trail = Trail::sledge;
                    round.span = 9.F;
                    round.width = .135F;
                    break;
                case Chassis::lynx:
                    round.trail = Trail::longbow;
                    round.span = 32.F;
                    round.width = .13F;
                    break;
                case Chassis::ion:
                    round.trail = Trail::orion;
                    round.span = splitShot ? 4.8F : 5.6F;
                    round.width = splitShot ? .054F : .066F;
                    break;
                default:
                    break;
                }
            }
        }
        round.drag = .012F;
        round.drop = weapon.kind == shell              ? .00016F
                     : onFoot && player_.selected != 2 ? .000018F
                                                       : .000012F;
        if (weapon.kind == longbow)
            round.speed = 55.F;
        if (weapon.id == WeaponId::flak) {
            round.speed = ViperKit::flakSpeed;
            round.drag = round.drop = 0.F;
        }
        if (weapon.id == WeaponId::dmr || weapon.id == WeaponId::f303b) {
            round.speed = 72.F;
            round.drag = round.drop = 0.F;
            round.span = Tracer::instantRange;
        }
        round.life = round.flight_ticks(range);
        round.lead = i == 0;
    }
}

void Game::advance_rounds() {
    // Sweep exactly the interval covered by the visible tip this tick. Copy the
    // impact before appending secondary arcs, which may reallocate tracers_.
    const auto count = tracers_.size();
    for (size_t i = 0; i < count; ++i) {
        auto &round = tracers_[i];
        if (!round.source.generation || round.laser())
            continue;
        const auto end = round.tip();
        if (lengthSquared(end - round.previous) < 1.e-9F) {
            round.life = 1;
            continue;
        }
        // Give buckshot a little more room on infantry without enlarging cover or vehicles.
        const float infantryPadding = round.payload.id == WeaponId::model2097 ? .06F : 0.F;
        const float fuse = round.payload.id == WeaponId::flak ? round.payload.radius : 0.F;
        auto contact = trace(round.previous, end, false, 0, round.source, {}, infantryPadding, fuse);
        const auto point = contact.status == birch::HitStatus::clear ? end : contact.point;
        Vec3 caughtAt{};
        if (intercept_vortex(round.previous, point, round.source, round.payload.damage,
                             round.payload.color, &caughtAt)) {
            const auto travel = caughtAt - round.previous;
            round.tail =
                caughtAt - travel * std::min(1.F, round.span / std::max(.00001F, length(travel)));
            round.previous = round.to = caughtAt;
            round.life = 1;
            continue;
        }
        const auto travel = point - round.previous;
        round.tail = point - travel * std::min(1.F, round.span / std::max(.00001F, length(travel)));
        round.previous = point;
        if (contact.status == birch::HitStatus::clear)
            continue;
        round.to = contact.point;
        round.life = 1;
        const auto resolved = round;
        if (!basin())
            impact(resolved, contact);
        else
            for (auto &[actor, slot] : squad_) {
                if (slot.entity != resolved.source)
                    continue;
                exchange(slot);
                impact(resolved, contact);
                exchange(slot);
                break;
            }
    }
}

void Game::impact(const Tracer &round, const birch::PointHit &hit) {
    if (hit.region == fieldContact) {
        burst(hit.point, ice, .8F);
        return;
    }
    const auto &weapon = round.payload;
    if (weapon.id == WeaponId::flak && hit.entity && air_burst(hit.point, weapon, *hit.entity))
        return;
    if (assault_ && hit.entity && assault_hit(*hit.entity, weapon.damage)) return;
    if (hit.entity && damage_mine(*hit.entity, weapon.damage))
        return;
    const Vec3 impact = hit.point - normalized(round.previous - round.tail) * .09F;
    if (weapon.kind == shell || weapon.kind == snare) {
        splash(impact, weapon, hit.entity.value_or(birch::EntityHandle{}), hit.region,
               round.from - hit.point);
        return;
    }
    // Only the resolved contact emits debris. An armored deflection can spark
    // without awarding a hit. Practice plates already have their own feedback.
    if (weapon.id == WeaponId::shotgun && round.lead) {
        burst(impact, weapon.color, 1.65F, hit.entity ? Contact::spall : Contact::fracture);
    } else if (round.trail != Trail::standard && !(gauntlet_ && hit.entity)) {
        const bool rail = weapon.id == WeaponId::dmr || round.trail == Trail::longbow ||
                          round.trail == Trail::charged || round.trail == Trail::beam;
        const float size = weapon.id == WeaponId::dmr ? 1.48F
                           : weapon.id == WeaponId::magnum ? 1.32F
                           : round.trail == Trail::beam ? 2.95F
                           : rail ? (round.trail == Trail::charged ? 3.7F : 2.65F)
                           : round.trail == Trail::orion  ? 1.12F
                           : round.trail == Trail::vector ? .76F
                           : round.trail == Trail::pilot  ? .38F + round.width * 7.F
                                                          : .43F;
        burst(impact, weapon.color, size,
              hit.entity ? (rail ? Contact::spall : Contact::sparks)
                         : (rail ? Contact::fracture : Contact::debris));
    }
    if (weapon.kind == rattler || weapon.id == WeaponId::sunboltGun)
        secondary_splash(impact, weapon, hit.entity.value_or(birch::EntityHandle{}));
    if (!hit.entity) {
        if (round.lead && round.trail == Trail::standard && weapon.id != WeaponId::shotgun)
            burst(impact, weapon.color, .39F);
        return;
    }
    if (gauntlet_ && !drill_) {
        auto plate = std::ranges::find(plates_, *hit.entity);
        if (plate != plates_.end())
            strike_plate(static_cast<size_t>(plate - plates_.begin()));
        return;
    }
    const float distance = length(hit.point - round.from);
    float dealt;
    if (weapon.id == WeaponId::model2097) {
        // The whole pattern resolves on the firing tick. Measure between actors
        // so the near face of the hit box doesn't extend the one-shot range.
        const auto *victim = entities_.get(*hit.entity);
        if (!victim)
            return;
        const float meters = length(victim->position - player_.feet);
        dealt =
            pilot_weapon_damage(weapon.id, weapon.damage * scatterPellets, meters) / scatterPellets;
    } else if (weapon.id == WeaponId::shotgun)
        dealt = weapon.damage * std::clamp((vectorRange - distance) / 23.F, 0.F, 1.F);
    else
        dealt = pilot_weapon_damage(weapon.id, weapon.damage, distance);
    if (dealt <= 0.F)
        return;
    if (!tanks().empty())
        damage_tanks(*hit.entity, weapon.id == WeaponId::chargeRifle ? titan_direct(weapon) : dealt,
                     hit.point);
    if (hit_convoy(*hit.entity, weapon.id == WeaponId::chargeRifle ? titan_direct(weapon) : dealt,
                   weapon.id, hit.region == cockpitRegion && player_.chassis == Chassis::pilot &&
                                  weapon.id != WeaponId::chargeRifle))
        return;
    const auto legHit = [&](Vec3 feet, float height) {
        return hit.point.y < feet.y + height * .45F;
    };
    const bool damagesTitans = can_damage_titan(player_.chassis, weapon.kind);
    for (auto &[actor, slot] : squad_)
        if (slot.entity == *hit.entity) {
            if (damagesTitans || slot.player.chassis == Chassis::pilot) {
                if (weapon.id == WeaponId::model2097 &&
                    legHit(slot.player.feet,
                           slot.motor ? slot.motor->height() : frame(Chassis::pilot).height))
                    dealt *= .5F;
                const float applied = hit_player(
                    slot,
                    slot.player.chassis != Chassis::pilot && weapon.id == WeaponId::chargeRifle
                        ? titan_direct(weapon)
                        : dealt,
                    weapon.kind, true, hit.region, round.from - hit.point, weapon.id);
                if (applied > 0.F && weapon.id == WeaponId::splitterRifle &&
                    weapon.damage >= 20.F && hit.region == cockpitRegion &&
                    player_.chassis == Chassis::ion)
                    player_.ion.energy = std::min(IonKit::maxEnergy, player_.ion.energy + 15);
            }
            return;
        }
    for (auto &t : transports_)
        if (t.active() && t.id == *hit.entity) {
            hit_transport(t, weapon.id == WeaponId::chargeRifle ? titan_direct(weapon) : dealt);
            return;
        }
    auto drone = std::ranges::find(drones_, *hit.entity, &Drone::id);
    if (drone != drones_.end()) {
        damage(*drone, dealt);
        return;
    }
    auto target = std::ranges::find(defenders_, *hit.entity, &Defender::id);
    if (target == defenders_.end() || (!damagesTitans && target->unit != Unit::rifleman))
        return;
    if (weapon.id == WeaponId::model2097 && legHit(target->feet, target->height))
        dealt *= .5F;
    damage(*target,
           target->unit != Unit::rifleman && weapon.id == WeaponId::chargeRifle
               ? titan_direct(weapon)
               : dealt,
           hit.region);
    if (weapon.id == WeaponId::splitterRifle && weapon.damage >= 20.F &&
        hit.region == cockpitRegion && player_.chassis == Chassis::ion)
        player_.ion.energy = std::min(IonKit::maxEnergy, player_.ion.energy + 15);
    if (weapon.kind == siphon) {
        repair_player(24.F);
        tracers_.push_back({center(*target), raised(player_.feet, 1.7F), acid, 14});
    }
    if (weapon.kind == chain) {
        const Vec3 first = center(*target);
        for (Defender &m : defenders_) {
            const Vec3 delta = center(m) - first;
            if (m.id == target->id || m.health <= 0 ||
                (!damagesTitans && m.unit != Unit::rifleman) ||
                lengthSquared(delta) > weapon.radius * weapon.radius ||
                arena_->physics().raycast(first, delta))
                continue;
            damage(m, weapon.damage * .8F);
            tracers_.push_back({first, center(m), ice, 14});
        }
    }
}

Vec3 Game::choose_position(const Defender &d, bool hide, Vec3 target) const {
    Vec3 best = d.feet;
    float score = -1.e6F;
    const auto consider = [&](Vec3 pos) {
        const Vec3 eye = raised(pos, d.height * .76F), delta = target - eye;
        const bool visible = !arena_->physics().raycast(eye, delta);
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
    if (firstLight_) {
        const float lane = d.home.z < -30 ? -54.F : 6.F;
        for (float side : {-3.F, 0.F, 3.F})
            for (float advance : {-9.F, 0.F, 9.F})
                consider({d.home.x + advance, .1F, lane + side});
        return best;
    }
    if (basin()) {
        const auto forward = normalized(horizontal(target - d.home));
        const Vec3 lateral{forward.z, 0, -forward.x};
        for (float offset : {-10.F, 0.F, 10.F}) {
            for (float depth : {-6.F, 9.F, 23.F}) {
                auto pos = d.home + lateral * offset + forward * depth;
                pos.y = arena_->ground(pos.x, pos.z) + .12F;
                auto a = raised(d.feet, d.radius + .6F), b = raised(pos, d.radius + .6F);
                if (Arena::in_bounds(pos, d.radius) &&
                    !arena_->physics().sweep_sphere(a, b, d.radius))
                    consider(pos);
            }
        }
        return best;
    }
    for (auto pos : Arena::positions(0))
        consider(pos);
    return best;
}
void Game::enemy_shot(Defender &d) {
    const Vec3 chest = raised(d.feet, d.height * .74F);
    const Vec3 axis = normalized(d.lockedAim - chest);
    const auto &spec = units[static_cast<size_t>(d.unit)];
    // Both target and physical weapon port must be visible on the release tick.
    const Vec3 port = chest + axis * (d.radius + .18F);
    if (arena_->physics().raycast(chest, port - chest) ||
        arena_->physics().raycast(port, d.lockedAim - port))
        return;
    const auto id = entities_.spawn({port});
    const bool shell = unit_chassis(d.unit) == Chassis::heavy;
    const float speed = shell ? 36.F : (unit_chassis(d.unit) == Chassis::light ? 50.F : 84.F);
    projectiles_.push_back({id, shell ? ProjectileKind::hostileShell : ProjectileKind::pulse, port,
                            axis * speed, shell ? ember : (unit_chassis(d.unit) == Chassis::light ? violet : gold),
                            d.unit == Unit::rifleman ? gruntServiceRifle.shot.damage
                                                     : (shell ? 24.F : 6.F) * titanDamageScale,
                            shell ? 4.7F : 0.F,
                            shell ? .58F : (unit_chassis(d.unit) == Chassis::light ? .28F : .14F),
                            static_cast<int>((spec.range + 23.F) / speed * 60.F)});
    projectiles_.back().source = d.id;
    if (d.unit == Unit::rifleman)
        projectiles_.back().weapon = gruntServiceRifle.shot.id;
    d.muzzleFlash = 5;
    sounds_.incoming = true;
    sounds_.hostilePort = port;
}
void Game::update_defenders() {
    for (auto &d : defenders_) {
        if (d.health <= 0)
            continue;
        d.muzzleFlash = decay(d.muzzleFlash);
        if (d.unit != Unit::rifleman)
            recharge(d.id, d.shields, d.health, d.maxHealth);
        Vec3 target = raised(player_.feet, body_height() * .59F);
        if (!basin() && player_.cloakTicks) {
            d.tactic = Tactic::maneuver;
            d.stateTicks = 22;
            continue;
        }
        if (basin()) {
            float nearest = 85.F * 85.F;
            bool awake = false;
            for (const auto &[actor, slot] : squad_) {
                const auto &p = slot.player;
                const float distance = lengthSquared(d.feet - p.feet);
                if (p.armor <= 0 || p.cloakTicks || distance >= nearest)
                    continue;
                nearest = distance;
                target = raised(
                    p.feet, (slot.motor ? slot.motor->height() : frame(p.chassis).height) * .59F);
                awake = true;
            }
            if (!awake) {
                d.velocity = {};
                d.shield = false;
                d.tactic = Tactic::maneuver;
                d.stateTicks = 22;
                continue;
            }
        }
        d.hitFlash = decay(d.hitFlash);
        d.guard.retarget(d.shield);
        d.guard.advance(stepSeconds);
        d.brace.retarget(d.tactic == Tactic::windup || d.shield);
        d.brace.advance(stepSeconds);
        d.recoil.retarget(d.tactic == Tactic::volley && d.stateTicks <= 3);
        d.recoil.advance(stepSeconds);
        const float empSpeed = d.empSlow ? .7F : 1.F;
        d.empSlow = decay(d.empSlow);
        if (d.stunTicks) {
            --d.stunTicks;
            d.velocity = {};
            continue;
        }
        const auto &spec = units[static_cast<size_t>(d.unit)];
        const Vec3 origin = raised(d.feet, d.height * .74F), delta = target - origin;
        const float range = spec.range + (basin() ? 18.F : 0.F);
        const bool visible =
            lengthSquared(delta) < range * range && !smoke_obscures(origin, delta) &&
            !arena_->physics().raycast(origin, delta);
        const auto begin_move = [&](bool hide) {
            d.destination = choose_position(d, hide, target);
            d.nextPath = 0;
            ++d.maneuvers;
        };
        --d.stateTicks;
        if (d.tactic == Tactic::maneuver) {
            // Reacquiring a target after cover or cloak cannot skip the burst interval.
            if (visible && d.stateTicks <= 0 && tick_ + spec.charge + 1 >= d.nextBurstTick) {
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
            if (visible) {
                if (d.unit == Unit::rifleman && d.salvo == spec.rounds)
                    d.nextBurstTick = tick_ + gruntBurstPeriod;
                enemy_shot(d);
            }
            if (--d.salvo == 0 || !visible) {
                d.tactic = Tactic::recover;
                d.stateTicks = spec.recovery;
                d.shield = unit_chassis(d.unit) == Chassis::heavy;
                begin_move(true);
            } else
                d.stateTicks = unit_chassis(d.unit) == Chassis::light ? 12 : gruntRoundSpacing;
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
                d.waypoint = firstLight_ ? d.destination : arena_->next_waypoint(d.feet, d.destination);
                d.nextPath = 24;
            }
            const auto leg = horizontal(d.waypoint - d.feet);
            float pace = spec.speed * empSpeed;
            // The Lancer spends the first beat of recovery on a short powered
            // sidestep to its chosen firing or cover position.
            if (unit_chassis(d.unit) == Chassis::light && d.tactic == Tactic::recover &&
                d.stateTicks > spec.recovery - 24)
                pace *= 1.8F;
            travel += normalized(leg) * std::min(length(leg), pace * stepSeconds);
        }
        if (basin()) {
            const auto next = d.feet + travel;
            travel.y = arena_->ground(next.x, next.z) + .12F - d.feet.y;
        }
        const Vec3 mid = raised(d.feet, d.radius + (basin() ? .6F : .15F));
        if (lengthSquared(travel) > .000001F &&
            (!basin() || (Arena::in_bounds(d.feet + travel, d.radius) &&
                          lengthSquared(d.feet + travel - d.home) <= 50.F * 50.F)) &&
            !arena_->physics().sweep_sphere(mid, mid + travel, d.radius)) {
            d.feet += travel;
            entities_.setPosition(d.id, d.feet);
        }
        d.velocity = (d.feet - old) / stepSeconds;
        d.stride += length(d.feet - old);
        const auto facing = visible ? delta : (lengthSquared(travel) > .000001F ? travel : delta);
        d.yaw += std::clamp(std::remainder(std::atan2(facing.x, -facing.z) - d.yaw, 6.2831853F),
                            -.052F, .052F);
        if (d.unit != Unit::rifleman)
            d.gait.advance(d.feet, d.yaw, d.height, d.velocity, unit_chassis(d.unit) == Chassis::heavy);
    }
}
Projectile Game::grenade_launch(int slot, bool drop, Vec3 movement) const {
    const auto &weapon = grenades.at(slot);
    const bool smokeRound = slot == Loadout::smokeSlot;
    const auto view = camera();
    const auto start = drop ? raised(player_.feet, .85F) : view.eye;
    const auto aim = normalized(view.target - view.eye);
    const auto velocity = drop ? Vec3{0, -1, 0}
                               : normalized(aim + Vec3{0, .15F, 0}) * (32.F * grenadeRangeScale) +
                                     horizontal(movement) * .35F;
    // EMP has a cleanup timeout only. A missed throw expires without a pulse.
    const int remaining = weapon.kind == pilotEmp ? 600
                          : smokeRound            ? smokeFuseTicks
                          : weapon.kind == sticky ? stickyFuseTicks
                                                  : player_.fragFuse;
    return {{}, ProjectileKind::heavyRound, start, velocity, weapon.color, weapon.damage,
            weapon.radius, .22F, remaining, pilot_, {}, weapon.kind, weapon.id};
}

birch::PointHit Game::grenade_step(Projectile &p) const {
    p.velocity.y -= 22.F * grenadeRangeScale * stepSeconds;
    const auto travel = p.velocity * stepSeconds;
    const auto hit = trace(p.position, p.position + travel, false, p.size * .5F, p.source);
    p.position += travel * hit.fraction;
    return hit;
}

std::vector<Vec3> Game::grenade_arc() const {
    if (player_.throwTicks <= throwRelease || player_.armor <= 0 ||
        player_.chassis != Chassis::pilot)
        return {};
    // Remote views receive Pilot velocity without the host's character motor.
    auto shot = grenade_launch(player_.throwSlot, false, player_.velocity);
    if (shot.effect == frag)
        shot.life -= player_.throwTicks - throwRelease;
    std::vector<Vec3> points;
    const int ticks = std::min(shot.life, 240);
    for (int i = 1; i <= ticks; ++i) {
        const auto hit = grenade_step(shot);
        const bool stop = hit.status != birch::HitStatus::clear || i == ticks;
        if (stop || i % 4 == 0)
            points.push_back(shot.position);
        if (stop)
            break;
    }
    return points;
}

void Game::throw_grenade(int slot, bool drop) {
    const auto &weapon = grenades.at(slot);
    const bool smokeRound = slot == Loadout::smokeSlot;
    if (smokeRound && effects_.size() + fieldReservations_ >= FieldEffect::capacity)
        return;
    auto shot = grenade_launch(slot, drop, motor_->velocity());
    if (shot.effect == frag)
        player_.fragFuse = 0;
    const auto start = shot.position;
    shot.id = entities_.spawn({start});
    projectiles_.push_back(shot);
    if (smokeRound) {
        projectiles_.back().pendingField = field_source(FieldKind::smoke, start);
        ++fieldReservations_;
    }
    player_.cooldown[1] = weapon.cooldownTicks;
    sounds_.ability = true;
}

void Game::advance_grenade(Projectile &p) {
    // Keep the last contact point if the target despawns. Never follow a reused slot.
    if (p.effect == sticky && p.target.generation) {
        if (const auto *target = entities_.get(p.target)) {
            p.position = target->position + p.stickyOffset;
            entities_.setPosition(p.id, p.position);
        } else
            p.target = {};
    } else if (p.effect == pilotEmp || lengthSquared(p.velocity) > 0) {
        const auto hit = grenade_step(p);
        if (p.effect == pilotEmp) {
            if (hit.status == birch::HitStatus::clear && --p.life) {
                entities_.setPosition(p.id, p.position);
                return;
            }
            if (hit.status != birch::HitStatus::clear) {
                const auto direct = hit.entity.value_or(birch::EntityHandle{});
                if (!basin())
                    emp_impact(p.position, empGrenade, direct);
                else
                    for (auto &[actor, slot] : squad_)
                        if (slot.entity == p.source) {
                            exchange(slot);
                            emp_impact(p.position, empGrenade, direct);
                            exchange(slot);
                            break;
                        }
            }
            entities_.destroy(p.id);
            p.life = 0;
            return;
        }
        if (hit.status != birch::HitStatus::clear) {
            const auto normal = hit.voxel ? hit.voxel->normal : -normalized(p.velocity);
            p.position += normal * .006F;
            if (p.effect == sticky) {
                p.velocity = {};
                if (hit.entity)
                    if (const auto *target = entities_.get(*hit.entity)) {
                        p.target = *hit.entity;
                        p.stickyOffset = p.position - target->position;
                    }
            } else {
                const auto inward = normal * dot(p.velocity, normal);
                p.velocity = (p.velocity - inward) * .52F - inward * .35F;
                if (normal.y > .7F && lengthSquared(p.velocity) < 1.F)
                    p.velocity = {};
            }
        }
        entities_.setPosition(p.id, p.position);
    }
    if (--p.life)
        return;
    if (p.pendingField) {
        --fieldReservations_;
        auto &field = *p.pendingField;
        field.start = tick_;
        field.point = p.position;
        field.entity = p.id;
        effects_.push_back(std::move(field));
        return;
    }
    const auto detonate = [&] {
        splash(p.position, p.effect == sticky ? stickyGrenade : pilotGrenade);
        if (player_.chassis != Chassis::pilot || player_.armor <= 0)
            return;
        const auto delta = raised(player_.feet, motor_->height() * .5F) - p.position;
        const float distance = std::max(0.F, length(delta) - frame(Chassis::pilot).radius);
        if (distance < p.radius && !arena_->physics().raycast(p.position, delta) &&
            !blocked_by_barrier(p.position, p.position + delta, pilot_))
            hurt(p.id, p.damage * (1.F - distance / p.radius), 0, -delta);
    };
    if (!basin())
        detonate();
    else
        for (auto &[actor, slot] : squad_)
            if (slot.entity == p.source) {
                exchange(slot);
                detonate();
                exchange(slot);
                break;
            }
    entities_.destroy(p.id);
}

void Game::update_projectiles() {
    for (auto &[actor, slot] : squad_)
        if (slot.player.armor <= 0 && slot.player.throwTicks > throwRelease) {
            slot.player.throwTicks = 0;
            exchange(slot);
            throw_grenade(player_.throwSlot, true);
            exchange(slot);
        }
    constexpr float flareRadius = 12.F;
    for (Projectile &p : projectiles_) {
        if (p.effect == interceptor) {
            advance_interceptor(p);
            continue;
        }
        if (p.effect == frag || p.effect == sticky || p.effect == smoke || p.effect == pilotEmp) {
            advance_grenade(p);
            continue;
        }
        // Resolve all players' inputs before interception so squad order cannot affect a flare.
        const auto intercepts = [&](const Player &jet, birch::EntityHandle owner) {
            if (p.effect == napalm || p.effect == impactEmp ||
                !jet.flareTicks || jet.armor <= 0 || owner == p.source)
                return false;
            const auto delta = jet.flight.position - p.position;
            return lengthSquared(delta) <= flareRadius * flareRadius &&
                   dot(p.velocity, delta) > 0 && !arena_->physics().raycast(p.position, delta);
        };
        if (basin()
                ? std::ranges::any_of(squad_,
                                      [&](const auto &pair) {
                                          return intercepts(pair.second.player, pair.second.entity);
                                      })
                : intercepts(player_, pilot_)) {
            if (p.pendingField)
                --fieldReservations_;
            burst(p.position, ice, .85F);
            entities_.destroy(p.id);
            p.life = 0;
            continue;
        }
        if (p.target.generation)
            guide(p);
        if (p.effect == napalm || p.effect == impactEmp)
            p.velocity.y -= launchGravity * stepSeconds * (p.effect == impactEmp ? grenadeRangeScale : 1.F);
        const Vec3 end = p.position + p.velocity * stepSeconds;
        const bool hostile =
            p.kind == ProjectileKind::pulse || p.kind == ProjectileKind::hostileShell;
        const bool aa = p.weapon == WeaponId::hydra;
        const auto hit = trace(p.position, end, hostile && p.droneTeam < 0, p.size * .5F, p.source,
                               {}, 0.F, aa && p.target.generation ? 2.F : 0.F);
        const Vec3 sweepEnd = hit.status == birch::HitStatus::clear ? end : hit.point;
        if (hit.region == fieldContact) {
            burst(hit.point, ice, 1.3F);
            if (p.pendingField)
                --fieldReservations_;
            entities_.destroy(p.id);
            p.life = 0;
            continue;
        }
        if (p.effect != napalm &&
            intercept_vortex(p.position, sweepEnd, p.source, p.damage, p.color)) {
            if (p.pendingField)
                --fieldReservations_;
            entities_.destroy(p.id);
            p.life = 0;
            continue;
        }
        --p.life;
        if (hit.status == birch::HitStatus::clear && p.life > 0) {
            p.position = end;
            entities_.setPosition(p.id, end);
            continue;
        }
        const Vec3 point = hit.point - normalized(p.velocity) * .025F;
        if (hostile) {
            if (!tanks().empty() && hit.entity)
                damage_tanks(*hit.entity, p.damage, point);
            if (p.droneTeam >= 0 && hit.entity) {
                for (auto &d : drones_)
                    if (d.id == *hit.entity && d.team != p.droneTeam)
                        drone_hit(d, p.damage, p.id, 0);
            }
            if (basin()) {
                for (auto &[actor, slot] : squad_) {
                    if (slot.player.armor <= 0 ||
                        (p.droneTeam >= 0 && p.droneTeam == DominationMatch::team(int(actor))))
                        continue;
                    if (hit.entity == slot.entity && sheltered(slot.player.feet) &&
                        !is_aircraft(slot.player.chassis) &&
                        std::ranges::any_of(drones_,
                                            [&](const Drone &d) { return d.id == p.source; }))
                        continue;
                    if (hit.entity == slot.entity)
                        hurt_member(slot, p.id, p.damage, hit.region, -p.velocity);
                    else if (p.kind == ProjectileKind::hostileShell) {
                        auto diff =
                            raised(slot.player.feet, frame(slot.player.chassis).height * .48F) -
                            point;
                        if (length(diff) < p.radius && !arena_->physics().raycast(point, diff) &&
                            !blocked_by_barrier(point, point + diff, p.source))
                            hurt_member(slot, p.id, p.damage * .55F, 0, -p.velocity);
                    }
                }
            } else if (hit.entity == pilot_)
                hurt(p.id, p.damage, hit.region, -p.velocity);
            else if (p.kind == ProjectileKind::hostileShell) {
                const Vec3 diff =
                    raised(player_.feet, frame(player_.chassis).height * .48F) - point;
                if (length(diff) < p.radius && !arena_->physics().raycast(point, diff) &&
                    !blocked_by_barrier(point, point + diff, p.source))
                    hurt(p.id, p.damage * .55F, 0, -p.velocity);
            }
            if (p.life > 0) {
                burst(point, p.color, p.kind == ProjectileKind::hostileShell ? 2.8F : .29F);
                if (p.kind == ProjectileKind::hostileShell)
                    sounds_.blast = true;
            }
        } else {
            if (p.pendingField) {
                --fieldReservations_;
                if (hit.status != birch::HitStatus::clear) {
                    auto &field = *p.pendingField;
                    field.point = point;
                    field.start = tick_;
                    field.entity = entities_.spawn({point});
                    effects_.push_back(std::move(field));
                    if (!tanks().empty())
                        damage_tanks(hit.entity.value_or(birch::EntityHandle{}), p.damage, point,
                                     p.radius, p.damage);
                    apply_field(effects_.back(), point, p.radius, p.damage, p.weapon);
                    burst(point, ember, p.radius * .55F);
                    sounds_.blast = true;
                }
                p.life = 0;
                entities_.destroy(p.id);
                continue;
            }
            const Weapon payload{"", p.effect, p.color, 0, p.damage, p.radius, p.weapon};
            if (basin()) {
                // Retired deployments cannot deal damage on behalf of a new life.
                for (auto &[actor, slot] : squad_)
                    if (slot.entity == p.source) {
                        exchange(slot);
                        splash(point, payload, hit.entity.value_or(birch::EntityHandle{}),
                               hit.region, -p.velocity);
                        exchange(slot);
                        break;
                    }
            } else
                splash(point, payload, hit.entity.value_or(birch::EntityHandle{}), hit.region);
        }
        p.life = 0;
        entities_.destroy(p.id);
    }
    std::erase_if(projectiles_, [](const Projectile &p) { return p.life == 0; });
}

void Game::update_lurch(const Input &input, Vec3 direction) {
    auto &lurch = player_.lurch;
    const int capacity = frame(player_.chassis).lurchCharges * Lurch::charge;
    lurch.stamina = std::min(capacity, lurch.stamina + 1);
    lurch.active = decay(lurch.active);
    const bool aircraft = player_.chassis == Chassis::aircraft;
    if (!input.lurch || lurch.active || lurch.stamina < Lurch::charge ||
        (aircraft && player_.flight.grounded))
        return;
    lurch.stamina -= Lurch::charge;
    lurch.active = aircraft ? Lurch::boomTicks : Lurch::dashTicks;
    lurch.doubled = player_.dashBoostTicks > 0;
    lurch.direction = lengthSquared(direction) > .01F ? normalized(direction) : look(player_.yaw);
}

void Game::fly(const Input &input) {
    if (player_.empSlow) {
        if (player_.chassis == Chassis::goliath && domination())
            ++player_.orbitPauseTicks;
        player_.flight.velocity = player_.velocity = {};
        return;
    }
    // The stock motion proposal drives pitch, bank, heading and takeoff roll.
    // Each chassis adds its own speed, ceiling and swept hull to this proposal.
    static constexpr birch::FlightTuning tuning{
        4,    22,   9,   22,    .45F,  .36F, .90F, 4,    3,  0,    .45F, .14F, .9F,  2,     2,
        .65F, 1.4F, .8F, .014F, .004F, .04F, 6,    1.4F, 12, 1.8F, 5,    6,    .12F, 1.35F, .82F};
    auto &state = player_.flight;
    const bool heavy = player_.chassis == Chassis::goliath;
    const auto &profile = heavy ? flight::goliath : flight::dart;
    if (heavy && domination()) {
        auto &p = player_;
        const float previous = state.heading;
        state.heading = downtown_heading(p.actor, match_.elapsed - p.orbitPauseTicks);
        state.position = downtown_position(state.heading, p.orbitCenter);
        state.velocity = look(state.heading) * profile.throttle;
        p.feet = state.position - Vec3{0, 1.1F, 0};
        p.velocity = state.velocity;
        flight::side_camera(p, flight::wrap(state.heading - previous));
        entities_.setPosition(pilot_, p.feet);
        return;
    }
    if (heavy)
        flight::orbit_input(player_, input, *arena_);
    else
        update_lurch(input, {});
    // At the same (x,z) a Dart can be above the road, below the truss
    // or over the deck of the Petrel. Only a surface below it can be a runway.
    const auto floor_below = [&](Vec3 position) {
        if (!arena_->fissure())
            return arena_->ground(position.x, position.z);
        const auto hit = arena_->physics().raycast(position, {0, -500.F, 0});
        return hit ? std::max(fissure::seaY, hit->position.y) : fissure::seaY;
    };
    const bool releasing = player_.freeLook && !input.freeLook;
    player_.freeLook = open_airspace() && !player_.orbit && input.freeLook;
    if (player_.orbit || player_.freeLook)
        player_.returningYaw = 0.F;
    else if (releasing) {
        player_.returningYaw = flight::wrap(player_.yaw + input.yawDelta - state.heading);
        player_.pitch =
            std::clamp(state.pitch + input.pitchDelta, -flight::pitch_limit(player_.chassis),
                       flight::pitch_limit(player_.chassis));
    }
    if (player_.returningYaw != 0.F) {
        const float remaining =
            std::abs(player_.returningYaw) < .001F ? 0.F : player_.returningYaw * .82F;
        player_.yaw = flight::wrap(player_.yaw - player_.returningYaw + remaining);
        player_.returningYaw = remaining;
    }
    float speed = std::hypot(state.velocity.x, state.velocity.z);
    if (state.grounded && input.lift < -.5F) {
        player_.airborne = false;
        return;
    }
    if (!state.grounded || input.forward > .1F || input.jump)
        player_.airborne = true;
    if (state.grounded && !player_.airborne)
        return;
    const float lower = open_airspace() ? -Arena::extent : -28.F;
    const auto nose = birch::flight_frame(state).forward;
    // Start the boundary turn early enough for the higher approach speed.
    const Vec3 probe = state.position + nose * std::max(12.F, speed * .72F);
    float bank = -input.right;
    bool followAim = open_airspace() && !player_.orbit && !player_.freeLook && input.right == 0.F;
    if (player_.orbit)
        bank = flight::orbit_bank(player_, speed);
    else if (followAim) {
        const float error = flight::wrap(player_.yaw - player_.returningYaw - state.heading);
        bank = std::clamp(error * 4.F, -1.F, 1.F);
    }
    // The checked waterfront circle runs inside the manual turn buffer.
    // Keep the swept hull and the boundary probe active on approach.
    const float turnMargin = player_.orbit ? 24.F : heavy ? 60.F : 36.F;
    if (!state.grounded &&
        (open_airspace() ? !arena_->inside(probe, turnMargin)
                         : (probe.z < lower + 3.F || probe.z > 44.F || std::abs(probe.x) > 47.F))) {
        if (player_.orbit) {
            flight::leave_orbit(player_);
            player_.orbitBlocked = 90;
        }
        const Vec3 home{0, 0, open_airspace() ? 0.F : (lower + 39.F) * .5F};
        followAim = false;
        const Vec3 dir = home - state.position;
        const float angle = std::remainder(std::atan2(dir.x, -dir.z) - state.heading, 6.2831853F);
        bank = angle >= 0 ? 1.F : -1.F;
    }
    float pitch = state.grounded ? .9F : input.lift * .65F;
    auto handling = tuning;
    if (!state.grounded) {
        if (open_airspace()) {
            handling.bankResponse = heavy ? 1.65F : 4.F;
            handling.bankLimit = heavy ? .42F : 1.F;
            handling.pitchLimit = flight::pitch_limit(player_.chassis);
            handling.pitchResponse = heavy ? 2.F : 7.F;
            // Vertical controls move the selected altitude independently from
            // the Dart's nose. A glance off-axis must never steer the hull.
            if (!heavy)
                pitch = (player_.freeLook ? state.pitch : player_.pitch) / handling.pitchLimit;
            else if (player_.orbit)
                pitch = 0.F;
        }
        handling.yawRate += std::clamp((speed - 20.F) * .033F, 0.F, 1.2F);
        handling.yawRate *= profile.turnScale;
        handling.maxSpeed = 2.F * flight::dart.throttle + 36.F;
    }
    auto next =
        birch::step_flight_motion(state,
                                  {.power = std::clamp(.74F + input.forward * .24F, .35F, 1.F),
                                   .pitch = pitch,
                                   .roll = bank,
                                   .yaw = bank},
                                  handling, stepSeconds);
    if (!next.grounded) {
        // Integrate the throttle separately so a boost never feeds back into
        // itself. Throttling up or down mid-boom smoothly changes its reach.
        const float cruise = frame(player_.chassis).speed;
        const float wanted = cruise + input.forward * (input.forward > 0 ? profile.throttle - cruise
                                                                         : cruise - profile.brake);
        if (state.grounded)
            player_.cruiseSpeed = std::max(speed, 8.F);
        player_.cruiseSpeed = std::lerp(player_.cruiseSpeed, wanted, profile.response);
        speed = player_.cruiseSpeed;
        if (player_.lurch.active) {
            const float t = float(player_.lurch.active - 1) / (Lurch::boomTicks - 1);
            speed += (player_.cruiseSpeed + 36.F) * t * (2.F - t);
        }
        const auto frame = birch::flight_frame(next);
        auto flat = normalized(horizontal(frame.forward));
        const bool landing = input.lift < -.5F;
        const float clearance = profile.deckClearance;
        const float floor = floor_below(state.position);
        // Cruise uses world altitude in Harbor so crossing a pier doesn't
        // tug the aircraft. Sonic boom changes forward speed only.
        const float ceiling =
            open_airspace()
                ? (arena_->fissure() && !heavy ? fissure::fighterCeiling : profile.ceiling)
                : 27.F;
        const float climb = open_airspace() ? profile.climb : 7.F;
        player_.cruiseHeight = std::clamp(player_.cruiseHeight + input.lift * climb * stepSeconds,
                                          clearance - .05F, ceiling);
        float vertical =
            landing ? -std::lerp(2.F, 9.F,
                                 std::clamp((state.position.y - floor - clearance) / 7.F, 0.F, 1.F))
                    : std::clamp((player_.cruiseHeight + (open_airspace() ? 0.F : floor) -
                                  state.position.y) *
                                     1.10F,
                                 -4.4F, open_airspace() ? 24.F : 7.F);
        const bool agile = !heavy && open_airspace();
        if (agile) {
            // The keys command vertical speed directly. Do not chase a stale altitude
            // after reversing or releasing the controls. Ease the last 14 m of landing.
            const float height = state.position.y - floor - clearance;
            const float sink = std::clamp(2.F + height * 2.7F, 2.F, climb);
            vertical = input.lift * (input.lift < 0.F ? sink : climb);
            player_.cruiseHeight = state.position.y;
        }
        next.velocity =
            flat * speed + Vec3{0, std::lerp(state.velocity.y, vertical, agile ? .26F : .075F), 0};
        next.position = state.position + next.velocity * stepSeconds;
        const float deck = floor_below(next.position);
        if (open_airspace()) {
            if (next.position.y > ceiling) {
                next.position.y = ceiling;
                next.velocity.y = std::min(0.F, next.velocity.y);
            }
            // Level the airframe on final approach so a banked wing or
            // pitched tail never digs into the runway before touchdown.
            const float altitude = std::max(0.F, next.position.y - deck);
            const float pitchLimit = std::asin(
                std::clamp((altitude - (heavy ? 2.F : .5F)) / (heavy ? 9.F : 3.F), 0.F, 1.F));
            const float bankLimit = std::asin(
                std::clamp((altitude - (heavy ? 1.3F : .5F)) / profile.wingClearance, 0.F, 1.F));
            next.pitch = std::clamp(next.pitch, -pitchLimit, pitchLimit);
            next.bank = std::clamp(next.bank, -bankLimit, bankLimit);
        }
        if (landing && next.position.y <= deck + clearance &&
            (open_airspace() ? arena_->inside(next.position, profile.wingClearance)
                             : Arena::on_deck(next.position, 4.F))) {
            next.position.y = deck + clearance + .02F;
            next.grounded = true;
            next.velocity = {};
            next.bank = next.pitch = 0;
            player_.airborne = false;
            player_.lurch.active = 0;
            player_.cruiseHeight = 10.F;
        }
        if (!next.grounded && next.position.y < deck + clearance) {
            next.position.y = deck + clearance;
            next.velocity.y = 0;
        }
    } else {
        next.position.y = floor_below(next.position) + profile.deckClearance + .02F;
        next.velocity.y = 0;
    }
    const bool outside = open_airspace() ? !arena_->inside(next.position, profile.wingClearance)
                                         : next.position.z < lower || next.position.z > 49.F ||
                                               std::abs(next.position.x) > 53.F;
    const bool impact = !outside && flight::blocked(*arena_, state, next, heavy);
    if (open_airspace() && impact) {
        // Stop at the last clear pose. Skyshield intercepts weapons, not terrain.
        entities_.changeHealth(pilot_, -player_.armor);
        resolve_damage(true);
        return;
    }
    if (outside || impact) {
        followAim = false;
        if (player_.orbit) {
            flight::leave_orbit(player_);
            player_.orbitBlocked = 90;
        }
        // The test deck uses the original deflection over the takeoff apron.
        // Harbor must validate even in-place turns beside tall surfaces.
        if (basin())
            next = state;
        else
            next.position = state.position;
        if (!state.grounded) {
            // Reject the entire failed pose. Try a separate swept turn in
            // place so the larger hull cannot rotate through nearby walls.
            next.heading = state.heading + (bank >= 0 ? 1.F : -1.F) * .075F;
            if (basin() && flight::blocked(*arena_, state, next, heavy)) {
                next.heading = state.heading - (next.heading - state.heading);
                if (flight::blocked(*arena_, state, next, heavy))
                    next.heading = state.heading;
            }
            next.velocity = birch::flight_frame(next).forward * std::max(8.F, speed * .92F);
        } else {
            next.velocity = {};
            player_.airborne = false;
        }
    }
    const float turn = flight::wrap(next.heading - state.heading);
    const float previousBearing = player_.orbit ? flight::orbit_bearing(player_) : 0.F;
    state = next;
    // Test the whole wingspan on the current course about a second ahead.
    // Only the actual movement sweep above can destroy the aircraft.
    if (state.grounded)
        player_.collisionWarning = false;
    else if (basin() && tick_ % 6 == 0) {
        auto ahead = state;
        ahead.position += state.velocity * 1.25F;
        ahead.position.y =
            std::max(ahead.position.y, floor_below(ahead.position) + profile.deckClearance);
        player_.collisionWarning = flight::blocked(*arena_, state, ahead, heavy);
    }
    if (player_.orbit) {
        flight::side_camera(player_,
                            flight::wrap(flight::orbit_bearing(player_) - previousBearing));
    } else if (!followAim) {
        player_.yaw = flight::wrap(player_.yaw + turn);
    }
    player_.velocity = state.velocity;
    player_.feet = state.position - Vec3{0, 1.1F, 0};
    player_.thrust.retarget(!state.grounded || player_.airborne);
    player_.thrust.advance(stepSeconds);
    entities_.setPosition(pilot_, player_.feet);
}
float Game::body_height() const {
    return motor_ ? motor_->height() : frame(player_.chassis).height;
}
std::optional<Game::GrapplePose> Game::grapple_pose(birch::EntityHandle target) const {
    if (!entities_.alive(target))
        return {};
    for (const auto &[actor, slot] : squad_) {
        const auto &p = slot.player;
        if (slot.entity == target && p.armor > 0 && p.chassis != Chassis::pilot &&
            !is_aircraft(p.chassis))
            return GrapplePose{p.feet, p.hullYaw, frame(p.chassis).height,
                               frame(p.chassis).radius, p.velocity};
    }
    for (const auto &d : defenders_)
        if (d.id == target && d.health > 0 && d.unit != Unit::rifleman)
            return GrapplePose{d.feet, d.yaw, d.height, d.radius, d.velocity};
    return {};
}

void Game::follow_titan(Hook &hook) const {
    if (!hook.active || !hook.titan.generation)
        return;
    const auto pose = grapple_pose(hook.titan);
    if (!pose) {
        hook.active = 0;
        return;
    }
    const auto local = hook.localAnchor;
    hook.anchor = raised(pose->feet, local.y) + screen_right(pose->yaw) * local.x +
                  look(pose->yaw) * local.z;
}

// The winch only pulls along the line. Keep sideways momentum for swings,
// allow the pilot to pump a turn, and carry speed through a manual release.
void Game::grapple(const Input &in, Vec3 steering) {
    auto &hook = player_.hook;
    hook.cooldown = decay(hook.cooldown);
    const Vec3 chest = player_.feet + Vec3{0, 1.12F - .48F * player_.traversal.stance, 0};
    if (hook.active && (in.grapple || in.jump)) {
        hook.active = 0;
        return;
    }
    if (!hook.active && in.grapple && hook.charges()) {
        const auto view = camera();
        const auto ray = normalized(view.target - view.eye) * 46.F;
        const auto hit = trace(view.eye, view.eye + ray, false, 0, pilot_);
        const auto pose = hit.entity ? grapple_pose(*hit.entity) : std::nullopt;
        Vec3 anchor;
        if (pose) {
            anchor = hit.point;
        } else {
            // Preserve terrain grapples past non-grappleable actors.
            const auto surface = arena_->physics().raycast(view.eye, ray);
            if (!surface)
                return;
            anchor = surface->position + surface->normal * .08F;
        }
        const auto delta = anchor - chest;
        if (lengthSquared(delta) < 3.F * 3.F || lengthSquared(delta) > 46.F * 46.F ||
            arena_->physics().raycast(chest, delta))
            return;
        hook.latch(anchor, length(delta), tick_);
        if (pose) {
            hook.titan = *hit.entity;
            const auto offset = anchor - pose->feet;
            hook.localAnchor = {dot(offset, screen_right(pose->yaw)), offset.y,
                                dot(offset, look(pose->yaw))};
        }
        burst(anchor, ice, .31F);
        if (motor_->grounded())
            motor_->add_impulse({0, 5.6F, 0});
    }
    follow_titan(hook);
    if (!hook.active)
        return;
    const Vec3 delta = hook.anchor - chest;
    const float distance = length(delta);
    if (--hook.active == 0 || distance > 49.F ||
        arena_->physics().raycast(chest, delta)) {
        hook.active = 0;
        return;
    }
    if (distance < 2.3F) {
        hook.active = 0;
        if (hook.titan.generation)
            begin_ride(hook.titan);
        return;
    }
    const Vec3 line = delta / distance, v = motor_->velocity();
    // Reel in slack. At the far side of the swing tension removes outward
    // motion only. Turning past the anchor no longer cuts the line.
    hook.ropeLength = std::min(hook.ropeLength, distance + .12F);
    auto next = pilot::tether_velocity(v, steering, line, hook.ropeLength - distance);
    // Forward input toward a high anchor should build a rising arc.
    // Leave a stronger gravity component for low anchors and dives.
    next.y += (gravity_scale(*arena_, motor_->position()) * launchGravity - 8.F +
               7.F * std::clamp(line.y * 3.F, 0.F, 1.F)) *
              stepSeconds;
    if (lengthSquared(next) > 27.F * 27.F)
        next = normalized(next) * 27.F;
    apply_impulse(*motor_, next - v);
}
bool Game::begin_ride(birch::EntityHandle titan) {
    if (player_.ridingLift || DominationMatch::grunt(player_.actor))
        return false;
    for (const auto &[id, slot] : squad_) {
        const auto &other = slot.player;
        if (other.armor > 0 && other.hook.titan == titan &&
            (other.hook.climbing || other.hook.riding))
            return false;
    }
    player_.hook.titan = titan;
    player_.hook.climbing = true;
    player_.hook.active = 0;
    return true;
}

bool Game::land_on_titan(Vec3 from, Vec3 to) {
    if (to.y >= from.y)
        return false;
    // Only a downward crossing of the roof counts. Test the pilot's position
    // at contact so a fast diagonal swing cannot catch the side of a walker.
    const auto crosses = [&](Vec3 feet, float height, float radius) {
        const float roof = feet.y + height;
        if (from.y < roof || to.y > roof)
            return false;
        const Vec3 contact = from + (to - from) * ((from.y - roof) / (from.y - to.y));
        return lengthSquared(horizontal(contact - feet)) <= radius * radius;
    };
    for (const auto &[id, slot] : squad_) {
        const auto &p = slot.player;
        if (p.armor <= 0 || p.chassis == Chassis::pilot || is_aircraft(p.chassis))
            continue;
        const auto &spec = frame(p.chassis);
        if (crosses(p.feet, spec.height, spec.radius) && begin_ride(slot.entity))
            return true;
    }
    for (const auto &d : defenders_)
        if (d.health > 0 && d.unit != Unit::rifleman && crosses(d.feet, d.height, d.radius) &&
            begin_ride(d.id))
            return true;
    return false;
}

bool Game::ride_titan(const Input &input, birch::MotorMovementGuard limits) {
    auto &p = player_;
    auto &hook = p.hook;
    const auto pose = grapple_pose(hook.titan);
    const auto detach = [&] {
        hook.riding = hook.climbing = false;
        hook.titan = {};
        p.traversal.momentum = true;
    };
    if (!pose || input.jump || input.grapple) {
        detach();
        if (input.jump) {
            const Vec3 launch = look(p.yaw) * 5.F + Vec3{0, 8.F, 0};
            apply_impulse(*motor_, launch);
        }
        return false;
    }
    // Sweep the pilot up the hull instead of snapping the camera through cover.
    const Vec3 seat =
        raised(pose->feet, pose->height * .96F) - look(pose->yaw) * (pose->radius * .66F);
    Vec3 delta = seat - motor_->position();
    // Stay outside the torso until the pilot clears the shoulders.
    const bool ascending = hook.climbing && delta.y > .45F;
    if (ascending) {
        const auto radial = horizontal(motor_->position() - pose->feet);
        const auto away = lengthSquared(radial) > .001F ? normalized(radial) : look(pose->yaw);
        delta = raised(pose->feet, pose->height) + away * (pose->radius + .45F) -
                motor_->position();
    }
    constexpr float climb = 24.F * stepSeconds;
    const bool reached = !ascending && lengthSquared(delta) <= climb * climb;
    const auto next =
        hook.climbing && !reached ? motor_->position() + normalized(delta) * climb : seat;
    const float maxGap = hook.climbing ? 12.F : 3.F;
    if (lengthSquared(delta) > maxGap * maxGap ||
        !limits.allows(limits.context, motor_->position(), next, frame(Chassis::pilot).radius) ||
        !motor_->carry_to(next)) {
        detach();
        return false;
    }
    if (reached) {
        hook.climbing = false;
        hook.riding = true;
    }
    p.traversal = {};
    p.jetTicks = 0;
    apply_impulse(*motor_, pose->velocity);
    return true;
}

void Game::move_pilot(const Input &in, Vec3 direction, birch::MotorMovementGuard limits) {
    auto &motion = player_.traversal;
    auto &hook = player_.hook;
    const bool attachedBefore = hook.active != 0;
    const bool mounted = hook.riding || hook.climbing;
    if (mounted)
        hook.cooldown = decay(hook.cooldown);
    else
        grapple(in, direction);
    if ((hook.climbing || hook.riding) && ride_titan(in, limits))
        return;
    const auto velocity = motor_->velocity();
    const auto flat = horizontal(velocity);
    const float speed = length(flat);
    const float base = frame(Chassis::pilot).speed;
    const bool grounded = motor_->grounded();
    bool jump = in.jump && !mounted;
    const bool requested = motion.request_slide(grounded, in.slide, in.slideHeld);
    const bool slide = requested || (grounded && motion.jumpBuffer > 0);
    const bool wasSliding = motor_->sliding();
    if (grounded || hook.active)
        motion.momentum = false;
    else if (attachedBefore)
        motion.momentum = true;
    if (grounded) {
        jump |= motion.jumpBuffer > 0;
        motion.jumpBuffer = 0;
    } else if (hook.active || motion.wallSide) {
        motion.jumpBuffer = 0;
    } else {
        // A lip can disappear before touchdown. Give that press back to the
        // kit when the reservation expires rather than swallowing it.
        const bool expired = motion.jumpBuffer == 1;
        jump |= expired;
        motion.jumpBuffer = decay(motion.jumpBuffer);
        // Reserve a near-floor press for the ground jump. A normal midair
        // press, including a grapple release, still vectors the kit immediately.
        if (jump && !expired && !attachedBefore && velocity.y < 0.F &&
            (in.slideHeld || motion.slideBuffer)) {
            constexpr float window = 4 * stepSeconds;
            const auto floor =
                arena_->physics().raycast(motor_->position() + Vec3{0, .05F, 0},
                                          flat * window + Vec3{0, velocity.y * window - .10F, 0});
            if (floor && floor->normal.y >= .71F) {
                motion.jumpBuffer = 4;
                jump = false;
            }
        }
    }
    birch::MotorMedium medium;
    medium.gravity_scale = gravity_scale(*arena_, motor_->position());
    bool sprint = in.sprint;
    if (sprint)
        medium.speed_scale = 1.565F;
    if (grounded) {
        motion.wallSpent = false;
        motion.chargedNormal = {};
        motion.airJumpUsed = false;
        motion.wallTicks = 0;
        motion.wallSide = 0;
    }
    if (!motor_->sliding())
        direction *= std::min(1.F, player_.infantry_gun().handling);
    const float sprintSpeed = base * 1.565F;
    const bool braking = dot(flat, direction) < -.45F * speed;
    medium.slide_allowed = !hook.active && !braking;
    medium.catch_slide = medium.slide_allowed && slide &&
                         (motion.landed || speed > sprintSpeed + .08F) &&
                         speed >= sprintSpeed * .68F;
    if (grounded && (slide || wasSliding))
        pilot::grade_response(medium, flat, motor_->ground_normal(), motion.slideTicks);
    const bool mayRun = !hook.active && !grounded && !motion.low && in.forward > .30F &&
                        speed > (motion.wallSide ? 3.1F : 3.8F);
    int side = 0;
    Vec3 normal{};
    float plane{};
    if (mayRun) {
        const auto right = screen_right(player_.yaw);
        const Vec3 chest = player_.feet + Vec3{0, 1.F, 0};
        for (int sign : {-1, 1}) {
            // A look adjustment should not pull an attached pilot off a wall.
            const bool attached = sign == motion.wallSide;
            const auto lateral =
                attached ? -motion.wallNormal * 1.10F : right * static_cast<float>(sign) * .93F;
            const auto hit = arena_->physics().raycast(chest, lateral);
            if (!hit || std::abs(hit->normal.y) > .12F ||
                dot(hit->normal, normalized(lateral)) > -.62F)
                continue;
            // Long, vertical contact is required. A bollard edge cannot sustain a run.
            if (!attached) {
                const auto next = arena_->physics().raycast(
                    chest + normalized(flat) * .64F + Vec3{0, .17F, 0}, lateral);
                if (!next || dot(next->normal, hit->normal) < .96F)
                    continue;
            }
            const float contactPlane = dot(hit->normal, hit->position);
            if (motion.wallSpent && dot(motion.wallNormal, hit->normal) > .55F &&
                std::abs(motion.wallPlane - contactPlane) < .45F)
                continue;
            side = sign;
            normal = hit->normal;
            plane = contactPlane;
            break;
        }
    }
    // Bridge a short gap only after a confirmed run. Releasing forward,
    // jumping or steering away still releases immediately. Missing samples
    // never start a run or grant another jump.
    if (!side && mayRun && motion.wallSide && motion.wallTicks >= 3 && motion.wallGap < 5 &&
        dot(screen_right(player_.yaw) * float(motion.wallSide), motion.wallNormal) < -.48F &&
        dot(motion.wallNormal, player_.feet) - motion.wallPlane < 1.15F) {
        side = motion.wallSide;
        normal = motion.wallNormal;
        plane = motion.wallPlane;
        ++motion.wallGap;
    } else
        motion.wallGap = 0;
    if (grounded || side || hook.active) {
        motion.glideTicks = 0;
        motion.diveTicks = 0;
    }
    auto detach = [&](Vec3 surface, bool push) {
        const float outward = push ? 6.45F : 2.75F;
        Vec3 impulse = surface * std::max(0.F, outward - dot(flat, surface));
        if (push)
            impulse.y = 7.25F - velocity.y;
        apply_impulse(*motor_, impulse);
        // Steer the exit like a grapple release so forward input keeps the speed we built.
        motion.momentum = true;
        if (push)
            jump = false;
    };
    if (motion.wallSide && (!side || side != motion.wallSide || motion.wallTicks >= 86)) {
        detach(motion.wallNormal, jump);
        motion.wallSide = 0;
        motion.wallSpent = true;
        side = 0;
    }
    if (side) {
        if (!motion.wallSide) {
            motion.wallSpent = false;
            motion.wallSpeed = std::max(speed, sprintSpeed);
            motion.wallTicks = 0;
        }
        motion.momentum = false;
        motion.jumpBuffer = 0;
        motion.wallSide = side;
        motion.wallNormal = normal;
        motion.wallPlane = plane;
        ++motion.wallTicks;
        auto tangent = normalized(flat - normal * dot(flat, normal));
        if (dot(tangent, look(player_.yaw)) < .22F || dot(normal, look(player_.yaw)) > .85F) {
            detach(normal, jump);
            motion.wallSpent = true;
            motion.wallSide = 0;
        } else if (jump) {
            player_.jetTicks = 10;
            detach(normal, true);
            motion.wallSide = 0;
            motion.wallSpent = true;
            jump = false;
        } else {
            constexpr float wallCruise = 16.F, wallAcceleration = 6.F;
            motion.wallSpeed +=
                std::clamp(wallCruise - motion.wallSpeed, 0.F, wallAcceleration * stepSeconds);
            // Wall grip is separate from the speed along the surface.
            const Vec3 wish = (tangent - normal * .13F) * motion.wallSpeed;
            direction = normalized(wish);
            medium.speed_scale = length(wish) / base;
            sprint = false;
            const float descend = -.16F - static_cast<float>(motion.wallTicks) * .008F;
            const float grip = velocity.y < descend ? .28F : .14F;
            motor_->add_impulse(
                {0,
                 (descend - velocity.y) * grip + medium.gravity_scale * launchGravity * stepSeconds,
                 0});
        }
    }
    // Three consecutive attached ticks constitute a landing. Keep the plane
    // through probe dropouts; only a different confirmed wall or floor rearms it.
    if (motion.wallSide && motion.wallTicks == 3 &&
        (dot(motion.chargedNormal, normal) < .96F ||
         std::abs(motion.chargedPlane - plane) > .45F)) {
        motion.airJumpUsed = false;
        motion.chargedNormal = normal;
        motion.chargedPlane = plane;
    }
    // Let Birch consume a normal jump during ledge grace, and buffer a
    // fresh press before landing when the free-air charge is spent.
    if (grounded)
        motion.ledgeTicks = jump ? 0 : 5;
    else if (motion.ledgeTicks)
        --motion.ledgeTicks;
    if (jump && !grounded && (gauntlet_ || (!motion.ledgeTicks && !motion.airJumpUsed))) {
        if (!motion.airJumpUsed) {
            // A second press fires a brief directional jump-kit burst while
            // gravity continues acting. Preserve existing horizontal momentum.
            auto boost = Vec3{0, std::max(0.F, 8.2F - motor_->velocity().y), 0};
            if (!gauntlet_ && lengthSquared(direction) > .001F) {
                const auto wish = normalized(direction);
                const auto vectored = flat + wish * std::clamp(13.F - dot(flat, wish), 0.F, 7.5F);
                const float limit = std::max(27.F, speed);
                boost +=
                    (length(vectored) > limit ? normalized(vectored) * limit : vectored) - flat;
            }
            apply_impulse(*motor_, boost);
            motion.airJumpUsed = true;
            motion.glideTicks = pilotBoostTicks;
            player_.jetTicks = pilotBoostTicks;
        }
        jump = false;
    }
    if (jump)
        motion.ledgeTicks = 0;
    player_.jetFuel = motion.airJumpUsed ? 0 : Player::jetCapacity;
    if (!gauntlet_ && player_.jetTicks && !motion.wallSide)
        medium.speed_scale = 13.F / base;
    if (hook.active)
        direction = {};
    else if (motion.momentum && !grounded && !motion.wallSide) {
        const Vec3 current = horizontal(motor_->velocity());
        const float target = base * medium.speed_scale;
        if (length(current) > target && dot(direction, current) >= -.45F * length(current)) {
            motor_->add_impulse(pilot::steer(current, direction, target) - current);
            direction = {}; // Skip the ordinary air target, which would brake the surplus.
        }
    }
    if (!hook.active && !grounded && !motion.wallSide && motion.glideTicks > 0) {
        // Brief jump-kit thrust strictly below gravity so gravity keeps acting
        // during the boost and takes over completely the tick it ends.
        motor_->add_impulse({0, pilotBoostAccel * stepSeconds, 0});
        --motion.glideTicks;
    }
    motion.diveTicks = 0;
    // Only a grounded press toggles stance. Held input still buffers a landing slide.
    if (!grounded || hook.active || jump || sprint || wasSliding || medium.catch_slide)
        motion.crouched = false;
    else if (in.slide)
        motion.crouched = !motion.crouched;
    motor_->fixed_step(
        {.direction = direction, .jump_pressed = jump, .sprint = sprint, .slide_pressed = slide,
         .crouch_held = motion.crouched},
        stepSeconds, limits, medium);
    if (!mounted && !grounded && !in.jump && !in.grapple &&
        land_on_titan(player_.feet, motor_->position()) && ride_titan(in, limits))
        return;
    motion.landed = !grounded && motor_->grounded();
    if (!motor_->grounded() && (wasSliding || (medium.catch_slide && jump)))
        motion.momentum = true;
    if (motor_->grounded()) {
        motion.wallSide = 0;
        motion.glideTicks = 0;
    }
    motion.low = motor_->lowered();
    motion.sliding = motor_->sliding() && motor_->grounded();
    motion.slideTicks = motion.sliding ? motion.slideTicks + 1 : 0;
    motion.slidePose = std::clamp(motion.slidePose + (motion.sliding ? .20F : -.16F), 0.F, 1.F);
    // Lean into open space while the contact marker stays on the wall side.
    motion.lean = std::lerp(motion.lean, -static_cast<float>(motion.wallSide) * .115F, .16F);
    if (std::abs(motion.lean) < .001F)
        motion.lean = 0;
    // A low collision shape sets the maximum eye height immediately; rise eases
    // only after standing clearance is accepted by the stock motor.
    motion.stance = motion.low ? 1.F : std::lerp(motion.stance, 0.F, .20F);
}
// Walk on and off at each stop, then ride the shared car in the protected
// shaft. Host motor positions are replicated like ordinary player movement.
bool Game::ride_lift() {
    using namespace city_layout;
    auto &p = player_;
    const float side = p.feet.x > 0 ? 1.F : -1.F;
    const bool office = hq::at_station_lift(p.feet.z);
    const Lift canal(match_.elapsed, side);
    const hq::Car express(match_.elapsed, side);
    const int time = office ? express.time : canal.time;
    const int board = office ? hq::Car::board : Lift::dwell - Lift::transfer;
    const int exit = office ? hq::Car::exit : Lift::transfer;
    const int transfer = office ? hq::Car::transfer : Lift::transfer;
    const float height = office ? express.height() : canal.height();
    const float cabin = side * (office ? hq::carX : shaftX);
    if (!p.ridingLift) {
        const float width = office ? hq::opening - .55F : halfCab - .35F;
        if (time != board || std::abs(p.feet.z - (office ? hq::z : shaft_z(side))) > width ||
            std::abs(p.feet.y - height) > .45F)
            return false;
        const float offset = office     ? hq::door - std::abs(p.feet.x)
                             : canal.up ? std::abs(p.feet.x) - lowerDoor
                                        : upperDoor - std::abs(p.feet.x);
        if (offset < 0 || offset > padDepth)
            return false;
        p.ridingLift = true;
        p.liftStart = p.feet;
        p.traversal = {};
        p.hook.active = 0;
    }
    const float direction = !office && canal.up ? 1.F : -1.F;
    Vec3 feet{cabin, height + .08F, p.liftStart.z};
    if (time <= exit) {
        const float t = std::max(0.F, 1.F - float(exit - time) / transfer);
        feet.x += side * direction * (halfCab + padDepth + 1.F) * t;
    } else if (time < board + transfer) {
        const float t = float(time - board) / transfer;
        feet.x = std::lerp(p.liftStart.x, cabin, t);
    }
    if (!motor_->teleport(feet)) {
        if (!motor_->teleport(p.liftStart))
            throw std::runtime_error("lift lost its landing");
        p.ridingLift = false;
    } else if (time == exit) {
        p.ridingLift = false;
    }
    p.feet = motor_->position();
    p.velocity = {};
    p.airborne = false;
    p.hullYaw = p.yaw;
    entities_.setPosition(pilot_, p.feet);
    return true;
}

// Ground actors board from stationary pads at departure (with a brief grace window
// while the car is still overlapping the station pad) and ease smoothly onto the
// platform core. Sweep the actual motor on every leg so a rider can never clip
// through solid geometry or get dropped midair.
bool Game::ride_fissure_transport() {
    using namespace fissure;
    auto &p = player_;
    const auto release = [&] {
        p.ridingLift = false;
        p.liftCar = -1;
    };
    if (p.armor <= 0 || p.parked) {
        release();
        return false;
    }
    const int tick = match_.elapsed;
    if (!p.ridingLift) {
        for (int index = 0; index < 6; ++index) {
            const bool incline = index < 4;
            Vec3 station;
            if (incline) {
                const Incline rail(tick, index);
                const bool leaveMid =
                    rail.phase >= Incline::dwell - 1 && rail.phase <= Incline::dwell + 24;
                const bool leaveDest = rail.phase >= Incline::leg + Incline::dwell - 1 &&
                                       rail.phase <= Incline::leg + Incline::dwell + 24;
                if (!leaveMid && !leaveDest)
                    continue;
                station = rail.position();
            } else {
                const Cage cage(tick, index - 4);
                if (cage.time < Cage::dwell - 1 || cage.time > Cage::dwell + 24)
                    continue;
                station = cage.position();
            }
            const auto delta = p.feet - station;
            const float pad = incline ? Incline::halfPad : Cage::halfPad;
            if (delta.y < -.6F || delta.y > 1.8F || std::abs(delta.x) > pad ||
                std::abs(delta.z) > pad)
                continue;
            p.liftOffset = {std::clamp(delta.x, -pad + .2F, pad - .2F), .14F,
                            std::clamp(delta.z, -pad + .2F, pad - .2F)};
            p.liftCar = index;
            p.ridingLift = true;
            p.traversal = {};
            p.hook.active = 0;
            break;
        }
        if (!p.ridingLift)
            return false;
    }
    const bool incline = p.liftCar < 4;
    const float limit = incline ? 2.8F : 2.2F;
    auto pull = [limit](float v) {
        const float target = std::clamp(v, -limit, limit);
        return v + std::clamp(target - v, -.28F, .28F);
    };
    p.liftOffset.x = pull(p.liftOffset.x);
    p.liftOffset.z = pull(p.liftOffset.z);

    Vec3 car;
    bool arrived = false;
    if (incline) {
        const Incline rail(tick, p.liftCar);
        car = rail.position();
        arrived = rail.phase == 0 || rail.phase == Incline::leg;
    } else {
        const Cage cage(tick, p.liftCar - 4);
        car = cage.position();
        arrived = cage.time == 0;
    }
    if (!motor_->carry_to(car + p.liftOffset)) {
        // Fall back toward the center of the moving platform before ever dropping a rider.
        const Vec3 center = raised(car, .14F);
        if (!motor_->carry_to(center)) {
            release();
            return false;
        }
        p.liftOffset = {0.F, .14F, 0.F};
    }
    if (arrived)
        release();
    p.feet = motor_->position();
    p.velocity = {};
    p.airborne = false;
    p.hullYaw = p.yaw;
    entities_.setPosition(pilot_, p.feet);
    return true;
}

// Update each shared body just once per tick. Descending cars move before
// all rider sweeps, ascending cars after the last passenger has moved.
void Game::sync_olympus_hoists(bool rising) {
    for (int i = 0; i < 2; ++i) {
        const olympus::Car previous(tick_ - 1, i), car(tick_, i);
        if ((car.deck.y > previous.deck.y) == rising)
            (*hoists_)[i].sync(arena_->physics(), car);
    }
}
bool Game::ride_olympus_hoist() {
    auto &p = player_;
    // Carry out of the old position before raising a floor, and lower it
    // before sweeping a passenger down. Otherwise the floor blocks its own rider.
    bool carried = false;
    for (int i = 0; i < 2; ++i) {
        const olympus::Car previous(tick_ - 1, i), car(tick_, i);
        const bool rising = car.deck.y > previous.deck.y;
        if (!p.ridingLift && car.time >= olympus::dwell) {
            const auto delta = p.feet - previous.deck;
            const bool plate = car.time < olympus::dwell + olympus::transfer &&
                               std::abs(delta.x) <= 5 && delta.z >= 8 && delta.z <= 16;
            const bool aboard =
                std::abs(delta.x) < olympus::halfWidth && std::abs(delta.z) <= olympus::halfLength;
            const bool standing = motor_->grounded() && std::abs(delta.y) < .3F;
            const bool overtaken = rising && delta.y >= 0 && p.feet.y <= car.deck.y;
            if ((standing && (plate || aboard)) || (aboard && overtaken)) {
                p.ridingLift = true;
                p.liftCar = i;
                p.liftOffset = {std::clamp(delta.x, -6.4F, 6.4F), .08F,
                                plate ? delta.z : std::clamp(delta.z, -6.7F, 6.7F)};
                p.traversal = {};
                p.hook.active = 0;
            }
        }
        if (p.ridingLift && p.liftCar == i) {
            const int remain = (olympus::leg - car.time) % olympus::leg;
            auto offset = p.liftOffset;
            // A plate rider transfers across the sill. A walk-on rider stays
            // inside the cage during both transfers and is free at the stop.
            if (offset.z >= olympus::halfLength) {
                offset.z *= 1.F - std::clamp(float(std::min(remain, olympus::travel - remain)) /
                                                 olympus::transfer,
                                             0.F, 1.F);
            }
            carried = motor_->carry_to(car.deck + offset);
            if (!carried || !remain) {
                p.ridingLift = false;
                p.liftCar = -1;
            }
        }
    }
    if (!carried)
        return false;
    p.feet = motor_->position();
    p.velocity = {};
    p.airborne = false;
    p.hullYaw = p.yaw;
    entities_.setPosition(pilot_, p.feet);
    return true;
}

void Game::move_player(const Input &input) {
    if (arena_->olympus() && ride_olympus_hoist())
        return;
    if (arena_->fissure() && !is_aircraft(player_.chassis) && ride_fissure_transport())
        return;
    if (arena_->downtown() && player_.chassis == Chassis::pilot && ride_lift())
        return;
    if (is_aircraft(player_.chassis)) {
        fly(input);
        return;
    }
    if (player_.jetTicks)
        --player_.jetTicks;
    const auto &spec = frame(player_.chassis);
    const birch::MotorMovementGuard limits{
        this, [](void *ctx, Vec3 from, Vec3 to, float radius) {
            const auto &g = *static_cast<Game *>(ctx);
            // Opponents occupy space. Permit sliding away, jumping over a
            // pilot or escaping a contact that began on a moving platform.
            if (g.assault_ && (to.x!=from.x || to.z!=from.z)) {
                for (const auto &[id,s] : g.squad_) {
                    const auto &body=s.player;
                    if (body.armor<=0 || !body.actor || id==std::uint64_t(g.player_.actor) ||
                        g.player_.friendly(body) ||
                        (g.player_.chassis != Chassis::pilot && body.chassis == Chassis::pilot))
                        continue;
                    const auto offset=to-body.feet;
                    if (std::abs(offset.x)>3 || std::abs(offset.z)>3 ||
                        offset.y>=s.motor->height() || offset.y<=-g.motor_->height()) continue;
                    const float extent=radius+frame(body.chassis).radius;
                    const float gap=lengthSquared(horizontal(offset));
                    if(gap<extent*extent && gap<lengthSquared(horizontal(from-body.feet)))
                        return false;
                }
            }
            // The motor stops at the sill until the car boards the pilot.
            if (g.arena_->downtown() && ((to.y < city_layout::roof - .1F &&
                                          city_layout::Lift::in_shaft(to.x, to.z, radius)) ||
                                         city_layout::hq::in_shaft(to.x, to.y, to.z, radius)))
                return false;
            if (g.firstLight_)
                return g.arena_->inside(to, radius) && g.firstLight_->allows(to, radius);
            if (g.arena_->olympus() || g.superflat())
                return g.arena_->inside(to, radius);
            if (g.basin())
                return g.arena_->fissure() ? fissure::in_bounds(to, radius, false)
                       : g.arena_->eden()
                           ? std::max(std::abs(to.x), std::abs(to.z)) < eden::groundLimit - radius
                           : g.arena_->inside(to, radius);
            // Ground travel stays on the campus slab. The flight volume extends past it.
            if (g.firing_range())
                return std::abs(to.x) < 124.F - radius && to.z > -163.F + radius &&
                       to.z < 50.F - radius;
            if (g.gauntlet_)
                return std::abs(to.x - course::origin) < 52.F && to.z < course::deck.front().z &&
                       to.z > course::deck.back().z;
            return Arena::on_deck(to, radius) && to.z > -31.F + radius + .3F;
        }};
    Vec3 direction = look(player_.yaw) * input.forward + screen_right(player_.yaw) * input.right;
    if (lengthSquared(direction) > 1.F)
        direction = normalized(direction);
    if (player_.chassis == Chassis::pilot)
        move_pilot(input, direction, limits);
    else {
        const bool ionLaser = player_.ion_core_active();
        if (!ionLaser)
            update_lurch(input, direction);
        const auto &drive = walker_drive(player_.chassis);
        if (!ionLaser && input.jump && motor_->grounded() && !player_.jumpPrep)
            player_.jumpPrep = drive.braceTicks;
        const bool launch =
            !ionLaser && player_.jumpPrep && --player_.jumpPrep == 0 && motor_->grounded();
        birch::MotorMedium medium;
        medium.gravity_scale = gravity_scale(*arena_, motor_->position());
        if (ionLaser)
            medium.speed_scale = .60F;
        else if (input.sprint)
            medium.speed_scale = walkerRunScale;
        if (motor_->grounded()) {
            player_.jetFuel = std::min(Player::jetCapacity, player_.jetFuel + fuelPerTick);
        } else if (input.lift > .5F && player_.jetFuel >= fuelPerTick) {
            // Preserve the initial jump. Sustain a low climb for up to a second,
            // or spend the same fuel braking a fall. The motor applies gravity next.
            const float target =
                drive.jetClimb + medium.gravity_scale * launchGravity * stepSeconds;
            motor_->add_impulse({0, std::clamp(target - motor_->velocity().y, 0.F, 1.12F), 0});
            medium.speed_scale = 2.F;
            player_.jetFuel -= fuelPerTick;
            player_.jetTicks = 2;
        } else {
            cushion_fall(*motor_, *arena_, walkerFall);
        }
        const float speedScale = player_.minigun_ready() ? AresKit::spunSpeedScale : 1.F;
        medium.speed_scale *= speedScale;
        if (const auto &dash = player_.lurch; dash.active) {
            // Lock the burst to the initial direction, then shed the extra speed
            // before handing control back. Leave lift, contacts and gates to the motor.
            const float t = float(dash.active - 1) / (Lurch::dashTicks - 1);
            const Vec3 normal = direction * spec.speed * medium.speed_scale;
            const Vec3 target = lerp(normal, dash.direction * (36.F * speedScale), t * (2.F - t)) *
                                (dash.doubled ? 2.F : 1.F);
            motor_->add_impulse(target - horizontal(motor_->velocity()));
            direction = normalized(target);
            medium.speed_scale = length(target) / spec.speed;
        }
        if (player_.empSlow)
            medium.speed_scale *= .7F;
        motor_->fixed_step({direction, launch, input.sprint}, stepSeconds, limits, medium);
    }
    const bool touchdown = player_.airborne && motor_->grounded();
    player_.airborne = !motor_->grounded();
    const Vec3 feet = motor_->position();
    const float previousStride = player_.stride;
    player_.stride += length(horizontal(feet - player_.feet));
    player_.velocity = (feet - player_.feet) / stepSeconds;
    player_.feet = feet;
    // Point the legs into a strafe while the torso and camera keep tracking aim.
    float facing = player_.yaw;
    if (player_.chassis != Chassis::pilot && !player_.airborne) {
        const float side = dot(player_.velocity, screen_right(player_.yaw));
        const float forward = dot(player_.velocity, look(player_.yaw));
        const float angle = std::atan2(input.forward < 0 ? side : -side, std::abs(forward));
        const float blend = std::min(1.F, std::hypot(side, forward) / spec.speed);
        facing += std::clamp(angle, -1.15F, 1.15F) * blend;
    }
    const float turn = player_.chassis == Chassis::heavy ? .058F : .085F;
    player_.hullYaw +=
        std::clamp(std::remainder(facing - player_.hullYaw, 6.2831853F), -turn, turn);
    if (player_.airborne || touchdown)
        player_.gait = {};
    sounds_.footfall = player_.chassis != Chassis::pilot &&
                       player_.gait.advance(feet, player_.hullYaw, spec.height, player_.velocity,
                                            player_.chassis == Chassis::heavy, spec.speed);
    if (player_.airborne)
        sounds_.footfall = false;
    else {
        player_.jetTicks = 0;
        if (player_.chassis == Chassis::pilot)
            sounds_.footfall = !player_.traversal.sliding &&
                               int(previousStride / 2.05F) != int(player_.stride / 2.05F);
        sounds_.footfall |= touchdown;
    }
    entities_.setPosition(pilot_, feet);
    if (touchdown)
        crush(true);
}
#include "first_light.inc"

void Game::step(const Input &input, int deployment) {
    if (arena_->breakers())
        return step_breakers(input, deployment);
    if (firstLight_)
        return step_first_light(input);
    if (assault_) {
        if (phase_ != Phase::active && input.restart) {
            assault_.reset();
            restart(Chassis::pilot);
            return;
        }
        auto &local = squad_.at(match_.local);
        local.input = input;
        local.deployment = input.callDrop ? deployment : -1;
        local.idle = 0;
        return step_assault();
    }
    sounds_ = {};
    if (campaign_shot()) {
        auto &flight = shift_;
        if (input.jump && flight.ticks < SecondShift::hit)
            flight.ticks = SecondShift::hit - 1;
        ++flight.ticks;
        if (flight.ticks == SecondShift::launch)
            sounds_.incoming = true;
        if (flight.ticks == SecondShift::hit || flight.ticks == SecondShift::impact)
            sounds_.blast = true;
        if (flight.ticks >= SecondShift::bay && flight.ticks < SecondShift::plunge) {
            if (input.interact && flight.boarded < 0) {
                flight.boarded = flight.ticks;
                sounds_.ability = true;
            } else if (input.jump && flight.boarding() >= 1 && flight.jumped < 0) {
                flight.jumped = flight.ticks;
            }
        }
        if (flight.ticks == SecondShift::end) {
            if (flight.jumped < 0) {
                flight = SecondShift{SecondShift::hit};
                sounds_.blast = true;
            } else {
                entities_.destroy(pilot_);
                reset_player(Chassis::medium, SecondShift::landing);
                launch_convoy(1);
                sounds_.advance = true;
            }
        }
        return;
    }
    if (input.restart) {
        restart(player_.chassis);
        return;
    }
    if (phase_ != Phase::active) {
        if (phase_ == Phase::defeat && player_.chassis == Chassis::pilot &&
            player_.defeatTicks < DamageBearing::lifetime)
            ++player_.defeatTicks;
        // Finish the destruction while the solo result screen is open.
        if (!deaths_.empty())
            age_effects();
        return;
    }
    ++tick_;
    const Vec3 previousFeet = player_.feet;
    age_effects();
    if (input.convoy && (superflat() || firing_range() || (gauntlet_ && score_.started < 0)))
        toggle_convoy();
    if (firing_range()) {
        step_heroes();
        if (input.interact && !rangeHeld_ && player_.chassis == Chassis::pilot)
            range_interact();
        rangeHeld_ = input.interact;
    }
    if (arena_->olympus())
        sync_olympus_hoists(false);
    if (firing_range() && player_.chassis == Chassis::pilot && !player_.throwTicks &&
        (bombDrill_.lift || (input.interact && bombDrill_.available() &&
                            bombDrill_.near_site(player_.feet)))) {
        // Leave locomotion and look live. The pilot needs both hands on the controller.
        Input work = input;
        work.fire = work.focus = work.melee = work.grenade = work.smoke = work.grapple = false;
        work.reload = false;
        work.weapon = -1;
        work.ability = {};
        player_.queuedShotTick = -1;
        player_.burstRemaining = player_.beamCharge = 0;
        advance_player(work);
    } else
        advance_player(input);
    if (arena_->olympus())
        sync_olympus_hoists(true);
    finish_combat();
    if (firing_range())
        step_demolition(input.interact);
    if (arena_->olympus()) {
        for (int k = 0; k < DominationMatch::flagCount; ++k)
            match_.flags[k].step(in_capture_ring(player_, k) ? 5 : 0, 0);
    }
    if (arena_->olympus() && player_.feet.y < -80.F) {
        entities_.destroy(pilot_);
        reset_player(Chassis::pilot, shift_.ticks < 0 ? Arena::olympus_spawn() : SecondShift::landing);
    }
    if (gauntlet_ && drill_ && player_.feet.y < course::fallLimit)
        phase_ = Phase::defeat;
    else if (gauntlet_ && !drill_)
        time_course(previousFeet);
    else if (player_.armor <= 0.F)
        phase_ = Phase::defeat;
    else if (firing_range())
        step_firing_range();
    animate_player();
    entities_.drainFacts(facts_);
}
void Player::select_pilot_weapon(int weapon) {
    if (chassis != Chassis::pilot || weapon < 0 || weapon >= pilotSlots || weapon == selected)
        return;
    queuedShotTick = -1;
    burstRemaining = 0;
    clips[selected] = ammo;
    previousWeapon = selected;
    muzzleFlash = 0;
    selected = weapon;
    ammo = clips[selected];
    reloadTicks = 0;
    equipTicks = pilot_gun(selected).equip;
}

void Game::advance_player(const Input &input) {
    player_.crunch = decay(player_.crunch);
    player_.meleePose = decay(player_.meleePose);
    player_.meleeCooldown = decay(player_.meleeCooldown);
    player_.muzzleFlash = decay(player_.muzzleFlash);
    player_.breakFlash = decay(player_.breakFlash);
    const auto maximum = frame(player_.chassis).armor;
    if (player_.chassis != Chassis::pilot)
        recharge(pilot_, player_.shields, player_.armor, maximum, is_aircraft(player_.chassis),
                 frame(player_.chassis).shield);
    else if ((basin() || arena_->olympus() || firstLight_) && !DominationMatch::grunt(player_.actor)) {
        if (player_.shields.delay)
            --player_.shields.delay;
        else if (player_.armor < maximum &&
                 !(team_match() && hero(player_.actor) == Hero::doc &&
                   ability(player_.actor).activeUntil > tick_))
            repair_player(maximum / 600.F);
    }
    tick_abilities(player_);
    const bool heroPilot = hero_mode() && player_.chassis == Chassis::pilot &&
                           player_.actor <= DominationMatch::seats;
    if (heroPilot)
        use_hero(input);
    const bool torch = heroPilot && hero(player_.actor) == Hero::pyro &&
                       ability(player_.actor).activeUntil > tick_;
    if (player_.chassis != Chassis::pilot) {
        update_kit(input);
        if (player_.actionLockTick == tick_) {
            player_.velocity = {};
            if (player_.ares.transition) {
                player_.empSlow = decay(player_.empSlow);
                player_.damageFlash = decay(player_.damageFlash);
                player_.aimKick *= player_.recoil_retention();
                player_.aimDrift *= .86F;
                return;
            }
            if (player_.reloadTicks && !--player_.reloadTicks)
                player_.ammo = magazine();
            return;
        }
    }
    // Resolve the selected sight before applying this tick's look and tracking inputs.
    if (input.weapon >= 0 && ((player_.chassis == Chassis::lynx && input.weapon < 2) ||
                              (player_.chassis == Chassis::goliath && input.weapon < 3)))
        player_.selected = input.weapon;
    const bool onFoot = player_.chassis == Chassis::pilot;
    if (onFoot) {
        if (input.pilotLook)
            input.pilotLook->apply(player_);
        else
            flight::predict_look(player_, input.yawDelta, input.pitchDelta, false, open_airspace())
                .apply(player_);
    } else {
        player_.yaw = flight::walker_yaw(player_, input.yawDelta);
        player_.pitch = open_airspace()
                            ? flight::look_pitch(player_, input.pitchDelta, input.freeLook)
                            : flight::ground_pitch(player_.pitch, input.pitchDelta, false);
    }
    if (input.toggleCamera && is_aircraft(player_.chassis))
        player_.firstPerson = !player_.firstPerson;
    if (!torch)
        player_.select_pilot_weapon(input.weapon);
    player_.focus.retarget(!torch && input.focus && player_.can_focus());
    player_.focus.advance(stepSeconds);
    // Let the side sight settle before the impact even at 6x. The shot
    // has already left along the pre-kick view and never follows the sight.
    if (!onFoot) {
        const bool settling = player_.chassis == Chassis::goliath &&
                              player_.colossusCooldown > Player::colossusCycle - 14;
        player_.aimKick *= player_.recoil_retention();
        player_.aimDrift *= settling ? .66F : .86F;
    }
    update_systems(input);
    if (player_.ares.deployed) {
        player_.velocity = {};
        player_.hullYaw = player_.ares.anchor;
    } else {
        move_player(input);
    }
    player_.empSlow = decay(player_.empSlow);
    player_.damageFlash = decay(player_.damageFlash);
    if (player_.reloadTicks && --player_.reloadTicks == 0)
        player_.ammo = magazine();
    if (input.reload && !torch)
        reload();
    player_.equipTicks = decay(player_.equipTicks);
    if (!basin())
        perform_attacks(input);
}

// Return whether an accepted attack should kick the sight this tick.
bool Game::resolve_attacks(const Input &input) {
    if (player_.throwTicks) {
        // Pause at the cocked pose while cooking. The fuse runs through the forward swing.
        const bool hold = player_.throwTicks == throwReady && player_.fragFuse && input.grenadeHeld;
        if (!hold)
            --player_.throwTicks;
        if (player_.fragFuse == 1) {
            player_.throwTicks = 0;
            throw_grenade(Loadout::fragSlot, true);
        } else if (player_.throwTicks == throwRelease)
            throw_grenade(player_.throwSlot, false);
        else if (player_.fragFuse)
            --player_.fragFuse;
        if (!player_.throwTicks)
            player_.throwSlot = Loadout::fragSlot;
        return false;
    }
    if (player_.actionLockTick == tick_ || player_.targeting ||
        (arena_->downtown() && player_.ridingLift &&
         city_layout::hq::at_station_lift(player_.feet.z)))
        return false;
    close_combat(input);
    if (player_.ion_core_active()) {
        if (player_.ion_laser_firing())
            fire_laser_core();
        return false;
    }
    const bool onFoot = player_.chassis == Chassis::pilot;
    if (open_airspace())
        update_locks(input);
    const bool firePressed = input.fire && !player_.triggerHeld;
    player_.triggerHeld = input.fire;
    if (player_.chassis == Chassis::ion && player_.ion.vortex) {
        if (firePressed)
            release_vortex();
        return false;
    }
    const auto *gun = onFoot ? &player_.infantry_gun() : nullptr;
    if ((input.grenade || input.smoke) && onFoot && !gauntlet_ &&
        !DominationMatch::grunt(player_.actor) && !player_.cooldown[1] &&
        player_.armor > 0 && !player_.meleePose) {
        const int slot = !input.grenade ? Loadout::smokeSlot
                         : team_match() ? match_.roster.at(player_.actor).current.ordnance
                                        : input.grenadeSlot;
        const bool smokeRound = slot == Loadout::smokeSlot;
        if (smokeRound && effects_.size() + fieldReservations_ >= FieldEffect::capacity)
            return false;
        player_.cloakTicks = 0;
        player_.beamCharge = 0;
        player_.burstRemaining = 0;
        player_.queuedShotTick = -1;
        if (team_match())
            pilotSpawns_.at(player_.actor).fired = true;
        player_.throwTicks = throwDuration;
        player_.throwSlot = slot;
        if (slot == Loadout::fragSlot)
            player_.fragFuse = fragFuseTicks - 1;
        return false;
    }
    // Accept one slightly early click. The host still fires on the exact cycle,
    // and holding the trigger cannot repeat the shot or bank another click.
    const int buffer = gun ? gun->triggerBufferTicks : 0;
    const bool burstRail = gun && gun->burst > 1;
    if (buffer && firePressed && !player_.reloadTicks && !player_.equipTicks &&
        !player_.burstRemaining && player_.ammo && player_.cooldown[0] > 0 &&
        player_.cooldown[0] <= buffer)
        player_.queuedShotTick = tick_ + player_.cooldown[0];
    const bool queuedShot = buffer && player_.queuedShotTick == tick_;
    const bool semi = gun && gun->semiAuto;
    const bool continuingBurst =
        (gun && gun->shot.id == WeaponId::gruntServiceRifle && player_.ammo > 0 &&
         player_.ammo < gun->magazine) ||
        (burstRail && player_.burstRemaining > 0 && player_.ammo > 0);
    if (!input.fire || player_.equipTicks || player_.reloadTicks ||
        player_.selected != chargeRifleSlot)
        player_.beamCharge = 0;
    if ((continuingBurst || queuedShot || (input.fire && (!semi || firePressed))) &&
        !player_.equipTicks) {
        if (!player_.escalated)
            fire(0);
        else if (!player_.cooldown[0] && !player_.reloadTicks) {
            // One shot costs 600 rate units. Carry excess across tick boundaries.
            do {
                fire(0);
                player_.rateRemainder -= 600;
                player_.cooldown[0] = 0;
            } while (player_.rateRemainder >= 0 && player_.ammo);
            player_.cooldown[0] = std::max(1, player_.primary_cycle());
        }
    }
    if (player_.ammo == 0)
        reload();
    if (!onFoot && !player_.critical) {
        if (player_.salvoTicks % 6 == 1)
            launch_salvo();
        if (input.ability[0] && !player_.salvoTicks)
            fire(1);
        if (player_.chassis == Chassis::medium && input.ability[2])
            fire(3);
    }
    return sounds_.primary || (!onFoot && sounds_.ability && (input.ability[0] || player_.salvoTicks) &&
                               player_.chassis != Chassis::goliath);
}

void Game::perform_attacks(const Input &input) {
    // Launch through the view the pilot just aimed. Recover only the outstanding
    // recoil, even on a rejected shot, then add the new impulse for the next view.
    if (hero_mode() && player_.chassis == Chassis::pilot && player_.actor <= DominationMatch::seats &&
        hero(player_.actor) == Hero::pyro && ability(player_.actor).activeUntil > tick_) {
        if (input.fire)
            fire_flame();
        player_.triggerHeld = input.fire;
        return;
    }
    const bool kicked = resolve_attacks(input);
    const bool onFoot = player_.chassis == Chassis::pilot;
    if (onFoot) {
        player_.aimKick *= player_.recoil_retention();
        player_.aimDrift *= .86F;
    }
    if (kicked) {
        const auto *gun = onFoot ? &player_.infantry_gun() : nullptr;
        constexpr std::array<float, deploymentCount> titanImpulse{.016F, .027F, .038F,  .010F, 0.F,
                                                                  0.F,   .062F, .0024F, .020F, .027F};
        // A magnified view turns a small angular kick into a large screen jump.
        // Keep a firm shoulder impulse while bracing the sight as it seats.
        const float baseImpulse =
            player_.chassis == Chassis::goliath ? std::array{.002F, .019F, .047F}[player_.selected]
            : gun                               ? gun->recoil.impulse *
                        std::lerp(1.F, .80F / std::sqrt(gun->magnification), player_.pilot_ads())
            : sounds_.ability ? .046F
                              : titanImpulse[static_cast<size_t>(player_.chassis)];
        // Scale the limits too so sustained fire keeps the same reduction as the first shot.
        const float scale = onFoot ? 1.F : titanRecoilScale;
        const float impulse = baseImpulse * scale;
        const float ceiling =
            onFoot ? std::min(.135F, flight::ground_pitch_limit(open_airspace()) - player_.pitch)
                   : .135F * scale;
        player_.aimKick = std::min(ceiling, player_.aimKick + impulse);
        if (!gun || (gun->shot.id != WeaponId::dmr && gun->shot.id != WeaponId::magnum &&
                     gun->burst <= 1))
            player_.aimDrift = std::clamp(
                player_.aimDrift + (++player_.shotIndex % 3 == 0 ? -.22F : .14F) * impulse,
                -.027F * scale, .027F * scale);
    }
}
void Game::titan_death(Vec3 feet, float yaw, Chassis chassis, bool hostile,
                       birch::EntityHandle id) {
    unsigned seed =
        (id.index * 2654435761U) ^ (id.generation * 19349663U) ^ (unsigned(tick_) * 73856093U);
    seed = (seed ^ (seed >> 16)) * 0x7feb352dU;
    if (deaths_.size() >= TitanDeath::capacity)
        deaths_.erase(deaths_.begin());
    deaths_.push_back({feet, yaw, chassis, hostile,
                       is_aircraft(chassis) || (seed & 0x80000000u) != 0 ||
                           feet.y - arena_->ground(feet.x, feet.z) > 45,
                       seed});
}
void Game::age_effects() {
    for (auto &d : deaths_)
        ++d.age;
    std::erase_if(deaths_, [](const TitanDeath &d) { return d.age >= d.duration(); });
    for (auto &burst : bursts_)
        --burst.life;
    for (auto &tracer : tracers_) {
        ++tracer.age;
        if (tracer.trail != Trail::beam)
            tracer.localLaunch = false;
        --tracer.life;
    }
    std::erase_if(bursts_, [](const Burst &b) { return b.life == 0; });
    std::erase_if(tracers_, [](const Tracer &t) { return t.life == 0; });
}
void Game::finish_combat() {
    advance_rounds();
    update_fields();
    if (!gauntlet_)
        update_defenders();
    update_projectiles();
    // Resolve lethal hits before cargo can clear the ramp on this tick.
    step_convoys();
    std::erase_if(defenders_, [this](const Defender &m) {
        if (m.health > 0.F)
            return false;
        if (basin())
            reinforcements_.push_back({m.unit, m.home, tick_ + 60 * 90});
        entities_.destroy(m.id);
        if (m.unit == Unit::rifleman) {
            burst(center(m), ember, .55F);
            sounds_.blast = true;
        } else
            titan_death(m.feet, m.yaw, unit_chassis(m.unit),
                        true, m.id);
        ++kills_;
        return true;
    });
    // A target may have moved or died after its pilot's movement turn.
    follow_titan(player_.hook);
    for (auto &[id, slot] : squad_)
        follow_titan(slot.player.hook);
}
void Game::animate_player() {
    if (!is_aircraft(player_.chassis)) {
        const float speed = length(horizontal(player_.velocity));
        player_.thrust.retarget(player_.jetTicks || speed > frame(player_.chassis).speed * 1.35F);
        player_.thrust.advance(stepSeconds);
    }
    player_.kick.retarget(sounds_.primary || sounds_.ability);
    player_.kick.advance(stepSeconds);
    player_.impact.retarget(player_.damageFlash > 6 || sounds_.footfall);
    player_.impact.advance(stepSeconds);
}

// Borrow exactly one deployment for the existing movement and firing code.
// Shared effects, enemies and physics stay in this Game and advance once per tick.
void Game::exchange(SquadMember &slot) {
    std::swap(player_, slot.player);
    std::swap(pilot_, slot.entity);
    std::swap(motor_, slot.motor);
    std::swap(sounds_, slot.cues);
}
std::optional<HitKind> Game::hurt_member(SquadMember &slot, birch::EntityHandle source,
                                         float amount, unsigned region, Vec3 incoming, bool pulse) {
    if (lengthSquared(incoming) < .0001F)
        if (const auto *attacker = entities_.get(source))
            incoming = attacker->position - slot.player.feet;
    exchange(slot);
    const auto result = hurt(source, amount, region, incoming, pulse);
    exchange(slot);
    return result;
}
void Game::populate_basin() {
    if (arena_->roam()) {
        if (arena_->eden()) {
            for (float s : {-1.F, 1.F})
                for (float z : {-288.F, 0.F, 288.F}) {
                    spawn_unit(Unit::rifleman,
                               {s * (z == 0 ? 110.F : 170.F), eden::grade(110, z), z}, 42);
                    spawn_unit(Unit::lancer, {s * (z == 0 ? 116.F : 176.F), eden::grade(116, z), z},
                               60);
                }
            populate_drones();
            return;
        }
        // Keep the player entries clear. Populate the road grid, not the old waterfront.
        for (int x = -2; x <= 2; ++x)
            for (int z = -2; z <= 2; ++z) {
                if (x == -2 || (!x && !z))
                    continue;
                const Vec3 p{float(x) * city_layout::spacing, 0, float(z) * city_layout::spacing};
                spawn_unit(Unit::rifleman, p + Vec3{4, 0, 0}, 42);
                spawn_unit((x + z) % 2 ? Unit::lancer : Unit::bulwark, p, 64);
            }
        populate_drones();
        return;
    }
    constexpr int edge = Arena::grid / 2;
    for (int x = -edge; x <= edge; ++x)
        for (int z = -edge; z <= edge; ++z) {
            const auto center = Arena::outpost(x, z);
            spawn_unit(Unit::rifleman, center + Vec3{-10, 0, 10}, 30);
            spawn_unit(Unit::rifleman, center + Vec3{10, 0, 10}, 42);
            spawn_unit(Unit::rifleman, center + Vec3{7, 0, -10}, 54);
            spawn_unit((x + z) % 2 ? Unit::bulwark : Unit::lancer, center, 58);
            if ((x - z) % 3 == 0)
                spawn_unit(Unit::bulwark, center + Vec3{-12, 0, -9}, 85);
        }
    populate_drones();
}

void Game::add_member(std::uint64_t id) {
    auto &slot = squad_.at(id);
    exchange(slot);
    if (entities_.alive(pilot_))
        entities_.destroy(pilot_);
    const float offset = std::array{0.F, -6.F, 6.F, -12.F, 12.F}.at(slot.pad);
    const int points = player_.points;
    auto name = std::move(player_.callsign);
    reset_player(static_cast<Chassis>(slot.deployment), arena_->eden() ? Vec3{-254, 28.12F, offset}
                                                        : arena_->roam()
                                                            ? home_pad(1 + int(slot.pad) * 2)
                                                            : Vec3{offset, .12F, 32.F});
    if (arena_->roam()) {
        player_.yaw = player_.hullYaw = flight::halfPi;
        if (is_aircraft(player_.chassis)) {
            auto &p = player_;
            p.flight.position = {-235.F, 254.F, float(slot.pad) * 30.F};
            p.feet = p.flight.position - Vec3{0, 1.1F, 0};
            p.cruiseHeight = p.flight.position.y;
            p.flight.heading = p.yaw;
            p.airborne = true;
            p.flight.grounded = false;
            p.cruiseSpeed = p.chassis == Chassis::aircraft ? 54.F : flight::goliath.throttle;
            p.velocity = p.flight.velocity = look(p.yaw) * p.cruiseSpeed;
            entities_.setPosition(pilot_, p.feet);
        }
    }
    player_.points = points;
    player_.harborOwner = id;
    player_.callsign = std::move(name);
    sounds_ = {};
    slot.deployment = -1;
    exchange(slot);
}
void Game::remove_member(std::uint64_t id) {
    retire_roam(id);
    entities_.destroy(squad_.at(id).entity);
    squad_.erase(id);
}
#include "city_combat.inc"
#include "domination.inc"
#include "demolition.inc"
#include "assault.inc"
#include "pilot_heroes.inc"
void Game::reset_lane(campus::Lane lane) {
    if (lane == campus::Lane::heavy && drill_)
        toggle_convoy();
    for (size_t i = 0; i < rangeTargets_.size(); ++i)
        if (rangeTargets_[i].lane == lane)
            spawn_range_target(i);
}

void Game::deploy(Chassis chassis) {
    gauntlet_ = false;
    if (!firing_range() || rangeTargets_.empty()) {
        restart(chassis);
        return;
    }
    abilities_[0].activeUntil = 0;
    // Retire outgoing fire before refreshing targets. Preserve the other lanes.
    for (const auto &shot : projectiles_)
        if (entities_.alive(shot.id))
            entities_.destroy(shot.id);
    projectiles_.clear();
    if (entities_.alive(pilot_))
        entities_.destroy(pilot_);
    bombDrill_.lift = bombDrill_.hold = 0;
    reset_player(chassis, chassis == Chassis::pilot ? campus::arrival : campus::pad);
    phase_ = Phase::active;
    reset_lane(activeLane_);
}

void Game::range_interact() {
    const auto nearControl = [&](Vec3 pos) {
        return lengthSquared(player_.feet - pos) < 2.1F * 2.1F;
    };
    for (const auto &bay : campus::bays)
        if (nearControl(bay.console())) {
            deploy(bay.chassis);
            return;
        }
    for (const auto &station : campus::stations) {
        const bool motion =
            station.lane == campus::Lane::traverse && player_.feet.x > station.x + .8F;
        if (!nearControl(station.button(motion)))
            continue;
        activeLane_ = station.lane;
        if (motion)
            railRunning_ = !railRunning_;
        else
            reset_lane(activeLane_);
        return;
    }
}

static float rail_position(Vec3 home, int tick) {
    return -48.F + 10.F * std::sin(tick * (2.F * std::numbers::pi_v<float> / 600.F) + home.z);
}

void Game::spawn_range_target(size_t index) {
    auto &spec = rangeTargets_[index];
    spec.respawn = spec.flash = 0;
    auto &slot = squad_[spec.actor];
    if (entities_.alive(slot.entity))
        entities_.destroy(slot.entity);
    slot = {};
    auto &p = slot.player;
    p.actor = static_cast<int>(spec.actor);
    p.chassis = spec.chassis;
    p.callsign = spec.callsign;
    p.feet = spec.feet;
    if (spec.lane == campus::Lane::traverse)
        p.feet.x = rail_position(spec.feet, railTick_);
    p.yaw = p.hullYaw = spec.yaw;
    p.armor = spec.maxHealth;
    if (spec.chassis != Chassis::pilot)
        p.shields.charge = frame(spec.chassis).shield;
    if (is_aircraft(spec.chassis)) {
        p.airborne = true;
        p.flight.grounded = false;
        p.flight.position = spec.feet + Vec3{0, 1.1F, 0};
        p.flight.heading = spec.yaw;
        p.cruiseHeight = p.flight.position.y;
    } else {
        p.gait.advance(p.feet, p.hullYaw, frame(spec.chassis).height, {},
                       spec.chassis == Chassis::heavy);
    }
    slot.entity = entities_.spawn({p.feet});
    entities_.attachHealth(slot.entity, {0.F, spec.maxHealth, spec.maxHealth});
    allies_[spec.actor] = p;
}

void Game::populate_range() {
    bombDrill_ = {};
    tankReset_ = 0;
    rangeTanks_.clear();
    for (const auto &site : arena_->crossing_tanks())
        rangeTanks_.push_back(spawn_tank(site));
    squad_.clear();
    allies_.clear();
    rangeTargets_.clear();
    activeLane_ = campus::Lane::none;
    rangeHeld_ = false;
    railRunning_ = true;
    railTick_ = 0;
    constexpr float facingLine = std::numbers::pi_v<float>;
    std::uint64_t nextId = 200; // Keep range dummies outside Domination actor slots.
    // Distance-lane Pilot (100 HP) and Grunt (80 HP) targets every 20 m from z = 0.
    for (int step = 1; step <= 6; ++step) {
        const float z = -20.F * static_cast<float>(step);
        rangeTargets_.push_back({nextId++,
                                 Chassis::pilot,
                                 {-14.F, .12F, z},
                                 facingLine,
                                 frame(Chassis::pilot).armor,
                                 "Pilot",
                                 0});
        rangeTargets_.push_back(
            {nextId++, Chassis::pilot, {-20.F, .12F, z}, facingLine, units[0].health, "Grunt", 0});
    }
    // Stationary, non-firing target of every Titan chassis downrange.
    struct TitanSpot {
        Chassis chassis;
        Vec3 feet;
        float yaw;
    };
    const std::array<TitanSpot, deploymentCount - 1> titans{{
        {Chassis::light, {4.F, .12F, -45.F}, facingLine},
        {Chassis::medium, {14.F, .12F, -45.F}, facingLine},
        {Chassis::heavy, {25.F, .12F, -45.F}, facingLine},
        {Chassis::lynx, {35.F, .12F, -45.F}, facingLine},
        {Chassis::ares, {46.F, .12F, -45.F}, facingLine},
        {Chassis::ion, {57.F, .12F, -45.F}, facingLine},
        {Chassis::viper, {68.F, .12F, -45.F}, facingLine},
        {Chassis::aircraft, {16.F, 18.F, -80.F}, flight::halfPi},
        {Chassis::goliath, {16.F, 45.F, -120.F}, flight::halfPi},
    }};
    for (const auto &spot : titans)
        rangeTargets_.push_back({nextId++, spot.chassis, spot.feet, spot.yaw,
                                 frame(spot.chassis).armor, frame(spot.chassis).name, 0,
                                 campus::Lane::heavy});
    for (int i = 0; i < 3; ++i)
        rangeTargets_.push_back({nextId++,
                                 Chassis::pilot,
                                 {-48.F, .12F, -30.F - 35.F * i},
                                 facingLine,
                                 100.F,
                                 "Rail",
                                 0,
                                 campus::Lane::traverse});
    // Within jammer and torch reach from arrival. Keep the sight line to
    // the distance lanes clear and give the practice target no floating tag.
    rangeTargets_.push_back({nextId++, Chassis::pilot, {-4.F,.12F,39.F}, facingLine,
                             100.F, "Practice", 0, campus::Lane::fixed});
    for (size_t i = 0; i < rangeTargets_.size(); ++i)
        spawn_range_target(i);
}

void Game::step_demolition(bool interact) {
    resolve_tanks();
    // Never rebuild the hull around a pilot standing on the plinth.
    if (!rangeTanks_.empty() && !rangeTanks_.front().solid) {
        if (!tankReset_)
            tankReset_ = tick_ + 8 * 60;
        const auto &site = rangeTanks_.front().site;
        if (tick_ >= tankReset_ && lengthSquared(horizontal(player_.feet - site.pos)) > 12.F * 12.F) {
            rangeTanks_.clear();
            rangeTanks_.push_back(spawn_tank(site));
            tankReset_ = 0;
        }
    }

    auto &b = bombDrill_;
    if (!interact)
        b.releaseRequired = false;
    const bool working = interact && b.available() && player_.armor > 0 && !player_.throwTicks &&
                         !player_.meleePose && player_.chassis == Chassis::pilot &&
                         b.near_site(player_.feet);
    b.lift = std::clamp(b.lift + (working ? 1 : -1), 0, b.raiseTicks);
    if (b.cooldown) {
        --b.cooldown;
        b.releaseRequired = interact;
        return;
    }
    // A continuous plant press must never start a solo practice defuse.
    b.hold = working ? b.hold + 1 : 0;
    if (working) {
        b.displayTicks = b.hold;
        b.disarming = b.fuse > 0;
    }
    const auto origin = b.site + Vec3{0, 1.1F, 0};
    if (!b.fuse) {
        if (b.hold == b.plantTicks) {
            b.charge = entities_.spawn({origin});
            b.fuse = b.fuseTicks;
            b.hold = 0;
            b.releaseRequired = true;
            b.defused = false;
        }
        return;
    }
    // The last tick belongs to the fuse. A defuse must finish before zero.
    if (--b.fuse && b.hold < b.defuseTicks)
        return;
    b.defused = b.fuse > 0;
    if (!b.defused) {
        pressure_wave(b.charge, origin, b.radius, 360.F);
        burst(origin, ember, b.radius, Contact::standard, 3.F);
        sounds_.blast = true;
    }
    entities_.destroy(b.charge);
    b.charge = {};
    b.fuse = b.hold = 0;
    b.cooldown = b.resetTicks;
    b.releaseRequired = true;
}

void Game::step_firing_range() {
    if (railRunning_)
        railTick_ = (railTick_ + 1) % 600;
    allies_.clear();
    for (size_t i = 0; i < rangeTargets_.size(); ++i) {
        auto &spec = rangeTargets_[i];
        auto &slot = squad_[spec.actor];
        auto &p = slot.player;
        spec.flash = decay(spec.flash);
        if (spec.lane == campus::Lane::traverse) {
            spec.feet.x = rail_position(spec.feet, railTick_);
            p.feet.x = spec.feet.x;
            entities_.setPosition(slot.entity, p.feet);
        }
        p.damageFlash = decay(p.damageFlash);
        p.breakFlash = decay(p.breakFlash);
        if (p.armor <= 0.F) {
            if (!spec.respawn)
                spec.respawn = 180;
            else if (!--spec.respawn)
                spawn_range_target(i);
            continue;
        }
        if (p.chassis != Chassis::pilot)
            recharge(slot.entity, p.shields, p.armor, spec.maxHealth, is_aircraft(p.chassis),
                     frame(p.chassis).shield);
        allies_[spec.actor] = p;
    }
}

void Game::step_basin() {
    if (assault_)
        return step_assault();
    if (domination()) {
        step_domination();
        return;
    }
    ++tick_;
    if (arena_->roam())
        match_.elapsed = tick_;
    for (auto &[k, slot] : squad_)
        slot.player.dome = decay(slot.player.dome);
    sounds_ = {};
    age_effects();
    for (auto &[id, slot] : squad_) {
        slot.cues = {};
        if (id >= parkedBase)
            continue;
        // Discard deployment requests made during destruction. A fresh choice
        // is required after the wreck view, even if the trigger is held.
        if (slot.player.wreckTicks)
            slot.deployment = -1;
        else
            roam_control(id);
        if (slot.player.critical)
            continue;
        if (slot.player.armor <= 0) {
            auto &p = slot.player;
            p.wreckTicks = decay(p.wreckTicks);
            p.killCamTicks = slot.input.skipCam ? 0 : decay(p.killCamTicks);
            slot.input = {};
            continue;
        }
        exchange(slot);
        advance_player(slot.input);
        exchange(slot);
    }
    update_domes();
    // Resolve locks against one shared post-movement world, including new deployments.
    update_drones();
    for (auto &[id, slot] : squad_) {
        if (slot.player.armor <= 0 || slot.player.critical || id >= parkedBase)
            continue;
        exchange(slot);
        perform_attacks(slot.input);
        animate_player();
        exchange(slot);
        // Preserve held controls briefly between packets. Never repeat edges.
        auto &i = slot.input;
        i.clear_edges();
        if (++slot.idle >= 12)
            i = {};
    }
    finish_combat();
    std::erase_if(reinforcements_, [&](const Reinforcement &r) {
        if (tick_ < r.tick)
            return false;
        for (const auto &[actor, slot] : squad_)
            if (slot.player.armor > 0 && lengthSquared(slot.player.feet - r.home) < 45.F * 45.F)
                return false;
        spawn_unit(r.unit, r.home, 35);
        return true;
    });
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
    const auto slide =
        birch::SlideConfig{.height = 1.02F, .entry_speed = .68F, .drag = 8.5F, .duration = .71F};
    CoopPilotState p;
    p.actorId = actorId;
    p.motor = std::make_unique<birch::CharacterMotor>(arena_->physics(), cfg, spawnFeet, slide);
    p.feet = p.motor->position();
    p.entity = entities_.spawn({p.feet});
    entities_.attachAttribute(p.entity, birch::Attribute::health, {0.F, spec.armor, spec.armor});
    p.ammo = pilot_gun(0).magazine; // Real AR magazine (28 rounds).
    coopPilots_.emplace(actorId, std::move(p));
    return true;
}

bool Game::set_coop_pilot_input(std::uint64_t actorId, float forward, float right, float yaw,
                                float pitch, bool menuOpen) {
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
                if (d.unit != Unit::rifleman && !can_damage_titan(Chassis::pilot, ar.shot.kind))
                    return CoopShotOutcome::hit_cover;
                const bool wasAlive = d.health > 0.F;
                damage(d, ar.shot.damage, hit.region);
                const bool aliveAfter = std::ranges::any_of(defenders_, [&](const Defender &u) {
                    return u.id == hit.entity && u.health > 0.F;
                });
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
