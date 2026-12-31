#pragma once

inline constexpr float fighterCeiling = 350.F;
#include "birch/entities.hpp"
#include "birch/flight_motion.hpp"
#include "birch/hit_query.hpp"
#include "birch/physics.hpp"
#include "birch/recharge.hpp"
#include "birch/render.hpp"
#include "downtown.hpp"
#include "demolition.hpp"
#include "breakers_routes.hpp"
#include "assault.hpp"
#include "eden.hpp"
#include "fissure.hpp"
#include "heavenfall.hpp"
#include "uplink.hpp"
#include "gauntlet.hpp"
#include "locomotion.hpp"
#include "olympus_depot.hpp"
#include "second_shift.hpp"
#include "first_light.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bittitan {
using birch::Color;
using birch::Vec3;
class Arena;
inline constexpr int sectorCount = 3;
enum class Chassis { light, medium, heavy, aircraft, pilot, goliath, lynx, ares, ion, viper };
inline constexpr std::array deploymentOrder{Chassis::light,    Chassis::lynx,    Chassis::medium,
                                            Chassis::ion,      Chassis::viper,   Chassis::heavy,
                                            Chassis::ares,
                                            Chassis::aircraft, Chassis::goliath, Chassis::pilot};
inline constexpr int deploymentCount = int(deploymentOrder.size());
static_assert(deploymentOrder.back() == Chassis::pilot && deploymentCount == int(Chassis::viper) + 1);
namespace campus {
inline constexpr Vec3 arrival{0, .12F, 46}, pad{29, .12F, 6}, exhibit{10, .65F, 33};
enum class Lane { none, fixed, traverse, heavy };
struct BombDrill {
    static constexpr Vec3 site{-5.5F, 0, 13.F};
    static constexpr int plantTicks = 120, defuseTicks = 180, fuseTicks = 720, resetTicks = 240;
    static constexpr float radius = 14.F;
    static constexpr int raiseTicks = breakers::raiseTicks;
    int hold{}, fuse{}, cooldown{}, lift{}, displayTicks{};
    bool releaseRequired{}, defused{}, disarming{};
    bool available() const { return !releaseRequired && !cooldown; }
    int action_ticks() const { return disarming ? defuseTicks : plantTicks; }
    float strokes(int ticks) const {
        return breakers::key_strokes(ticks, action_ticks());
    }
    birch::EntityHandle charge{};
    bool near_site(Vec3 feet) const {
        return lengthSquared(feet - site) <= 2.5F * 2.5F;
    }
    int interval() const { return breakers::beep_interval(fuse); }
};
struct Station {
    Lane lane;
    float x;
    Vec3 button(bool motion) const {
        return {x + (motion ? 1.6F : 0.F), 0, 3};
    }
};
inline constexpr std::array<Station, 3> stations{
    {{Lane::fixed, -24}, {Lane::traverse, -41}, {Lane::heavy, 6}}};
struct Bay {
    Chassis chassis;
    float x;
    Vec3 stand() const {
        return {x, 0, chassis == Chassis::light ? 10.F : 28.F};
    }
    Vec3 console() const {
        return {x, 0, chassis == Chassis::light ? 14.F : 19.F};
    }
};
inline constexpr std::array<Bay, deploymentCount - 1> bays{{{Chassis::light, 17},
                                          {Chassis::viper, 26},
                                          {Chassis::lynx, 35},
                                          {Chassis::medium, 44},
                                          {Chassis::ion, 53},
                                          {Chassis::heavy, 62},
                                          {Chassis::ares, 71},
                                          {Chassis::aircraft, 84},
                                          {Chassis::goliath, 107}}};
} // namespace campus
constexpr int weight_class(Chassis c) {
    if (c == Chassis::light || c == Chassis::lynx)
        return 0;
    if (c == Chassis::medium || c == Chassis::ion || c == Chassis::viper)
        return 1;
    if (c == Chassis::heavy || c == Chassis::ares)
        return 2;
    return c == Chassis::pilot ? 4 : 3;
}
constexpr int stand_health(Chassis c) {
    return weight_class(c) < 3 ? 400 + 100 * weight_class(c) : 0;
}
struct ViperKit {
    static constexpr float range = 450.F, radar = 600.F, jammer = 320.F;
    static constexpr float flakSpeed = 60.F, flakDamage = 72.F, fragmentRange = 17.F;
    static constexpr int jamTicks = 240, waveTicks = 60;
    static constexpr int swarmSize = 8, swarmTicks = 15 * 60;
    static constexpr float patrolRadius = 84.F, gunRange = 165.F;
};
inline constexpr float titanRecoilScale = .30F;
static_assert(deploymentCount <= 16); // Four chassis bits on the wire.
constexpr bool is_aircraft(Chassis c) {
    return c == Chassis::aircraft || c == Chassis::goliath;
}
#include "air_npcs.hpp"
enum class HarborTime : unsigned { day, night, cycle };
inline constexpr std::array<std::string_view, 3> harborTimes{"day", "night", "cycle"};
inline HarborTime parse_harbor_time(std::string_view name) {
    for (unsigned i = 0; i < harborTimes.size(); ++i)
        if (name == harborTimes[i])
            return static_cast<HarborTime>(i);
    throw std::invalid_argument("Choose day, night or cycle for --time.");
}
inline float harbor_hour(HarborTime mode, int tick) {
    constexpr int hourTicks = 35 * 60;
    if (mode == HarborTime::night)
        return 22.F;
    if (mode == HarborTime::day)
        return 15.35F;
    return std::fmod(15.35F + float(tick % (24 * hourTicks)) / hourTicks, 24.F);
}
enum class Phase { active, victory, defeat };
enum class Unit { rifleman, lancer, bulwark, vector, sledge };
constexpr Chassis unit_chassis(Unit unit) {
    if (unit == Unit::rifleman)
        return Chassis::pilot;
    return unit == Unit::vector || unit == Unit::lancer ? Chassis::light : Chassis::heavy;
}
enum class Tactic { maneuver, windup, volley, recover };
enum class ShotKind {
    ray,
    chain,
    scatter,
    siphon,
    rocket,
    snare,
    repulse,
    nova,
    bomb,
    shell,
    flare,
    rattler,
    hammer,
    colossus,
    longbow,
    seeker,
    cloak,
    overcharge,
    shield,
    orbit,
    laser,
    salvo,
    cluster,
    napalm,
    drain,
    dashBoost,
    conversion,
    barrier,
    scan,
    refresh,
    thermal,
    cycle,
    impactEmp,
    lockdown,
    shieldOvercharge,
    laserShot,
    tripwire,
    vortex,
    vortexReturn,
    laserCore,
    frag,
    smoke,
    pilotEmp,
    sticky,
    jammer,
    interceptor,
    count
};
enum class WeaponId : std::uint8_t {
    none = 0,
    ar,
    smg,
    sniper,
    lmg,
    dmr,
    rocketLauncher,
    sparrow,
    heavyAr,
    chargeRifle,
    pinCarbine,
    forkArc,
    glassFan,
    leechLance,
    rivetDriver,
    fuseRocket,
    arcSnare,
    repulsor,
    slagCannon,
    splinterBank,
    cinderTorpedo,
    faultHammer,
    sunboltGun,
    missile,
    rattler,
    hammer,
    colossus,
    longbow,
    skybreaker,
    pistol,
    shotgun,
    salvo,
    drain,
    cluster,
    mine,
    tacticalNuke,
    mortar,
    napalm,
    emp,
    minigun,
    lightAr,
    splitterRifle,
    laserShot,
    tripwire,
    vortexShield,
    laserCore,
    gruntServiceRifle,
    sideWinder,
    melee,
    crush,
    dropShield,
    frag,
    xm64Compact,
    model2097,
    f303b,
    sticky,
    magnum,
    flak,
    hydra,
    skyfall,
    count
};
inline constexpr unsigned weaponCount = static_cast<unsigned>(WeaponId::count);
std::string_view weapon_name(WeaponId id);

struct Weapon {
    std::string_view name;
    ShotKind kind;
    Color color;
    int cooldownTicks;
    float damage, radius;
    WeaponId id{WeaponId::none};
};
enum class PilotSight { none, reflex, irons, scope, prism, marksman, launcher };
struct PilotRecoil {
    float impulse, retention; // Pitch in radians, fraction remaining after one 60 Hz tick.
    float setback, rise;      // First-person shoulder travel and muzzle rotation.
};
struct PilotGun {
    Weapon shot;
    int magazine, reload, equip;
    float handling;
    PilotSight sight;
    float magnification;
    PilotRecoil recoil;
    bool semiAuto{};
    int fireRatePercent{100};
    int burst{1}, burstCooldown{};
    int triggerBufferTicks{};

    // Round each shot's time from the start of the magazine to avoid accumulating
    // timing error when the interval is a fractional number of simulation ticks.
    int shot_tick(int index) const {
        if (burst > 1)
            return (index / burst) * ((burst - 1) * shot.cooldownTicks + burstCooldown) +
                   (index % burst) * shot.cooldownTicks;
        return (index * shot.cooldownTicks * 100 + fireRatePercent / 2) / fireRatePercent;
    }
    int cooldown_after(int ammoRemaining) const {
        const int fired = magazine - ammoRemaining;
        if (burst > 1)
            return fired > 0 && fired % burst == 0 ? burstCooldown : shot.cooldownTicks;
        return shot_tick(fired) - shot_tick(fired - 1);
    }
};
const PilotGun &pilot_gun(int slot);
inline constexpr Weapon pilotGrenade{"Frag grenade", ShotKind::frag, {1.F, .63F, .1F, 1.F},
                                     720, 440.F, 20.F, WeaponId::frag};
inline constexpr Weapon stickyGrenade{"Sticky grenade", ShotKind::sticky, {1.F, .16F, .045F, 1.F},
                                      pilotGrenade.cooldownTicks, pilotGrenade.damage,
                                      pilotGrenade.radius, WeaponId::sticky};
inline constexpr Weapon empGrenade{"EMP grenade", ShotKind::pilotEmp, {.08F, .55F, 1.F, 1.F},
                                   pilotGrenade.cooldownTicks, 1000.F, 20.F, WeaponId::emp};
inline constexpr Weapon smokeGrenade{"Smoke grenade", ShotKind::smoke, {.65F, .86F, .94F, 1.F},
                                     pilotGrenade.cooldownTicks, 0.F, 10.F};
inline constexpr int empDisruptionTicks = 180;
inline constexpr int throwDuration = 30, throwReady = 22, throwRelease = 16;
inline constexpr int fragFuseTicks = 240, stickyFuseTicks = 120, smokeFuseTicks = 90;
inline constexpr int smokeDuration = 1200;
float titan_direct(const Weapon &weapon);
struct DamageBand {
    float throughMeters, damage;
};
// The last band extends through the rest of the shot's travel.
std::span<const DamageBand> pilot_damage_bands(WeaponId id) noexcept;
[[nodiscard]] float pilot_weapon_damage(WeaponId id, float baseDamage, float distanceMeters) noexcept;
inline constexpr int railDmrSlot = 4, heavyARSlot = 7, chargeRifleSlot = 8, pistolSlot = 9, lightARSlot = 10,
                     sideWinderSlot = 11, xm64Slot = 12, model2097Slot = 13, f303bSlot = 14,
                     magnumSlot = 15;
inline constexpr int pilotSlots = magnumSlot + 1;
inline constexpr int scatterPellets = 18, vectorPellets = 12;
static_assert(pilotSlots <= 16); // Domination packs each loadout slot into four bits.
inline constexpr int chargeTicks = 60;
struct Frame {
    std::string_view name;
    float armor, speed, radius, height, jump;
    int magazine, reloadTicks, lurchCharges;
    std::array<Weapon, 4> weapons;
    float shield{};
    std::string_view coreName{};
    float hull() const {
        return armor - shield;
    }
    size_t weapon_count() const {
        return std::ranges::count_if(weapons, [](const Weapon &w) { return !w.name.empty(); });
    }
};
const Frame &frame(Chassis chassis);
const Weapon &gunship_gun(int slot);
inline constexpr std::array<int, 3> gunshipZoom{6, 4, 2};
enum class AwardSource { elimination, grunt, pilot, titan, capture, drone, transport, assist, strike, piston };
struct Award {
    int points{}, tick{};
    int chain{}, baseXP{};
    AwardSource source{};
    int total{}, totalXP{};
    static constexpr int windowTicks = 3 * 60;
    static constexpr int lifetime = windowTicks + 1; // Include the last eligible tick.
};

// Keep two columns of three payouts. The header includes older contributions.
using AwardHistory = std::array<Award, 6>;
inline void record_award(AwardHistory &recent, Award next) {
    const auto &last = recent.front();
    next.total = next.points;
    next.totalXP = next.baseXP;
    if (last.points && next.tick >= last.tick && next.tick - last.tick <= Award::windowTicks) {
        next.total += last.total;
        next.totalXP += last.totalXP;
    } else {
        recent = {};
    }
    std::move_backward(recent.begin(), recent.end() - 1, recent.end());
    recent.front() = next;
}

struct KillChain {
    int count{}, lastTick{}, victim{};
    int record(int tick, int target) {
        // An occupied Titan and its pilot can pay out on the same step.
        if (count && target && victim == target && tick == lastTick)
            return count;
        count = count && tick >= lastTick && tick - lastTick <= Award::windowTicks ? count + 1 : 1;
        lastTick = tick;
        victim = target;
        return count;
    }
};
#include "domination.hpp"
inline constexpr std::array grenades{pilotGrenade, smokeGrenade, empGrenade, stickyGrenade};
static_assert(grenades.size() == Loadout::ordnanceSlots.size());
#include "pilot_tactics.hpp"
#include "transports.hpp"
#include "convoy.hpp"
struct Player;
struct LookAngles {
    float yaw, pitch, drift, kick;
    explicit LookAngles(const Player &p);
    void turn_pilot(float yawDelta, float pitchDelta, bool openAirspace);
    void apply(Player &p) const;
};
struct Input {
    float forward{}, right{}, yawDelta{}, pitchDelta{};
    bool focus{}, fire{}, jump{}, sprint{}, reload{}, toggleCamera{}, restart{};
    bool slide{}, grapple{}, lurch{}, slideHeld{};
    int weapon = -1;
    int loadout{-1};
    int spawnChoice{-1};
    bool switchTeam{}, convoy{};
    bool interact{}, eject{}, callDrop{}, melee{}, grenade{}, grenadeHeld{}, smoke{};
    int grenadeSlot{Loadout::fragSlot};
    float lift{};
    std::array<bool, 3> ability{};
    bool freeLook{}, nightVision{}, track{}, cycleTarget{}, skipCam{};
    bool core{}, flare{}, orbit{}, confirmStrike{}, cancelStrike{};
    float strikeX{}, strikeZ{};
    // Host-only, folded from validated look deltas for this tick. Never read from the wire.
    std::optional<LookAngles> pilotLook{};
    void clear_edges() {
        yawDelta = pitchDelta = 0;
        pilotLook.reset();
        ability = {};
        jump = toggleCamera = slide = reload = grapple = lurch = eject = melee = callDrop = false;
        grenade = smoke = false;
        grenadeSlot = Loadout::fragSlot;
        nightVision = track = cycleTarget = skipCam = false;
        core = flare = orbit = confirmStrike = cancelStrike = false;
        weapon = loadout = spawnChoice = -1;
        switchTeam = convoy = false;
    }
};
struct PilotMotion {
    bool low{}, sliding{}, crouched{}, wallSpent{}, airJumpUsed{};
    int wallTicks{}, wallSide{}, wallGap{};
    Vec3 wallNormal{}, chargedNormal{};
    float chargedPlane{}, wallPlane{};
    int ledgeTicks{}, glideTicks{};
    float lean{}, stance{}, wallSpeed{};
    bool landed{}, momentum{};
    int slideBuffer{}, jumpBuffer{}, slideTicks{}, diveTicks{};
    float slidePose{};

    bool request_slide(bool grounded, bool pressed, bool held) {
        // Count from the input edge to the first supported tick, inclusive of tick +8.
        const bool request = grounded && (pressed || (landed && (held || slideBuffer > 0)));
        slideBuffer = grounded ? 0 : pressed ? 8 : std::max(0, slideBuffer - 1);
        return request;
    }
};
struct Hook {
    static constexpr int recharge = 300, maxTicks = 90;
    Vec3 anchor{};
    // Simulation only. Snapshots already carry the resolved world anchor.
    birch::EntityHandle titan{};
    Vec3 localAnchor{};
    bool climbing{}, riding{};
    // Debt in ticks. A second latch never restarts the first recharge.
    using Pool = birch::Recharge<2, recharge>;
    static constexpr int capacity = Pool::capacity;
    int active{}, cooldown{}, latchTick{};
    float ropeLength{};
    int charges() const {
        return Pool::available(cooldown);
    }
    void latch(Vec3 point, float distance, int tick) {
        titan = {};
        climbing = riding = false;
        anchor = point;
        if (!Pool::spend(cooldown))
            return;
        active = maxTicks;
        ropeLength = distance;
        latchTick = tick;
    }
};
struct DamageBearing {
    static constexpr int lifetime = 90;
    Vec3 direction{};
    int tick{};
    bool visible(int now) const {
        return tick > 0 && now >= tick && now - tick < lifetime;
    }
};
enum class HitKind : unsigned { normal, shield, titan, titanCritical, headshot };
struct HitPulses {
    static constexpr int lifetime = 9; // 150 ms at the game clock's 60 Hz.
    static constexpr int damageLifetime = 36; // 600 ms readability window in Firing Range.
    std::array<int, 4> ticks{};
    std::array<HitKind, 4> kinds{};
    std::array<float, 4> damages{};

    void confirm(int tick, HitKind kind = HitKind::normal, float amount = 0.F) noexcept {
        if (ticks.front() == tick) {
            // A volley gives one cue. Keep the strongest confirmed result and sum damage.
            kinds.front() = std::max(kinds.front(), kind);
            damages.front() += amount;
            return;
        }
        std::move_backward(ticks.begin(), ticks.end() - 1, ticks.end());
        std::move_backward(kinds.begin(), kinds.end() - 1, kinds.end());
        std::move_backward(damages.begin(), damages.end() - 1, damages.end());
        ticks.front() = tick;
        kinds.front() = kind;
        damages.front() = amount;
    }

    [[nodiscard]] unsigned fresh_since(int previousTick, int newestTick) const noexcept {
        return static_cast<unsigned>(std::ranges::count_if(ticks, [&](int tick) {
            return tick > previousTick && tick > 0 && tick <= newestTick &&
                   newestTick - tick < lifetime;
        }));
    }

    [[nodiscard]] static float opacity(int age) noexcept {
        const auto remaining = 1.F - static_cast<float>(std::clamp(age, 0, lifetime)) / lifetime;
        return remaining * remaining;
    }
};
struct Lurch {
    // Stamina is measured in fixed ticks. Refill one charge at a time.
    static constexpr int charge = 180, dashTicks = 15, boomTicks = 120;
    int stamina{}, active{};
    Vec3 direction{};
    bool doubled{};
};
// The registry owns total durability. This is the portion that can recharge.
// Temporary abilities (Skyshield and Bulwark's guard) intercept hits first.
struct TitanShield {
    float charge{};
    int delay{};
    static float capacity(float durability) {
        return std::round(durability * .30F);
    }
    static float hull(float durability) {
        return durability - capacity(durability);
    }
    bool absorb(float loss, bool aircraft = false) {
        delay = (aircraft ? 12 : 6) * 60;
        const bool broken = charge > 0 && loss >= charge;
        charge = std::max(0.F, charge - loss);
        return broken;
    }
};
struct AresKit {
    static constexpr int transitionDuration = 180, overDuration = 600, coreDuration = 600;
    static constexpr int spoolTicks = 45;
    static constexpr float spunSpeedScale = .65F;
    static constexpr float capacity = 1500.F;
    int transition{}, overTicks{};
    float anchor{}, overshield{};
    bool deployed{};
};
struct IonKit {
    static constexpr int maxEnergy = 600;      // Refills empty-to-full in 10 s at +1/tick.
    static constexpr int laserCost = 330;      // 55% energy for Laser Shot.
    static constexpr int tripwireCost = 210;   // 35% energy for Laser Tripwire.
    static constexpr int splitCost = 45;       // 7.5% energy per ADS 3-way split shot.
    static constexpr int vortexMinEnergy = 60; // 10% energy required to raise Vortex Shield.
    static constexpr int vortexDrain = 4;      // 4/tick (2.5 s sustained from full).
    static constexpr int coreWindup = 36;      // 0.6 s accretion charge before jet ignition.
    static constexpr int coreDuration = 180;   // 3.0 s sustained Laser Core beam.
    static constexpr int coreTotal = coreWindup + coreDuration;
    static constexpr int maxCaught = 24;
    static constexpr float maxCaughtDamage = 1200.F;
    static constexpr float vortexReturnScale = .75F;
    int energy{maxEnergy};
    int vortexCount{};
    float vortexDamage{};
    bool vortex{};
};
struct Player {
    AresKit ares;
    IonKit ion;
    int empSlow{}, orbitPauseTicks{};
    bool minigun_ready() const {
        return chassis == Chassis::ares && spin == AresKit::spoolTicks;
    }
    bool infinite_belt() const {
        return chassis == Chassis::ares && coreTicks > 0;
    }
    bool ion_core_active() const {
        return chassis == Chassis::ion && coreTicks > 0;
    }
    bool ion_laser_firing() const {
        return chassis == Chassis::ion && coreTicks > 0 && coreTicks <= IonKit::coreDuration;
    }
    int actor{}, critical{};
    int jamUntil{}, burnUntil{}, burnSource{}, burnGeneration{};
    bool lastStand{}, parked{};
    int dome{}, meleeCooldown{}, meleePose{}, crunch{};
    bool meleeKick{};
    birch::EntityHandle disabledBy{};
    WeaponId disablingWeapon{WeaponId::none};
    int maxHull() const {
        return lastStand ? stand_health(chassis) : int(frame(chassis).hull());
    }
    unsigned gruntLife{};
    std::uint64_t harborOwner{};
    birch::EntityHandle lastAttacker{};
    int attackedAt{};
    WeaponId lastAttackWeapon{WeaponId::none};
    bool friendly(const Player &other) const {
        return actor && other.actor &&
               DominationMatch::team(actor) == DominationMatch::team(other.actor);
    }
    std::string callsign;
    Hook hook{};
    Lurch lurch{};
    static constexpr int flareDuration = 45;
    int flareTicks{};
    // Host timers use remaining 60 Hz ticks. Debt refills one flare at a time.
    static constexpr int flareRecharge = 720, lockTime = 45;
    using Flares = birch::Recharge<2, flareRecharge>;
    int flareDebt{}, thermalTicks{}, thermalCooldown{}, shieldTicks{}, cloakTicks{}, markedTicks{};
    bool nightVision{}, orbit{}, freeLook{};
    static constexpr int coreCapacity = 7200, killCharge = 2376, pilotCharge = 1080,
                         gruntCharge = 144;
    int coreCharge{}, coreTicks{}, conversionTicks{}, barrierTicks{}, dashBoostTicks{}, scanTicks{},
        salvoTicks{}, orionKills{}, rateRemainder{}, flareLock{};
    bool escalated{}, leftBarrel{}, targeting{};
    int actionLockTick{-1}, lastRadiation{-60};
    Vec3 strikePoint{};
    bool core_ready() const {
        return coreCharge == coreCapacity && !escalated && !frame(chassis).coreName.empty();
    }
    const PilotGun &infantry_gun() const;
    int magazine() const;
    int primary_cycle() const;
    void select_pilot_weapon(int weapon);
    void reset_core() {
        coreCharge = coreTicks = orionKills = rateRemainder = 0;
        targeting = escalated = false;
        ammo = std::min(ammo, magazine());
    }
    float returningYaw{};
    float orbitSide{1.F};
    Vec3 orbitCenter{};
    int orbitBlocked{};
    int killCamTicks{}, killGun{};
    WeaponId killWeapon{WeaponId::none};
    static constexpr int wreckDuration = 90, airHitDuration = 30;
    int wreckTicks{}, lastDamage{};
    bool crashed{}, collisionWarning{};
    Vec3 killCamTarget{};
    std::string killerName;
    birch::EntityHandle killer{};
    int lockTicks{}, warning{}, warningTicks{};
    Vec3 lockPoint{}, warningPoint{};
    birch::EntityHandle lockTarget{};
    // 0 free, 1 world point, 2 followed entity
    int tracking{}, targetCount{};
    std::array<Vec3, 3> targets{};
    std::array<birch::EntityHandle, 3> tracked{};
    static constexpr int colossusCycle = 360;
    int spin{}, lockGrace{}, heat{}, hammerAmmo{12}, hammerDelay{}, hammerReload{},
        colossusCooldown{};
    int flare_charges() const {
        return Flares::available(flareDebt);
    }
    int points{};
    AwardHistory awards{};
    KillChain chain{};
    Chassis chassis{};
    Vec3 feet{}, velocity{};
    float aimKick{}, aimDrift{};
    static constexpr int jetCapacity = 120;
    int jetFuel{jetCapacity}, jetTicks{};
    int shotIndex{}, jumpPrep{}, fragFuse{}, throwTicks{};
    int throwSlot{};
    float yaw{}, hullYaw{}, pitch{}, armor{}, stride{}, cruiseHeight{10.F}, cruiseSpeed{};
    int ammo{}, reloadTicks{}, damageFlash{};
    TitanShield shields;
    int breakFlash{}, muzzleFlash{};
    // Remote HUD contact. Keep the position of the shot, not a live track through cover.
    static constexpr int radarLifetime = 90;
    int radarTicks{};
    Vec3 radarOrigin{};
    HitPulses hits;
    std::array<DamageBearing, 3> incoming{};
    int defeatTicks{}; // Solo freezes the mission clock while the last damage arcs fade.
    void record_damage(Vec3 toward, int tick);
    bool firstPerson{true}, airborne{}, triggerHeld{};
    int queuedShotTick{-1}, burstRemaining{};
    int selected{}, previousWeapon{}, equipTicks{};
    std::array<int, pilotSlots> clips{};
    int beamCharge{};
    PilotMotion traversal{};
    bool ridingLift{};
    int liftCar{-1};
    Vec3 liftStart{}, liftOffset{};
    WalkerPose gait{};
    birch::FlightState flight{};
    birch::AnimationPlayback focus{16}, thrust{12}, kick{32}, impact{18};
    std::array<int, 4> cooldown{};

    [[nodiscard]] float pilot_ads() const;
    [[nodiscard]] bool can_focus() const {
        return chassis != Chassis::pilot || (!throwTicks && !reloadTicks && !equipTicks);
    }
    [[nodiscard]] float recoil_retention() const;
    [[nodiscard]] bool scored_hit(int tick) const {
        return std::ranges::any_of(awards, [tick](auto a) { return a.points && a.tick == tick; });
    }
    [[nodiscard]] float hull_fraction() const {
        const float maximum = frame(chassis).armor;
        const float capacity = frame(chassis).shield;
        return std::clamp((armor - shields.charge) / (maximum - capacity), 0.F, 1.F);
    }

    // Owner snapshots include the accepted primary's cooldown. Presentation
    // can recover the phase after missed frames without replaying input.
    int walker_shot_age() const {
        if (is_aircraft(chassis) || chassis == Chassis::pilot || !cooldown[0] || armor <= 0)
            return -1;
        return std::max(0, primary_cycle() - cooldown[0]);
    }
};
inline birch::Aabb weak_point(Chassis chassis, float radius, float height) {
    if (!is_aircraft(chassis)) {
        const float r = radius * .64F;
        // Local -Z faces forward. The visor projects past the shoulder armor.
        return {{-r, height * .76F, -height * .29F}, {r, height * .96F, height * .20F}};
    }
    const bool ship = chassis == Chassis::goliath;
    const Vec3 center = ship ? Vec3{0, 1.25F, 7.5F} : Vec3{0, .55F, 1.18F};
    const Vec3 half = ship ? Vec3{1.75F, .62F, 1.15F} : Vec3{.51F, .32F, .91F};
    return {center - half, center + half};
}
Vec3 barrier_center(const Player &);
Vec3 barrier_normal(const Player &);
Vec3 vortex_center(const Player &);
Vec3 vortex_normal(const Player &);

enum class FieldKind { mine, cluster, napalm, fallout, barrage, emp, tripwire, smoke };
struct FieldEffect {
    static constexpr unsigned capacity = 96;
    FieldKind kind{};
    Vec3 point{};
    int start{};
    unsigned seed{};
    float durability{100.F};
    birch::EntityHandle entity{}, source{};
    int actor{}, generation{};
    std::uint64_t owner{};
    std::string callsign;
};
Vec3 field_impact(const FieldEffect &effect, int index);
struct Defender {
    birch::EntityHandle id{};
    Unit unit{};
    Vec3 home{};
    Vec3 feet{}, waypoint{}, destination{}, lockedAim{}, knockback{}, velocity{};
    float yaw{}, health{}, maxHealth{}, radius{}, height{}, stride{};
    TitanShield shields;
    int muzzleFlash{};
    int lastRadiation{-60};
    int stateTicks{}, salvo{}, nextPath{}, stunTicks{}, hitFlash{}, maneuvers{}, empSlow{};
    int nextBurstTick{};
    WalkerPose gait{};
    bool shield{};
    Tactic tactic{Tactic::maneuver};
    birch::AnimationPlayback brace{9}, guard{13}, recoil{28};
};
Defender defender_template(Unit unit);
enum class ProjectileKind { pulse, hostileShell, rocket, heavyRound };
struct Projectile {
    birch::EntityHandle id;
    ProjectileKind kind;
    Vec3 position{}, velocity{};
    Color color{};
    float damage{}, radius{}, size{};
    int life{};
    birch::EntityHandle source{};
    birch::EntityHandle target{};
    ShotKind effect{ShotKind::rocket};
    WeaponId weapon{WeaponId::none};
    std::optional<FieldEffect> pendingField{};
    int droneTeam{-1};
    Vec3 stickyOffset{}; // Relative to the generation-checked target on the host.
    int interceptorSlot{};
};
// One kill event, independent of the retired actor. All views replay its
// animation from the same age, chassis and seed.
struct TitanDeath {
    static constexpr unsigned capacity = 8;
    Vec3 feet;
    float yaw;
    Chassis chassis;
    bool hostile, explosion;
    unsigned seed, age{};
    unsigned duration() const {
        return explosion ? 87 : 222;
    }
};
// Cosmetic tags never determine damage, flight or hit confirmation.
enum class Trail { standard, pilot, vector, orion, sledge, longbow, charged, beam, targeting };
enum class Contact {
    standard, debris, sparks, fracture, spall, shieldBreak, empPulse, jamWave, jamHit, flakBurst
};
struct Burst {
    static constexpr int impactTicks = 22, breakTicks = 36;
    static int scaled_lifetime(Contact type, float scale) {
        return int(float(lifetime(type)) * std::sqrt(scale));
    }
    static constexpr int lifetime(Contact type) {
        if (type == Contact::jamWave)
            return ViperKit::waveTicks;
        if (type == Contact::jamHit)
            return 12;
        return type == Contact::shieldBreak ? breakTicks : impactTicks;
    }
    Vec3 position;
    Color color;
    float radius;
    int life, duration;
    Contact contact{};
    float scale = 1.F; // Local scenery can enlarge the standard explosion independently of weapons.
};
struct Tracer {
    static constexpr int beamTicks = 8;
    Vec3 from, to;
    Color color;
    int age{}, life{};
    // A valid source owns a travelling shot. Secondary arcs are visual only.
    birch::EntityHandle source{};
    Weapon payload{};
    Trail trail{};
    bool localLaunch{}; // Anchor the launch to the local view model, including on replicas.
    bool laser() const {
        return trail == Trail::beam || trail == Trail::targeting;
    }
    Vec3 previous{}, tail{};
    bool lead{};
    float width{}, speed{}, span{};
    static constexpr float instantRange = 60.F;
    static constexpr int maxLife = 120;
    static constexpr float speed_for(int signature) {
        return 10.F * (1.75F + float(signature) * .12F);
    }
    float drag{.09F}, drop{.00022F};
    int flight_ticks(float range) const {
        const float extra = std::max(0.F, range - instantRange);
        if (extra <= 0.F)
            return 1;
        const float denom = speed - drag * extra;
        if (denom <= .001F)
            return maxLife;
        return std::clamp(1 + static_cast<int>(std::ceil(extra / denom)), 1, maxLife);
    }
    bool long_trail() const {
        return span > 1.2F;
    }
    Tracer(Vec3 start, Vec3 end, Color tint, int signature, float thickness = .046F,
           float trailLength = 0.F)
        : from(start), to(end), color(tint), life(2), previous(start), tail(start),
          width(thickness), speed(speed_for(signature)),
          span(trailLength > 0 ? trailLength : .46F + float(signature) * .048F) {}
    // The muzzle-to-60 m sweep occurs on the firing tick. Beyond it each
    // successive sweep travels less distance and follows a downward curve.
    Vec3 tip() const {
        const auto axis = to - from;
        const float range = birch::length(axis);
        if (range < .001F)
            return from;
        const float distance =
            std::min(range, instantRange + float(age) * speed / (1.F + drag * float(age)));
        const float extra = std::max(0.F, distance - instantRange);
        return from + axis * (distance / range) - Vec3{0, drop * extra * extra, 0};
    }
    std::pair<Vec3, Vec3> segment() const {
        // Replicas and cosmetic arcs only carry the already resolved segment.
        if (!source.generation || laser())
            return {from, to};
        return {tail, previous};
    }
};
struct TickSounds {
    bool primary{}, ability{}, blast{}, hurt{}, incoming{}, reload{}, advance{}, footfall{};
    bool shieldBreak{};
    unsigned hit{};
    Vec3 hostilePort{};
};

enum class CoopShotOutcome : std::uint8_t {
    rejected = 0,
    hit_cover = 1,
    hit_defender = 2,
    defender_defeated = 3,
    miss = 4,
};

// Per-pilot state split cleanly from match-owned arena/defenders/projectiles/phase.
struct CoopPilotState {
    std::uint64_t actorId{};
    birch::EntityHandle entity{};
    std::unique_ptr<birch::CharacterMotor> motor{};
    Vec3 feet{};
    float yaw{}, pitch{};
    float inputForward{}, inputRight{};
    bool menuOpen{};
    bool alive{true};
    int ammo{28};
    int fireCooldown{};
    int reloadTicks{};
    float recoilPitch{};
};
inline Vec3 dome_center(const Player &p) {
    return p.feet + Vec3{0, frame(p.chassis).height * .5F, 0};
}
inline float dome_radius(const Player &p) {
    const auto &s = frame(p.chassis);
    return std::hypot(s.height * .5F, s.radius) + 3.F;
}
inline float dome_growth(const Player &p) {
    return std::min(1.F, float(601 - p.dome) / 9.F);
}
inline constexpr std::uint64_t parkedBase = 1ull << 48;
struct SquadMember {
    Player player;
    birch::EntityHandle entity;
    std::unique_ptr<birch::CharacterMotor> motor;
    Input input{};
    TickSounds cues{};
    int deployment{-1}, idle{};
    unsigned pad{};
};
// Projection IDs preserve team parity and never enter the combat roster.
struct PilotDouble {
    Player body;
    int born{}, generation{};
    bool moving{};
};
struct PilotAbility {
    int readyAt{}, recharge{}, activeUntil{};
};
struct HeroScan {
    int source{}, target{}, until{};
    birch::EntityHandle subject{};
};
void check_assault(bool fullRound);
void check_breakers();
class Game {
  public:
    static constexpr int doubleBase = DominationMatch::lastActor;
    static constexpr int lastDouble = doubleBase + DominationMatch::seats;
    const auto &doubles() const { return doubles_; }
    bool team_match() const { return domination() || assault_; }
    int pilot_capacity() const {
        return assault_ ? assault::MatchState::pilots : match_.active_seats();
    }
    int local_pilot() const { return team_match() ? match_.local : 0; }
    Hero hero(int id) const { return id ? match_.roster.at(id).current.hero : rangeHero_; }
    const PilotAbility &ability(int id) const { return abilities_.at(id); }
    bool revealed(int actor) const {
        return actor > 0 && actor < int(revealedUntil_.size()) && revealedUntil_[actor] > tick_;
    }
    void practice_hero(Hero choice);
    bool hero_mode() const { return team_match() || firing_range(); }
    bool superflat() const;
    const DominationMatch &match() const {
        return match_;
    }
    const auto &pilot_metrics() const { return pilotMetrics_; }
    void suggest_objectives(PilotAdvice advice) {
        pilotAdvice_ = advice;
    }
    bool domination() const;
    const campus::BombDrill &bomb_drill() const { return bombDrill_; }
    std::span<const assault::Tank> tanks() const {
        return assault_ ? assault_->tanks : rangeTanks_;
    }
    const assault::MatchState* assault_state() const { return assault_.get(); }
    friend void check_assault(bool fullRound);
    friend void check_assault_network();

    bool in_capture_ring(const Player &p, int k) const;
    Vec3 home_pad(int id) const;
    float pilot_heading(int id, Vec3 feet) const;
    std::optional<Vec3> drop_site(Chassis type, const Player &pilot) const;
    explicit Game(Arena &arena, Chassis chassis = Chassis::medium, Loadout assaultKit = {});
    struct RangeTarget {
        std::uint64_t actor{};
        Chassis chassis{Chassis::pilot};
        Vec3 feet{};
        float yaw{}, maxHealth{};
        std::string_view callsign;
        int respawn{};
        campus::Lane lane{campus::Lane::fixed};
        int flash{};
    };
    void deploy(Chassis chassis);
    std::span<const RangeTarget> targets() const {
        return rangeTargets_;
    }
    campus::Lane active_lane() const {
        return activeLane_;
    }
    bool rail_running() const { return railRunning_; }
    bool in_first_light() const { return firstLight_ != nullptr; }
    const FirstLight &first_light() const { return *firstLight_; }
    void resume_report() {
        if (firstLight_)
            firstLight_->report.resume();
    }
    void start_second_shift();
    bool campaign_shot() const { return shift_.active(); }
    const SecondShift &second_shift() const { return shift_; }
    void start_gauntlet() {
        gauntlet_ = true;
        restart(Chassis::pilot);
    }
    bool gauntlet() const {
        return gauntlet_;
    }
    const course::Score &score() const {
        return score_;
    }
    void load_best(int best) {
        if (best > 0 && (!score_.best || best < score_.best))
            score_.best = best;
    }
    void restart(Chassis chassis);
    bool basin() const;
    bool firing_range() const;
    bool open_airspace() const {
        return basin() || firing_range();
    }
    std::array<float, 4> strike_bounds() const;
    std::optional<Vec3> field_site(const FieldEffect &e, int index) const;
    std::array<Vec3, 3> tripwire_pylons(const FieldEffect &e) const;
    std::optional<Vec3> strike_site(float x, float z, const Player *caller = nullptr) const;
    Vec3 firing_origin(Vec3 pivot, Vec3 end, float radius) const;
    bool smoke_obscures(Vec3 eye, Vec3 delta) const;
    const auto &effects() const {
        return effects_;
    }
    const auto &convoys() const { return convoys_; }
    const auto &transports() const {
        return transports_;
    }
    const auto &drones() const {
        return drones_;
    }
    const auto &relay() const {
        return relay_;
    }
    const auto &allies() const {
        return allies_;
    }
    void populate_basin();

    void step(const Input &input, int deployment = -1);
    float viewFov{73.F}, drawDistance{520.F}, haze{.70F};
    bool cycleDay{};
    HarborTime harborTime{HarborTime::day};
    [[nodiscard]] birch::CameraView camera(const Input &pending = {}) const;
    [[nodiscard]] std::vector<Vec3> grenade_arc() const;
    [[nodiscard]] Vec3 muzzle() const;
    [[nodiscard]] int magazine() const;
    [[nodiscard]] int reload_duration() const;
    [[nodiscard]] const Arena &mission() const {
        return *arena_;
    }
    void set_arena(Arena &next);
    void set_domination_arenas(Arena *downtown, Arena *mountain) {
        domArenas_ = {downtown, mountain};
    }

    [[nodiscard]] const Player &player() const {
        return player_;
    }
    [[nodiscard]] const auto &defenders() const {
        return defenders_;
    }
    [[nodiscard]] const auto &projectiles() const {
        return projectiles_;
    }
    [[nodiscard]] const auto &deaths() const {
        return deaths_;
    }
    [[nodiscard]] const auto &bursts() const {
        return bursts_;
    }
    [[nodiscard]] const auto &tracers() const {
        return tracers_;
    }
    [[nodiscard]] const TickSounds &sounds() const {
        return sounds_;
    }
    [[nodiscard]] Phase phase() const {
        return phase_;
    }
    [[nodiscard]] int kills() const {
        return kills_;
    }
    [[nodiscard]] int tick() const {
        return tick_;
    }

    // Authoritative 60 Hz multi-pilot co-op API backed by the collision test deck,
    // real CharacterMotor per pilot, real AR weapon specs, and real defenders_.
    void keep_single_defender_for_coop();
    bool spawn_coop_pilot(std::uint64_t actorId, Vec3 spawnFeet);
    bool set_coop_pilot_input(std::uint64_t actorId, float forward, float right, float yaw,
                              float pitch, bool menuOpen);
    [[nodiscard]] CoopShotOutcome fire_coop_pilot_ar(std::uint64_t actorId, Vec3 aimDir);
    bool reload_coop_pilot_ar(std::uint64_t actorId);
    void step_coop_60hz();
    [[nodiscard]] const CoopPilotState *coop_pilot(std::uint64_t actorId) const noexcept;
    [[nodiscard]] const Defender *primary_defender() const noexcept;

  private:
    friend class BasinHost;
    friend void check_domination(bool capacityOnly);
    friend void check_eden();
    friend void check_transports();
    friend void check_fissure();
    friend void capture_fissure(birch::Renderer &, const std::filesystem::path &);
    friend void capture_olympus(birch::Renderer &, const std::filesystem::path &);
    friend void capture_assault(birch::Renderer &, const std::filesystem::path &);
    friend void check_heavenfall();
    friend void capture_heavenfall(birch::Renderer &, const std::filesystem::path &);
    friend void check_uplink();
    friend void check_breakers();
    friend void profile_map(birch::Renderer &, std::string_view);
    friend void capture_uplink(birch::Renderer &, const std::filesystem::path &);
    friend void check_pilot_timing(Arena &arena);
    friend void check_pilot_pads(Game &game);
    friend void check_spawn_selection(Game &game);
    friend void check_grunt_lift(Arena &arena);
    friend struct DominationControlsCheck;
    friend void capture_eden(birch::Renderer &, const std::filesystem::path &);
    friend void capture_range(birch::Renderer &, const std::filesystem::path &);
    friend void capture_map_backdrops(birch::Renderer &, const std::filesystem::path &);
    friend void capture_lighting(birch::Renderer &, const std::filesystem::path &);
    friend void capture_downtown(birch::Renderer &, const std::filesystem::path &);
    friend void capture_viper(birch::Renderer &, const std::filesystem::path &);
    DominationMatch match_;
    Hero rangeHero_{};
    std::array<PilotAbility, DominationMatch::seats + 1> abilities_{};
    std::map<int, PilotDouble> doubles_;
    std::array<std::vector<HeroScan>, DominationMatch::seats + 1> scans_;
    std::array<int, 256> revealedUntil_{}; // Includes local range targets starting at 200.
    const Player *contact(int actor, birch::EntityHandle life) const;
    int reveal_time(int viewer, int actor) const;
    void step_heroes();
    void use_hero(const Input &in);
    void fire_flame();
    void clear_hero(int id);
    void bot_hero(Input &in, const Player &pilot, const Player *enemy, bool underFire) const;
    friend void check_heroes(Arena &arena);
    // Per simulation step. BasinHost resolves the current seat to its account before publishing.
    struct CareerEvent { int seat, gun, kind; };
    std::vector<CareerEvent> careerEvents_;
    bool collectCareer_{};
    std::array<SquadMember, DominationMatch::seats + 1> passengers_{};
    // Host-only, tied to the pilot's life across vehicle entry and exit.
    struct PilotSpawn {
        Vec3 feet{};
        int tick{};
        bool fired{};
    };
    std::array<PilotSpawn, DominationMatch::seats + 1> pilotSpawns_{};
    int equip_window_ticks(int id) const;
    struct BotTarget {
        int actor{}, acquired{};
        birch::EntityHandle entity{};
        Vec3 lastSeen{};
        int seenTick{};
        bool searching{};
        int extraReaction{}, burstTicks{15};
        std::array<Vec3, 7> sightings{};

        Vec3 track(Vec3 position, int age) {
            auto &oldest = sightings[age % sightings.size()];
            const auto previous = std::exchange(oldest, position);
            return age < int(sightings.size()) ? position : previous;
        }
    };
    struct BotState {
        BotTarget target{};
        PilotPlan plan{};
        int held{};
        bool humanInput{};
        Vec3 refuge{}, bearing{};
        int reconsider{};
        Vec3 waypoint{};
        int routeTick{}, routeSite{-1};
    };
    // Allocate once on the host. Client views never need the bot histories.
    std::vector<BotState> bots_;
    PilotAdvice pilotAdvice_{};
    std::array<PilotMetrics, 2> pilotMetrics_{};
    std::array<int, DominationMatch::seats + 1> flankLegs_{};
    void start_match();
    void start_breakers(bool nextRound);
    void step_breakers(const Input &input, int deployment);
    void update_bombs();
    void use_station(int id);
    std::array<breakers::Routes, 2> breakersRoutes_{};
    Vec3 breakers_goal(int id, Input &input, bool engaged);
    void rotate_match();
    std::optional<Vec3> pilot_pad(int id, int location) const;
    void advance_spawns();
    int switch_team(int id);
    void spawn_actor(int id, Chassis type, Vec3 feet);
    void replace_seat(int id, std::string name, std::optional<Loadout> kit = {},
                      std::optional<Vec3> pad = {});
    void retire_actor(int id);
    std::vector<FieldEffect> effects_;
    std::array<int, DominationMatch::seats + 1> seatGeneration_{};
    void step_domination();
    void step_match_combat();
    void queue_loadout(int id, Loadout kit);
    Loadout assaultKit_{};
    std::unique_ptr<assault::MatchState> assault_;
    void start_assault();
    void step_assault();
    void assault_spawn(int id,Chassis type);
    void assault_devices();
    void assault_battery();
    void damage_tanks(birch::EntityHandle direct, float damage, Vec3 point, float radius = 0,
                      float radial = 0);
    void resolve_tanks();
    assault::Tank spawn_tank(const assault::TankSite &site);
    void pressure_wave(birch::EntityHandle source, Vec3 origin, float radius, float damage);
    Input assault_bot(int id);
    bool assault_hit(birch::EntityHandle id,float damage);

    void core_input(const Input &input);
    void update_kit(const Input &input);
    void update_fields();
    void add_field(FieldKind kind, Vec3 point);
    FieldEffect field_source(FieldKind kind, Vec3 point) const;
    void apply_field(const FieldEffect &field, Vec3 point, float radius, float damage,
                     WeaponId weapon);
    void credit_titan(int charge = Player::killCharge, WeaponId weapon = WeaponId::none);
    void settle_disable(const Player &victim, bool occupied);
    void restore_shield(float amount);
    bool drop_mines();
    bool drop_tripwire();
    bool blocked_by_barrier(Vec3 from, Vec3 to, birch::EntityHandle shooter, float padding = 0,
                            birch::PointHit *contact = nullptr) const;
    bool intercept_vortex(Vec3 from, Vec3 to, birch::EntityHandle shooter, float damage,
                          Color tint, Vec3 *contact = nullptr);
    void release_vortex();
    void fire_laser_shot(const Weapon &weapon);
    void fire_laser_core();
    void secondary_splash(Vec3 point, const Weapon &weapon, birch::EntityHandle direct);
    void shield_lance(const Weapon &weapon);
    void emp_impact(Vec3 point, const Weapon &weapon, birch::EntityHandle direct);
    void launch_salvo();
    bool launch_hydra();
    void launch_skyfall();
    void advance_interceptor(Projectile &drone);
    template <class Visit> void air_contacts(const Player &p, Visit visit, bool guided = true) const;
    void jam_airspace();
    bool air_burst(Vec3 point, const Weapon &weapon, birch::EntityHandle direct);
    void viper_aim(Input &in, const Player &p) const;
    void critical_input(SquadMember &slot);
    void tick_abilities(Player &p);
    int fieldReservations_{};
    friend void check_titan_kits();
    void step_control(int id);
    std::optional<Vec3> bot_deployment(int id, Input &in, bool canOrder);
    bool bot_target_core(const Player &p, Vec3 eye, Input &in) const;
    void board(int id);
    bool dismount(int id, bool eject);
    void grant_points(int id, int victim, int value, WeaponId weapon = WeaponId::none,
                      Chassis destroyed = Chassis::pilot);
    const Player *bot_target(int id, Vec3 eye);
    Input bot_input(int id);
    void capture_flags();
    struct AirPresence {
        int flag{-1}, ticks{};
        birch::EntityHandle life{};
    };
    std::array<AirPresence, DominationMatch::seats + Drone::combatCount> airPresence_{};
    void count_air();
    int air_objective(const Drone &d) const;
    Vec3 air_center(int index) const;
    Vec3 fighter_center(const Drone &d) const;
    Vec3 air_patrol_point(Vec3 goal) const;
    void assign_flights();
    std::array<Vec3, DominationMatch::flagCount> patrolCenters_{};
    void steer_fighter(Drone &d);
    void steer_harpoon(Drone &d);
    void retire_drone(Drone &d);
    Vec3 launch_pad(const Drone &d, int attempt) const;
    void end_pass(Drone &d);
    void drone_hit(Drone &d, float amount, birch::EntityHandle source, int actor);
    struct Pack {
        int goal{}, elevator{};
        Vec3 rally{};
        bool regroup{};
    };
    std::array<Pack, 2 * DominationMatch::packsPerTeam> packs_{};
    struct GruntMove {
        int depart{}, nextMove{}, coverUntil{};
        float pace{}, flank{};
        Vec3 avoid{};
    };
    std::array<GruntMove, DominationMatch::gruntCount> gruntMoves_{};
    Vec3 steer_grunt(int id, Vec3 drive, bool holding, bool liftLane, bool fighting);
    void direct_packs();
    std::array<Convoy, 2> convoys_{};
    bool drill_{};
    bool launch_convoy(int team);
    void toggle_convoy();
    void step_convoys();
    void step_piston(Convoy &c, Piston &p);
    bool hit_convoy(birch::EntityHandle id, float damage, WeaponId weapon, bool radiator = false);
    void transport_rewards(const Transport &t, int actor, int killer);
    std::array<Transport,4> transports_{};
    bool transport_route(Transport &t);
    void step_transports();
    void hit_transport(Transport &t, float amount, bool emp = false);
    void damage_transport(Transport &t, float amount, int actor);
    std::vector<Drone> drones_;
    // Host-only. A flock shares one target life and one firing cadence,
    // independent of how many scouts survive or return on a carrier.
    struct LocustHunt {
        birch::EntityHandle target{};
        std::uint64_t actor{};
        Vec3 center{};
        int age{}, cooldown{}, nextShooter{};
    };
    std::array<LocustHunt, Drone::swarms> hunts_{};
    void update_locusts();
    AirRelay relay_{};
    Drone::Roster drone_roster() const {
        return assault_ ? Drone::assault : team_match() ? Drone::standard : Drone::neutral;
    }
    void populate_drones();
    void update_drones();
    void damage(Drone &d, float amount);
    bool sheltered(Vec3 feet) const;
    void step_basin();
    void roam_control(std::uint64_t id);
    void retire_roam(std::uint64_t id);
    void update_domes();
    void close_combat(const Input &in);
    void crush(bool landing);
    void crush_damage(SquadMember &victim, WeaponId weapon);
    bool damage_mine(birch::EntityHandle target, float damage);
    void populate_range();
    void step_firing_range();
    void spawn_range_target(size_t index);
    void add_member(std::uint64_t actor);
    void remove_member(std::uint64_t actor);
    friend class BasinClient;
    void reset_player(Chassis chassis, Vec3 spawn);
    void exchange(SquadMember &slot);
    void advance_player(const Input &input);
    void animate_player();
    void age_effects();
    void titan_death(Vec3 feet, float yaw, Chassis chassis, bool hostile, birch::EntityHandle id);
    void spawn_test_squad();
    void spawn_unit(Unit unit, Vec3 feet, int delay);
    void finish_combat();
    std::optional<HitKind> hurt_member(SquadMember &slot, birch::EntityHandle source, float amount,
                                       unsigned region = 0, Vec3 incoming = {}, bool pulse = false);
    void update_defenders();
    Projectile grenade_launch(int slot, bool drop, Vec3 movement) const;
    birch::PointHit grenade_step(Projectile &p) const;
    void throw_grenade(int slot, bool drop);
    void advance_grenade(Projectile &p);
    void update_projectiles();
    void advance_rounds();
    void impact(const Tracer &round, const birch::PointHit &hit);
    void fire(unsigned slot);
    void cast_laser(const Weapon &weapon);
    void update_systems(const Input &input);
    void update_locks(const Input &input);
    void guide(Projectile &p);
    void use_gunship(unsigned slot);
    void perform_attacks(const Input &input);
    bool resolve_attacks(const Input &input);
    void gunship_camera(const Input &input);
    friend bool airspace_checks();
    friend void check_flight(Game &host);
    friend void check_drones(Game &host);
    void damage(Defender &unit, float amount, unsigned region = 0, bool pulse = false,
                WeaponId weapon = WeaponId::none);
    std::optional<HitKind> hurt(birch::EntityHandle source, float amount, unsigned region,
                                Vec3 incoming, bool pulse = false);
    void resolve_damage(bool crash, bool lethal = false);
    void break_shield(Player &victim);
    void recharge(birch::EntityHandle id, TitanShield &shields, float &total, float maximum,
                  bool aircraft = false, float playerCapacity = -1.F);
    void repair_player(float amount);
    void splash(Vec3 point, const Weapon &weapon, birch::EntityHandle direct = {},
                unsigned region = 0, Vec3 incoming = {});
    void burst(Vec3 point, Color color, float radius, Contact contact = Contact::standard,
               float scale = 1.F);
    void reload();
    bool ride_lift();
    void sync_olympus_hoists(bool rising);
    bool ride_olympus_hoist();
    bool ride_fissure_transport();
    void move_player(const Input &input);
    void update_lurch(const Input &input, Vec3 direction);
    void fly(const Input &input);
    void move_pilot(const Input &, Vec3, birch::MotorMovementGuard);
    float body_height() const;
    Vec3 choose_position(const Defender &unit, bool hide, Vec3 target) const;
    void enemy_shot(Defender &unit);

    [[nodiscard]] birch::PointHit trace(Vec3 from, Vec3 to, bool targetPlayer = false,
                                        float radius = 0.F, birch::EntityHandle shooter = {},
                                        std::span<const birch::EntityHandle> pierced = {},
                                        float infantryPadding = 0.F, float airFuse = 0.F) const;
    void award(int points, AwardSource source);
    float hit_player(SquadMember &slot, float amount, ShotKind kind, bool direct = true,
                     unsigned region = 0, Vec3 incoming = {}, WeaponId weapon = WeaponId::none);
    struct GrapplePose {
        Vec3 feet;
        float yaw, height, radius;
        Vec3 velocity;
    };
    std::optional<GrapplePose> grapple_pose(birch::EntityHandle target) const;
    void follow_titan(Hook &hook) const;
    bool begin_ride(birch::EntityHandle titan);
    bool land_on_titan(Vec3 from, Vec3 to);
    bool ride_titan(const Input &input, birch::MotorMovementGuard limits);
    void grapple(const Input &in, Vec3 steering);
    void strike_plate(size_t index);
    void time_course(Vec3 previous);
    std::unique_ptr<FirstLight> firstLight_;
    void step_first_light(const Input &input);
    void step_extraction(const Input &input);
    void eject_orion();
    void board_orion();
    void begin_freight();
    void start_withdrawal();
    SecondShift shift_;
    bool gauntlet_{};
    course::Score score_;
    std::array<birch::EntityHandle, course::plates.size()> plates_{};
    Arena *arena_;
    std::array<Arena *, DominationMatch::mapCount> domArenas_{};
    birch::EntityRegistry entities_{256};
    birch::EntityHandle pilot_;
    std::unique_ptr<std::array<olympus::Hoist, 2>> hoists_;
    std::unique_ptr<birch::CharacterMotor> motor_;
    Player player_;
    std::map<std::uint64_t, CoopPilotState> coopPilots_;
    std::map<std::uint64_t, SquadMember> squad_;
    std::map<std::uint64_t, Player> allies_;
    struct Reinforcement {
        Unit unit;
        Vec3 home;
        int tick;
    };
    campus::Lane activeLane_{};
    bool railRunning_{true}, rangeHeld_{};
    int railTick_{};
    void reset_lane(campus::Lane lane);
    void range_interact();
    void step_demolition(bool interact);
    campus::BombDrill bombDrill_;
    std::vector<assault::Tank> rangeTanks_;
    int tankReset_{};
    std::vector<RangeTarget> rangeTargets_;
    std::vector<Reinforcement> reinforcements_;
    std::vector<Defender> defenders_;
    std::vector<Projectile> projectiles_;
    std::vector<Tracer> tracers_;
    std::vector<Burst> bursts_;
    std::vector<TitanDeath> deaths_;
    std::vector<birch::GameplayFact> facts_;
    TickSounds sounds_;
    Phase phase_{Phase::active};
    int kills_{}, tick_{};
};

void check_titan_kits();
bool run_game_checks();
} // namespace bittitan
