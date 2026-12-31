#include "basin.hpp"
#include "../shared/identity/identity_provider.hpp"
#include "../shared/identity/player_name.hpp"
#include "birch/net_tick_pacer.hpp"
#include "eden.hpp"
#include "harbor_flight.hpp"

#include <bit>
#include <bitset>
#include <iostream>
#include <random>
#include <source_location>
#include <stdexcept>
#include <type_traits>

#if defined(_WIN32) || defined(__linux__)
namespace bittitan {
using namespace birch::net;
namespace {
using Match = DominationMatch;
constexpr VisitId basinVisit{11, 2};
constexpr unsigned partySize = 5, dominationProtocol = 0x42547c;
constexpr VisitId downtownVisit{11, 5};
constexpr unsigned protocol = 0x425479;
constexpr VisitId assaultVisit{11, 6};
constexpr unsigned assaultProtocol = 0x42547e;
VisitId visit_for(const Game &game) {
    return game.assault_state() ? assaultVisit : game.domination() ? downtownVisit : basinVisit;
}
unsigned input_protocol(const Game &game) {
    return game.assault_state() ? assaultProtocol
           : game.domination()  ? dominationProtocol
                                : protocol;
}
constexpr unsigned simulationDivisor = 2;
constexpr unsigned maxUnits = 38, maxShots = 32, maxTracers = 32, maxBursts = 24;
constexpr unsigned namedSquadProtocol = 0x42547a;

// Fill the public block with whole drone records, then continue in the owner
// block. Both arrive in the same snapshot. Never drop a drone or truncate its ID.
constexpr unsigned payloadLimit = 4096;
constexpr unsigned maxName = birch::identity::maxPlayerNameLength;
constexpr unsigned droneBytes = 25;    // Slot, lifetime ID, two fixed-point vectors, health.
constexpr unsigned maxPoseBytes = 108; // Includes the optional grapple anchor.
constexpr unsigned publicBudget = payloadLimit;
constexpr unsigned squadPublicDrones = 60, matchDroneBytes = 16;
constexpr int publicGrunts = 86;
constexpr unsigned gruntBytes = 8;
constexpr unsigned extraGrunts = (DominationMatch::gruntCount - publicGrunts) * gruntBytes;
constexpr unsigned matchExtras = 92 + 14 + 4 * ((DominationMatch::lastActor + 31) / 32) +
                                 Game::lastDouble / 2 + 100; // Ships, heroes, fire, scans, convoys.
constexpr unsigned maxDroneOverflow =
    std::max((Drone::capacity - squadPublicDrones) * droneBytes,
             Drone::downtownCount * matchDroneBytes);
static_assert(96 + (partySize * 2 - 1) * (4 + maxPoseBytes + 4 + maxName) + 32 * maxUnits +
                  droneBytes * squadPublicDrones <=
              publicBudget);
// Reserve every persistent field before allocating any cosmetic slots. A field
// needs its age, kind, seed and 1/32 m point, independent of the original actor.
constexpr unsigned bearingBytes = 16 * std::tuple_size_v<decltype(Player::incoming)>;
constexpr unsigned fieldBytes = 14;
constexpr unsigned squadAwards = 3;
// Two totals, one absolute tick, then tick deltas, chain counters and packed payouts.
constexpr unsigned matchAwardBytes =
    8 + 4 + (std::tuple_size_v<AwardHistory> - 1) + 6 * std::tuple_size_v<AwardHistory>;
constexpr unsigned ownerWords = 91 + 2 + 8 + 1 + 3; // Includes the private spawn and compact pad.
constexpr unsigned privateBudget = ownerWords * 4 + maxPoseBytes + maxName + bearingBytes +
                                   24 * maxShots + 36 * maxTracers + 24 * maxBursts +
                                   28 * TitanDeath::capacity;
// Reserve all persistent state first. Under extreme load keep the closest
// projectiles (including the viewer's incoming/outgoing shots) ahead of FX.
struct SnapshotLimits {
    unsigned shots, tracers, bursts;
};
constexpr SnapshotLimits snapshot_limits(unsigned fields, unsigned overflow = 0, bool match = false) {
    constexpr unsigned fixed = privateBudget - 24 * maxShots - 36 * maxTracers - 24 * maxBursts;
    const unsigned extra = matchAwardBytes - 8 * squadAwards;
    const unsigned reserved =
        fixed + (match ? extra + 13 * fields : fieldBytes * fields) + overflow;
    const unsigned room = reserved < payloadLimit ? payloadLimit - reserved : 0;
    const auto shots = std::min(maxShots, room / 24);
    const auto fx = room - shots * 24;
    const auto pairs = std::min(maxBursts, fx / 60);
    return {shots, std::min(maxTracers, (fx - 24 * pairs) / 36), pairs};
}
static_assert(publicBudget <= payloadLimit && privateBudget <= payloadLimit &&
              snapshot_limits(FieldEffect::capacity, Drone::downtownCount * matchDroneBytes +
                  extraGrunts + matchExtras, true).shots >= 15);
static_assert(std::max(Drone::capacity, Drone::downtownCount) <= 128 && Arena::extent < 1023.F);
constexpr unsigned timerLimit = 60 * 60;

// Only render data crosses this boundary, never native structs or registry pointers.
// Both pose formats have eleven equipment bits. Pilots share the dome field
// with walkers and carry the exact throw phase and ordnance during windup.
unsigned equipment_pose(const Player &p) {
    if (p.chassis != Chassis::pilot)
        return p.dome;
    static_assert(throwDuration < 32 && Loadout::ordnanceSlots.size() <= 4);
    const int slot = p.throwTicks > throwRelease ? p.throwSlot : Loadout::fragSlot;
    return unsigned(p.selected) | unsigned(p.throwTicks) << 4 | unsigned(slot) << 9;
}

struct Writer {
    std::vector<std::byte> bytes;
    void word(std::uint32_t n) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<std::byte>((n >> shift) & 255));
    }
    void byte(unsigned n) {
        bytes.push_back(static_cast<std::byte>(n & 255));
    }
    void half(unsigned n) {
        byte(n);
        byte(n >> 8);
    }
    void awards(const AwardHistory &recent, bool career) {
        // Transmit the totals once. Consecutive payouts on this card are at
        // most one window apart, leaving room for a full counter on every row.
        static_assert(Award::windowTicks <= 255);
        word(recent.front().total);
        word(career ? recent.front().totalXP : 0);
        for (size_t i = 0; i < recent.size(); ++i) {
            const auto &a = recent[i];
            if (i == 0)
                word(a.tick);
            else
                byte(a.points ? recent[i - 1].tick - a.tick : 0);
            word(a.chain);
            const unsigned xp = career ? a.baseXP / 25 : 0;
            half(unsigned(a.points) | unsigned(a.source) << 5 | xp << 9);
        }
    }
    void angle(float radians) {
        const auto wrapped = flight::wrap(radians);
        const auto q =
            static_cast<std::int16_t>(std::lround(std::clamp(wrapped * 8192.F, -32767.F, 32767.F)));
        half(static_cast<std::uint16_t>(q));
    }
    void hp(float value) {
        half(static_cast<std::uint16_t>(std::lround(std::clamp(value * 8.F, 0.F, 65535.F))));
    }
    void short_name(std::string_view value) {
        byte(static_cast<unsigned>(value.size()));
        for (char c : value)
            bytes.push_back(static_cast<std::byte>(c));
    }
    void scalar(float v) {
        word(std::bit_cast<std::uint32_t>(v));
    }
    void vec(Vec3 v) {
        scalar(v.x);
        scalar(v.y);
        scalar(v.z);
    }
    // The unused high byte of RGB carries a cosmetic tag. Old readers mask
    // each channel and old writers send zero (the original visual).
    void color(Color c, unsigned tag = 0) {
        auto channel = [](float f) { return static_cast<unsigned>(std::clamp(f, 0.F, 1.F) * 255); };
        word(channel(c.r) | (channel(c.g) << 8) | (channel(c.b) << 16) | (tag << 24));
    }
    // Signed 1/32 metre samples cover the entire harbor and flight volume.
    // Each drone retains a full lifetime ID. No extrapolation across respawn.
    // Olympus crosses the signed 1/32 m ceiling. Keep motion vectors
    // unbiased and encode positions relative to the mountain instead.
    float datum{};
    bool assaultRoom{};
    void point(Vec3 v) {
        v.y -= datum;
        compact(assaultRoom ? v * .5F : v);
    }
    void compact(Vec3 v) {
        for (float f : {v.x, v.y, v.z}) {
            const auto n =
                static_cast<std::uint16_t>(std::lround(std::clamp(f * 32.F, -32768.F, 32767.F)));
            bytes.push_back(static_cast<std::byte>(n & 255));
            bytes.push_back(static_cast<std::byte>(n >> 8));
        }
    }
    void name(std::string_view value) {
        word(static_cast<unsigned>(value.size()));
        for (char c : value)
            bytes.push_back(static_cast<std::byte>(c));
    }
    // All three defenses are chassis-exclusive. Reuse this word to stay within
    // the full 32-player snapshot budget.
    void protections(const Player &p) {
        if (p.chassis == Chassis::ares) {
            const auto &kit = p.ares;
            word(unsigned(std::ceil(kit.overshield)) | unsigned(kit.overTicks) << 11 |
                 unsigned(kit.transition) << 21 | unsigned(kit.deployed) << 29);
        } else if (p.chassis == Chassis::ion) {
            const auto &kit = p.ion;
            word(unsigned(std::clamp(kit.energy, 0, IonKit::maxEnergy)) |
                 unsigned(kit.vortex) << 10 |
                 unsigned(std::clamp(kit.vortexCount, 0, IonKit::maxCaught)) << 11 |
                 unsigned(std::clamp(int(std::ceil(kit.vortexDamage)), 0,
                                     int(IonKit::maxCaughtDamage)))
                     << 16 |
                 unsigned(p.ion_core_active()) << 27);
        } else {
            word(unsigned(p.conversionTicks) | unsigned(p.barrierTicks) << 16);
        }
    }
    void pose(const Player &p) {
        word(static_cast<unsigned>(p.chassis));
        word(equipment_pose(p) |
             unsigned(p.lastStand) << 11 | unsigned(p.critical) << 12 |
             unsigned(p.meleePose) << 20 | unsigned(p.meleeKick) << 26 | unsigned(p.crunch) << 27 |
             unsigned(p.parked) << 31);
        vec(p.feet);
        vec(p.velocity);
        scalar(p.yaw);
        scalar(p.pitch);
        scalar(p.hullYaw);
        scalar(p.armor);
        scalar(p.shields.charge);
        scalar(p.stride);
        scalar(p.flight.heading);
        scalar(p.flight.pitch);
        scalar(p.flight.bank);
        static_assert(Player::jetCapacity < 128 && Lurch::boomTicks < 128 &&
                      Player::flareDuration < 64);
        word(unsigned(p.flight.grounded) | unsigned(p.jetFuel) << 1 | unsigned(p.jetTicks) << 8 |
             unsigned(p.lurch.active) << 12 | unsigned(p.flareTicks) << 19);
        word(unsigned(p.airborne) | unsigned(p.traversal.sliding) << 1 |
             unsigned(p.traversal.low) << 2 | unsigned(p.leftBarrel) << 3 |
             unsigned(p.muzzleFlash) << 4 | unsigned(p.orbit) << 7 |
             unsigned(p.orbitSide < 0) << 8 | unsigned(p.beamCharge) << 9);
        protections(p);
        word(p.shieldTicks);
        word(p.cloakTicks);
        word(p.markedTicks);
        word(p.hook.active);
        if (p.hook.active)
            vec(p.hook.anchor);
    }
    void instruments(const Player &p) {
        word(unsigned(p.coreCharge) | unsigned(p.coreTicks) << 16);
        if (p.chassis == Chassis::ares)
            scalar(p.ares.anchor);
        else
            word(unsigned(p.dashBoostTicks) | unsigned(p.scanTicks) << 16);
        word(unsigned(p.salvoTicks) | unsigned(p.flareLock) << 16 | unsigned(p.empSlow) << 24);
        word(p.orionKills);
        word(unsigned(p.escalated) | unsigned(p.targeting) << 1);
        vec(p.strikePoint);
        word(p.flareDebt);
        word(p.thermalTicks);
        word(p.thermalCooldown);
        word(unsigned(p.nightVision) | unsigned(p.orbit) << 1 | unsigned(p.freeLook) << 2 |
             unsigned(p.crashed) << 3 | unsigned(p.collisionWarning) << 4);
        scalar(p.orbitSide);
        vec(p.orbitCenter);
        word(p.orbitBlocked);
        word(p.wreckTicks);
        word(p.lastDamage);
        word(p.killCamTicks);
        word(unsigned(p.killGun) | (unsigned(p.killWeapon) << 8));
        vec(p.killCamTarget);
        name(p.killerName);
        word(p.lockTicks);
        word(p.warning);
        word(p.warningTicks);
        vec(p.lockPoint);
        vec(p.warningPoint);
        word(p.tracking);
        word(p.targetCount);
        for (int i = 0; i < p.targetCount; ++i)
            vec(p.targets[i]);
        word(p.spin);
        word(p.lockGrace);
        word(p.heat);
        word(p.hammerAmmo);
        word(p.hammerDelay);
        word(p.hammerReload);
        word(p.colossusCooldown);
    }
};
struct Reader {
    std::span<const std::byte> bytes;
    static void require(bool ok, std::source_location where = std::source_location::current()) {
        if (!ok)
            throw std::runtime_error("Invalid Basin data at line " + std::to_string(where.line()));
    }
    unsigned word(unsigned limit = 0xffffffffu, std::source_location where = std::source_location::current()) {
        require(bytes.size() >= 4);
        unsigned n = 0;
        for (unsigned i = 0; i < 4; ++i)
            n |= std::to_integer<unsigned>(bytes[i]) << (8 * i);
        bytes = bytes.subspan(4);
        require(n <= limit, where);
        return n;
    }
    unsigned byte(unsigned limit = 255) {
        require(!bytes.empty());
        const auto n = std::to_integer<unsigned>(bytes.front());
        bytes = bytes.subspan(1);
        require(n <= limit);
        return n;
    }
    unsigned half(unsigned limit = 65535) {
        require(bytes.size() >= 2);
        const auto n =
            std::to_integer<unsigned>(bytes[0]) | (std::to_integer<unsigned>(bytes[1]) << 8);
        bytes = bytes.subspan(2);
        require(n <= limit);
        return n;
    }
    void awards(Player &p, int tick) {
        int total = word(p.points);
        int xp = word(INT_MAX);
        for (size_t i = 0; i < p.awards.size(); ++i) {
            auto &a = p.awards[i];
            const int at = i == 0 ? int(word(tick)) : p.awards[i - 1].tick - int(byte(Award::windowTicks));
            a.chain = word(p.points);
            const unsigned bits = half();
            a.points = bits & 31;
            a.source = static_cast<AwardSource>((bits >> 5) & 15);
            a.baseXP = (bits >> 9) * 25;
            require(at >= 0 && a.points <= 20 && a.source <= AwardSource::piston &&
                    a.baseXP <= 250 && total >= a.points && xp >= a.baseXP);
            if (!a.points)
                require(!bits && !a.chain && !total && !xp);
            a.tick = a.points ? at : 0;
            a.total = total;
            a.totalXP = xp;
            total -= a.points;
            xp -= a.baseXP;
        }
    }
    float angle(float limit = 4.F) {
        const auto raw = static_cast<std::int16_t>(static_cast<std::uint16_t>(half()));
        const float f = static_cast<float>(raw) / 8192.F;
        require(std::abs(f) <= limit);
        return f;
    }
    float hp(float maximum) {
        const float f = static_cast<float>(half()) / 8.F;
        require(f <= maximum + .13F);
        return std::min(f, maximum);
    }
    std::string short_name() {
        const auto size = byte(maxName);
        require(bytes.size() >= size);
        std::string result(reinterpret_cast<const char *>(bytes.data()), size);
        require(birch::identity::valid_player_name(result));
        bytes = bytes.subspan(size);
        return result;
    }
    float scalar(float limit = 10000.F) {
        auto f = std::bit_cast<float>(word());
        require(std::isfinite(f) && std::abs(f) <= limit);
        return f;
    }
    Vec3 vec() {
        return {scalar(), scalar(), scalar()};
    }
    Color color(unsigned *tag = nullptr) {
        auto n = word();
        if (tag)
            *tag = n >> 24;
        auto channel = [](unsigned value) { return static_cast<float>(value & 255) / 255.F; };
        return {channel(n), channel(n >> 8), channel(n >> 16), 1};
    }
    float datum{};
    bool assaultRoom{};
    Vec3 point() {
        Vec3 v = compact();
        if (assaultRoom)
            v = v * 2.F;
        v.y += datum;
        return v;
    }
    Vec3 compact() {
        require(bytes.size() >= 6);
        auto sample = [&]() {
            const auto n =
                std::to_integer<unsigned>(bytes[0]) | (std::to_integer<unsigned>(bytes[1]) << 8);
            bytes = bytes.subspan(2);
            return static_cast<float>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(n))) /
                   32.F;
        };
        return {sample(), sample(), sample()};
    }
    std::string name(bool optional = false) {
        const auto size = word(maxName);
        require(bytes.size() >= size);
        std::string result(reinterpret_cast<const char *>(bytes.data()), size);
        require((optional && result.empty()) || birch::identity::valid_player_name(result));
        bytes = bytes.subspan(size);
        return result;
    }
    void protections(Player &p) {
        const auto bits = word();
        if (p.chassis == Chassis::ares) {
            auto &kit = p.ares;
            kit.overshield = float(bits & 2047);
            kit.overTicks = (bits >> 11) & 1023;
            kit.transition = (bits >> 21) & 255;
            kit.deployed = (bits >> 29) & 1;
            require(!(bits >> 30) && kit.overshield <= AresKit::capacity &&
                    kit.overTicks <= AresKit::overDuration &&
                    kit.transition <= AresKit::transitionDuration &&
                    (kit.overTicks || !kit.overshield));
            return;
        }
        if (p.chassis == Chassis::ion) {
            auto &kit = p.ion;
            kit.energy = int(bits & 1023);
            kit.vortex = (bits >> 10) & 1;
            kit.vortexCount = int((bits >> 11) & 31);
            kit.vortexDamage = float((bits >> 16) & 2047);
            const bool coreOn = (bits >> 27) & 1;
            if (coreOn && !p.coreTicks)
                p.coreTicks = 1;
            else if (!coreOn)
                p.coreTicks = 0;
            require(!(bits >> 28) && kit.energy <= IonKit::maxEnergy &&
                    kit.vortexCount <= IonKit::maxCaught &&
                    kit.vortexDamage <= IonKit::maxCaughtDamage &&
                    (kit.vortex || (!kit.vortexCount && !kit.vortexDamage)));
            return;
        }
        p.conversionTicks = bits & 65535;
        p.barrierTicks = bits >> 16;
        require(p.conversionTicks <= (p.chassis == Chassis::light ? 240 : 0) &&
                p.barrierTicks <= (p.chassis == Chassis::heavy ? 420 : 0));
    }
    static void equipment_pose(Player &p, unsigned combat) {
        p.dome = p.chassis == Chassis::pilot ? 0 : combat & 2047;
        p.throwTicks = 0;
        p.throwSlot = Loadout::fragSlot;
        if (p.chassis == Chassis::pilot) {
            p.selected = combat & 15;
            p.throwTicks = (combat >> 4) & 31;
            p.throwSlot = (combat >> 9) & 3;
            require(p.selected < pilotSlots && p.throwTicks <= throwDuration &&
                    (p.throwTicks > throwRelease || p.throwSlot == Loadout::fragSlot));
        }
        require(p.dome <= 600);
    }
    void pose(Player &p) {
        auto chassis = static_cast<Chassis>(word(deploymentCount - 1));
        auto combat = word();
        auto feet = vec();
        if (chassis != p.chassis || lengthSquared(p.feet - feet) > 100)
            p = Player{};
        p.chassis = chassis;
        equipment_pose(p, combat);
        p.lastStand = (combat >> 11) & 1;
        p.critical = (combat >> 12) & 255;
        p.meleePose = (combat >> 20) & 63;
        p.meleeKick = (combat >> 26) & 1;
        p.crunch = (combat >> 27) & 15;
        p.parked = combat >> 31;
        p.feet = feet;
        p.velocity = vec();
        p.yaw = scalar();
        p.pitch = scalar();
        p.hullYaw = scalar();
        const float maximum = frame(chassis).armor;
        p.armor = scalar(maximum);
        const float capacity = frame(chassis).shield;
        p.shields.charge = scalar(capacity);
        require(p.shields.charge >= 0.F && p.shields.charge <= p.armor &&
                p.armor - p.shields.charge <= maximum - capacity + .01F);
        p.stride = scalar(1.e8F);
        p.flight.position = p.feet + Vec3{0, 1.1F, 0};
        p.flight.velocity = p.velocity;
        p.flight.heading = scalar(1.e8F);
        p.flight.pitch = scalar();
        p.flight.bank = scalar();
        const auto travel = word((1u << 25) - 1);
        p.flight.grounded = travel & 1;
        p.jetFuel = (travel >> 1) & 127;
        p.jetTicks = (travel >> 8) & 15;
        p.lurch.active = (travel >> 12) & 127;
        p.flareTicks = travel >> 19;
        require(p.jetFuel <= Player::jetCapacity && p.jetTicks <= 13 &&
                p.lurch.active <= (chassis == Chassis::aircraft ? Lurch::boomTicks
                                   : chassis == Chassis::pilot  ? 0
                                                                : Lurch::dashTicks) &&
                p.flareTicks <= (is_aircraft(chassis) ? Player::flareDuration : 0));
        const auto movement = word((chargeTicks << 9) - 1);
        p.beamCharge = movement >> 9;
        require(!p.beamCharge || chassis == Chassis::pilot);
        p.muzzleFlash = (movement >> 4) & 7;
        p.orbit = movement & 128;
        p.orbitSide = (movement & 256) ? -1.F : 1.F;
        require(p.muzzleFlash <= 6 && (!p.orbit || chassis == Chassis::goliath));
        p.leftBarrel = movement & 8;
        protections(p);
        p.shieldTicks = word(timerLimit);
        p.cloakTicks = word(timerLimit);
        p.markedTicks = word(timerLimit);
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
        if (is_aircraft(chassis)) {
            p.thrust.retarget(!p.flight.grounded);
            p.thrust.advance(stepSeconds);
        }
    }
    void instruments(Player &p) {
        const auto core = word();
        p.coreCharge = core & 65535;
        p.coreTicks = core >> 16;
        if (p.chassis == Chassis::ares) {
            p.ares.anchor = scalar(3.142F);
        } else {
            const auto tactical = word();
            p.dashBoostTicks = tactical & 65535;
            p.scanTicks = tactical >> 16;
        }
        const auto weapons = word();
        p.salvoTicks = weapons & 65535;
        p.flareLock = (weapons >> 16) & 255;
        p.empSlow = weapons >> 24;
        p.orionKills = word(INT_MAX);
        const auto modes = word(3);
        p.escalated = modes & 1;
        p.targeting = modes & 2;
        p.strikePoint = vec();
        require(p.coreCharge <= Player::coreCapacity &&
                p.coreTicks <= (p.chassis == Chassis::light  ? 900
                                : p.chassis == Chassis::ares ? AresKit::coreDuration
                                : p.chassis == Chassis::ion  ? IonKit::coreTotal
                                : p.chassis == Chassis::viper ? ViperKit::swarmTicks
                                                             : 0) &&
                p.empSlow <= 180 && p.dashBoostTicks <= (p.chassis == Chassis::light ? 600 : 0) &&
                p.scanTicks <= (p.chassis == Chassis::lynx || p.chassis == Chassis::viper ? 480 : 0) &&
                p.salvoTicks <= (p.chassis == Chassis::medium ? 31 : 0) && p.flareLock <= 60 &&
                (!p.orionKills || p.escalated) && (!p.escalated || p.chassis == Chassis::medium) &&
                (!p.targeting ||
                 (p.core_ready() && (p.chassis == Chassis::heavy || p.chassis == Chassis::lynx))));
        p.flareDebt = word(2 * Player::flareRecharge);
        p.thermalTicks = word(timerLimit);
        p.thermalCooldown = word(timerLimit);
        const auto flags = word(31);
        p.nightVision = flags & 1;
        p.orbit = flags & 2;
        p.freeLook = flags & 4;
        p.crashed = flags & 8;
        p.collisionWarning = flags & 16;
        p.orbitSide = scalar(1.F);
        p.orbitCenter = vec();
        p.orbitBlocked = word(timerLimit);
        p.wreckTicks = word(Player::wreckDuration);
        p.lastDamage = word(static_cast<unsigned>(frame(p.chassis).armor));
        require((!p.crashed && !p.wreckTicks) || (is_aircraft(p.chassis) && p.armor == 0.F));
        p.killCamTicks = word(timerLimit);
        const auto killBits = word((weaponCount << 8) - 1);
        p.killGun = killBits & 255U;
        p.killWeapon = static_cast<WeaponId>(killBits >> 8);
        require(p.killGun <= 2 && static_cast<unsigned>(p.killWeapon) < weaponCount);
        p.killCamTarget = vec();
        p.killerName = name(true);
        p.lockTicks = word(Player::lockTime);
        p.warning = word(2);
        p.warningTicks = word(timerLimit);
        p.lockPoint = vec();
        p.warningPoint = vec();
        p.tracking = word(2);
        p.targetCount = word(static_cast<unsigned>(p.targets.size()));
        p.targets = {};
        for (int i = 0; i < p.targetCount; ++i)
            p.targets[i] = vec();
        p.spin = word(AresKit::spoolTicks);
        p.lockGrace = word(timerLimit);
        p.heat = word(240);
        p.hammerAmmo = word(12);
        p.hammerDelay = word(timerLimit);
        p.hammerReload = word(timerLimit);
        p.colossusCooldown = word(timerLimit);
    }
};
// The burst field has no scale. Keep its value in the range accepted by older
// clients and reconstruct the longer tank animation from the known radius.
constexpr int effect_ticks(int left, int from, int to) {
    // Only a fresh effect maps to the first frame, which also triggers its sound.
    if (left == 0 || left == from)
        return left == 0 ? 0 : to;
    return std::clamp((left * to + from / 2) / from, 1, to - 1);
}
static_assert(effect_ticks(53, 53, Burst::impactTicks) == 22);
static_assert(effect_ticks(52, 53, Burst::impactTicks) < 22);
static_assert(effect_ticks(1, 53, Burst::impactTicks) == 1);
constexpr bool tank_blast(const Burst &b) {
    return b.contact == Contact::standard && b.radius == assault::Tank::blastRadius;
}
template <class Range, class Position, class Pinned = std::nullptr_t>
auto nearest(const Range &items, const Player &viewer, Position position, unsigned limit,
             Pinned pinned = nullptr) {
    // Include the street and impact effects at the far edge of the orbit sight.
    const float interestDistance = viewer.orbit ? flight::colossusOrbitRange + 20.F : 520.F;
    std::vector<const typename Range::value_type *> near;
    auto distance = [&](auto *item) {
        if constexpr (!std::is_same_v<Pinned, std::nullptr_t>)
            if (pinned(*item))
                return -1.F;
        return lengthSquared(position(*item) - viewer.feet);
    };
    for (const auto &item : items)
        if (distance(&item) < interestDistance * interestDistance)
            near.push_back(&item);
    if (near.size() > limit) {
        std::nth_element(near.begin(), near.begin() + limit, near.end(),
                         [&](auto a, auto b) { return distance(a) < distance(b); });
        near.resize(limit);
    }
    return near;
}
} // namespace

#include "assault_wire.inc"
#include "domination_wire.inc"
#include "team_wire.inc"

namespace {
// Two fixed team slots. A mask replaces the entire previous snapshot,
// including departed trucks and destroyed loads, even on a late join.
void write_convoy(Writer &w, const Convoy &c) {
    const auto &m = c.mule;
    const unsigned mask = unsigned(m.phase) | unsigned(c.units[0].hull > 0) << 2 |
                          unsigned(c.units[1].hull > 0) << 3;
    w.byte(mask);
    if (!mask)
        return;
    w.angle(c.heading());
    if (m.active()) {
        w.point(m.position);
        w.hp(m.hull);
        w.half(m.age);
        w.half(m.stall);
        w.byte(m.doors);
        w.byte(m.count | m.released << 2);
    }
    for (const auto &p : c.units)
        if (p.hull > 0) {
            w.point(p.feet);
            w.hp(p.hull);
            w.angle(p.yaw);
            w.angle(p.pitch);
            w.angle(p.camera);
            w.byte(p.reload);
            w.byte(p.settle);
        }
}

void read_convoy(Reader &r, Convoy &c, int team) {
    const unsigned mask = r.byte(15);
    if (!mask)
        return;
    auto &m = c.mule;
    m.team = team;
    m.phase = Transport::Phase(mask & 3);
    const float yaw = r.angle();
    c.forward = {std::sin(yaw), 0, -std::cos(yaw)};
    if (m.active()) {
        m.position = r.point();
        m.hull = r.hp(Convoy::armor);
        m.age = r.half(Convoy::approach);
        m.stall = r.half(300);
        m.doors = r.byte(Convoy::ramp);
        const auto cargo = r.byte(10);
        m.count = cargo & 3;
        m.released = cargo >> 2;
        Reader::require(m.count && m.count <= 2 && m.released <= m.count);
    }
    for (int j = 0; j < 2; ++j)
        if (mask & (4u << j)) {
            auto &p = c.units[j];
            p.feet = r.point();
            p.hull = r.hp(Piston::armor);
            p.yaw = r.angle();
            p.pitch = r.angle(2.F);
            p.camera = r.angle();
            p.reload = r.byte(180);
            p.settle = r.byte(59);
        }
}
} // namespace
Match::Map BasinHost::opening_map(bool domination, std::optional<Match::Map> requested) {
    if (!domination)
        return requested == Match::Map::eden ? Match::Map::eden : Match::Map::downtown;
    if (requested)
        return *requested;
    std::random_device random;
    std::uniform_int_distribution<size_t> pick(0, Match::rotation.size() - 1);
    return Match::rotation[pick(random)];
}

namespace {
Arena::Layout host_layout(Match::Map map) {
    using Layout = Arena::Layout;
    switch (map) {
    case Match::Map::breakers:
        throw std::invalid_argument("Breakers is a standalone match");
    case Match::Map::uplink:
        return Layout::uplinkHost;
    case Match::Map::olympus:
        return Layout::olympusHost;
    case Match::Map::heavenfall:
        return Layout::heavenfallHost;
    case Match::Map::fissure:
        return Layout::fissureHost;
    case Match::Map::mountain:
        return Layout::mountainHost;
    case Match::Map::eden:
        return Layout::edenHost;
    case Match::Map::downtown:
        return Layout::downtownHost;
    }
    throw std::invalid_argument("Invalid competitive map");
}
} // namespace
BasinHost::BasinHost(AssaultRoom, ConnectionObserver observe)
    : BasinHost("127.0.0.1", 0, true, HarborTime::day, std::move(observe), Mode::assault) {}
BasinHost::BasinHost(HarborTime time, ConnectionObserver observe, bool domination,
                     std::optional<DominationMatch::Map> startMap, bool featured)
    : BasinHost("127.0.0.1", 0, true, time, std::move(observe),
                domination ? Mode::domination : Mode::roam, opening_map(domination, startMap),
                featured) {}
BasinHost::BasinHost(std::string_view address, std::uint16_t port, HarborTime time, bool domination,
                     std::optional<DominationMatch::Map> startMap, bool featured)
    : BasinHost(address, port, false, time, {}, domination ? Mode::domination : Mode::roam,
                opening_map(domination, startMap), featured) {}
BasinHost::BasinHost(std::string_view address, std::uint16_t port, bool dedicated, HarborTime time,
                     ConnectionObserver observe, Mode mode, DominationMatch::Map startMap,
                     bool featured)
    : arena_(mode == Mode::assault          ? Arena::Layout::assault
             : mode == Mode::domination     ? host_layout(startMap)
             : startMap == Match::Map::eden ? Arena::Layout::edenRoamHost
                                            : Arena::Layout::roamHost),
      scheduler_(visit_for(game_),
                 {.tickDivisor = simulationDivisor,
                  .maxSessions = mode == Mode::assault      ? unsigned(assault::MatchState::pilots)
                                 : mode == Mode::domination ? unsigned(Match::capacity(startMap))
                                                            : partySize,
                  .defaultGraceTicks = game_.team_match() ? 600U : 240U}),
      server_(
          scheduler_, [this](auto token, const auto &name) { return admit(token, name); },
          [this](auto id) { return snapshot(id); },
          [this](auto id, auto seq, auto bytes) { input(id, seq, bytes); },
          [this, observe = std::move(observe)](const ConnectionObservation &event) {
              if (!observe)
                  return;
              const auto it =
                  event.actor ? game_.squad_.find(seat_for(*event.actor)) : game_.squad_.end();
              const auto user = event.actor ? sessions_.find(*event.actor) : sessions_.end();
              observe(event, it == game_.squad_.end() ? nullptr : &it->second,
                      user == sessions_.end() ? 0 : user->second.receivedSequence);
          }) {
    if (arena_.uplink() && (dedicated || featured || address != "127.0.0.1"))
        throw std::invalid_argument("Uplink is a solo match");
    if (!server_.listen(port, address))
        throw std::runtime_error("Cannot bind host. Check local IPv4 and port.");
    if (!dedicated) {
        const auto token = scheduler_.issue_invite(10000, 120ULL * 86400).token;
        invite_ =
            birch::identity::encode_opaque_invite({std::string(address), server_.port(), token});
    }
    game_.harborTime = mode == Mode::roam ? time : HarborTime::day;
    if (mode == Mode::assault) {
        lobby_.room = assaultVisit;
        lobby_.minPlayers = 1;
        lobby_.capacity = assault::MatchState::pilots;
        lobby_.joinInProgress = true;
        reset_assault_room();
    } else if (mode == Mode::domination) {
        game_.match_.featured = featured;
        game_.domArenas_[size_t(startMap)] = &arena_;
        if (!featured && !arena_.heavenfall() && !arena_.uplink()) {
            for (auto map : Match::rotation) {
                if (map == startMap)
                    continue;
                auto &other = rotationArenas_[size_t(map)];
                other = std::make_unique<Arena>(host_layout(map));
                game_.domArenas_[size_t(map)] = other.get();
            }
        }
        lobby_.room = downtownVisit;
        lobby_.minPlayers = 1;
        lobby_.capacity = arena_.uplink() ? 1 : Match::capacity(startMap);
        lobby_.joinInProgress = true;
        game_.match_.online = dedicated;
        game_.start_match();
        if (arena_.uplink() && time != HarborTime::cycle)
            game_.harborTime = time;
    } else
        game_.populate_basin();
}

void BasinHost::reset_assault_room() {
    auto &match = game_.match_;
    const auto round = match.round + 1;
    const auto tick = game_.tick_;
    const auto roster = match.roster;
    if (match.online) {
        game_.restart(Chassis::pilot);
        game_.tick_ = tick;
        game_.assault_->stageStart = tick;
    }
    match.round = round;
    match.online = true;
    game_.replace_seat(1, {});
    for (const auto &[actor, session] : sessions_) {
        const auto &old = roster[session.seat];
        game_.replace_seat(session.seat, session.pilot.name, old.next);
        match.roster[session.seat].disconnected = old.disconnected;
    }
}

std::uint64_t BasinHost::seat_for(std::uint64_t actor) const {
    if (!game_.team_match())
        return actor;
    const auto it = sessions_.find(actor);
    return it == sessions_.end() ? 0 : it->second.seat;
}

bool BasinHost::name_in_use(std::string_view name) const {
    // The ticket and its admitted session are exchanged on this same host tick.
    // Include disconnected players until the scheduler ends their resume window.
    const auto fold = [](char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : int(c); };
    const auto matches = [&](const Pilot &pilot) {
        return std::ranges::equal(pilot.name, name, std::ranges::equal_to{}, fold, fold);
    };
    for (const auto &[token, ticket] : pending_)
        if (scheduler_.host_tick() <= ticket.expiry && matches(ticket.pilot))
            return true;
    for (const auto &[actor, session] : sessions_)
        if (matches(session.pilot)) {
            const auto life = scheduler_.session_lifecycle(session.id);
            if (life && *life != SessionLifecycle::detached)
                return true;
        }
    return false;
}

std::optional<std::uint64_t> BasinHost::issue_ticket(std::uint64_t account, std::string_view name) {
    if (!invite_.empty() || !account || !birch::identity::valid_player_name(name) ||
        pending_.size() + sessions_.size() >=
            (game_.team_match() ? unsigned(game_.pilot_capacity()) : partySize))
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
    if (game_.team_match() && !lobby_.accepts_member())
        return {};
    auto result = scheduler_.admit_guest(token, std::move(name), nextActor_);
    if (result.grant) {
        auto actor = nextActor_++;
        pending_.erase(token);
        sessions_.emplace(actor, Session{result.grant->session, std::move(pilot), 0,
                                         result.grant->controlGeneration});
        if (game_.team_match()) {
            std::array<int, 2> count{};
            for (const auto &[key, v] : sessions_)
                if (v.seat)
                    ++count[DominationMatch::team(v.seat)];
            int seat = count[0] <= count[1] ? 1 : 2;
            while (game_.match_.roster[seat].human)
                seat += 2;
            auto &session = sessions_.at(actor);
            session.seat = seat;
            const auto label =
                invite_.empty() ? session.pilot.name : "Pilot " + std::to_string(seat);
            if (game_.assault_)
                game_.replace_seat(seat, label, Loadout{});
            else if (game_.match_.live() && !game_.match_.deathmatch) {
                // Reserve the existing bot. Only a confirmed arrival replaces its body.
                auto &s = game_.match_.roster[seat];
                s.human = true;
                s.ready = false;
                s.name = label;
                s.spawn.kind = Match::Spawn::Kind::joining;
            } else
                game_.replace_seat(seat, label);
            // Authenticated admission readies the transport. The game keeps
            // a bot on duty until this pilot confirms their loadout.
            lobby_.members.push_back({actor, label, true, true});
            ++lobby_.revision;
            return result;
        }
        unsigned pad = 0;
        while (std::ranges::any_of(game_.squad_, [&](const auto &entry) {
            return entry.first < parkedBase && entry.second.pad == pad;
        }))
            ++pad;
        auto &slot = game_.squad_[actor];
        slot.pad = pad;
        slot.deployment = static_cast<int>(Chassis::medium);
        game_.add_member(actor);
        slot.player.callsign =
            invite_.empty() ? sessions_.at(actor).pilot.name : "Pilot " + std::to_string(actor);
    }
    return result;
}
BasinHost::Session &BasinHost::controller(std::uint64_t actor) {
    auto &session = sessions_.at(actor);
    const auto generation = scheduler_.session_control_generation(session.id).value();
    if (generation != session.generation) {
        // Resume can replace a live controller between simulation steps. The first
        // snapshot for the new grant must not include the old grant's input.
        session.generation = generation;
        session.receivedSequence = session.resolvedSequence = 0;
        auto &slot = game_.squad_.at(seat_for(actor));
        slot.input = {};
        slot.player.targeting = false;
        slot.deployment = -1;
        slot.idle = 0;
        if (game_.team_match()) {
            game_.bots_[session.seat] = {};
            game_.match_.roster[session.seat].disconnected = false;
            game_.match_.roster[session.seat].spawn.cancel();
        }
    }
    return session;
}

void BasinHost::input(SessionId id, std::uint32_t seq, std::span<const std::byte> bytes) {
    const auto actor = scheduler_.session_actor(id);
    const bool dom = game_.team_match();
    if (!actor || !game_.squad_.contains(seat_for(*actor)) || bytes.size() != (dom ? 64 : 52))
        return;
    auto &session = controller(*actor);
    auto &slot = game_.squad_.at(seat_for(*actor));
    try {
        Reader r{bytes};
        if (r.word() != input_protocol(game_))
            return;
        Input i;
        i.forward = r.scalar(1);
        i.right = r.scalar(1);
        i.lift = r.scalar(1);
        i.yawDelta = r.scalar(8);
        i.pitchDelta = r.scalar(8);
        i.weapon = static_cast<int>(r.word(pilotSlots)) - 1;
        const int deploy = static_cast<int>(r.word(deploymentCount)) - 1;
        const auto bits = r.word();
        const birch::EntityHandle controlled{r.word(), r.word()};
        const float strikeX = r.scalar(Arena::extent), strikeZ = r.scalar(Arena::extent);
        const bool targeting = bits & (1U << 25);
        if ((targeting && (std::abs(i.yawDelta) > 1.F || std::abs(i.pitchDelta) > 1.F)))
            return;
        // Collapse packets in a tick to the latest axes, retaining press edges.
        // A deployment changes the recipient of input. Never carry pending edges
        // (especially a mode toggle) from the previous chassis into it.
        const Input prev = deploy < 0 ? slot.input : Input{};
        i.callDrop = (bits & (1u << 27)) || (slot.deployment >= 0 && deploy < 0 && prev.callDrop);
        i.melee = (bits & (1u << 26)) || prev.melee;
        i.interact = (bits & (1 << 18)) != 0;
        i.eject = (bits & (1 << 19)) || prev.eject;
        if (dom) {
            i.loadout = int(r.word(Loadout::limit)) - 1;
            if (i.loadout < 0)
                i.loadout = prev.loadout;
            else if (!Loadout::unpack(i.loadout).valid())
                return;
            const auto round = r.word();
            const auto phase = r.word(0xff);
            const int choice = int((phase >> 4) & 7) - 1;
            if (choice > Match::home)
                return;
            const auto &match = game_.match_;
            if (round != match.round || (phase & 7) > unsigned(DominationMatch::Stage::results))
                return;
            // Clients poll but do not send gameplay input while publishing a different map.
            // Their first packet for this round hands the covered seat back to its owner.
            if (controlled == slot.entity)
                game_.match_.roster[session.seat].awaitingMap = false;
            if (!match.live() || (phase & 7) != unsigned(match.stage)) {
                session.receivedSequence = seq;
                if (controlled == slot.entity) {
                    slot.input.loadout = i.loadout;
                    slot.input.restart |= !match.online && match.results() && (phase & 8) &&
                                          (phase & 7) == unsigned(match.stage);
                }
                return;
            }
            if (phase & 128) {
                if (!game_.assault_ && controlled == slot.entity)
                    session.seat = game_.switch_team(session.seat);
                session.receivedSequence = seq;
                return;
            }
            i.spawnChoice = choice < 0 ? prev.spawnChoice : choice;
            if (match.roster[session.seat].spawn.joining()) {
                // The reservation belongs to the connection, not the bot's current
                // chassis. Its body may change between showing and confirming a kit.
                slot.input.loadout = i.loadout;
                slot.input.spawnChoice = i.spawnChoice;
                session.receivedSequence = seq;
                return;
            }
        }
        i.fire = (bits & 1) || (!slot.idle && prev.fire);
        i.focus = bits & 2;
        i.sprint = bits & 4;
        i.jump = (bits & 8) || prev.jump;
        i.reload = (bits & 16) || prev.reload;
        i.grapple = (bits & 1024) || prev.grapple;
        i.lurch = (bits & 2048) || prev.lurch;
        i.slide = (bits & 32) || prev.slide;
        i.slideHeld = bits & 4096;
        i.freeLook = bits & (1U << 13);
        i.nightVision = (bits & (1U << 14)) || prev.nightVision;
        i.track = (bits & (1U << 15)) || prev.track;
        i.cycleTarget = (bits & (1U << 16)) || prev.cycleTarget;
        i.skipCam = (bits & (1U << 17)) || prev.skipCam;
        i.toggleCamera = (bits & 64) || prev.toggleCamera;
        for (unsigned j = 0; j < 3; ++j)
            i.ability[j] = (bits & (128u << j)) || prev.ability[j];
        // A menu confirmation and a view turn have different coordinate
        // systems. Delayed clicks cannot trigger a weapon or a new deployment.
        if (controlled != slot.entity || targeting != slot.player.targeting) {
            session.receivedSequence = seq;
            return;
        }
        if (deploy < 0 && slot.deployment < 0) {
            // Domination resolves G from the confirmed kit. Only co-op sends a selection.
            const bool useEquipped = bits & (1U << 28);
            const int ordnance = int(bits >> 30);
            i.grenade = useEquipped || prev.grenade;
            if (!dom && i.grenade)
                i.grenadeSlot = prev.grenade ? prev.grenadeSlot : ordnance;
            i.grenadeHeld = bits & (1U << 29);
            i.smoke = (!useEquipped && ordnance == Loadout::smokeSlot) || prev.smoke;
            i.core = (bits & (1U << 20)) || prev.core;
            i.flare = (bits & (1U << 21)) || prev.flare;
            i.orbit = (bits & (1U << 22)) || prev.orbit;
            if (targeting) {
                const bool confirm = bits & (1U << 23);
                i.cancelStrike = (bits & (1U << 24)) || prev.cancelStrike;
                i.confirmStrike = !i.cancelStrike && (confirm || prev.confirmStrike);
                i.strikeX = confirm ? strikeX : prev.strikeX;
                i.strikeZ = confirm ? strikeZ : prev.strikeZ;
                i.fire = i.focus = false;
            }
        } else
            i.ability = {};
        if (i.weapon < 0)
            i.weapon = prev.weapon;
        if (!targeting && !is_aircraft(slot.player.chassis) && deploy < 0 && slot.deployment < 0) {
            if (slot.player.chassis == Chassis::pilot) {
                // A reversal after pulling out recoil or reaching a pitch stop cannot
                // be reconstructed from summed deltas. Commit only at the fixed step.
                i.pilotLook = prev.pilotLook.value_or(LookAngles(slot.player));
                i.pilotLook->turn_pilot(i.yawDelta, i.pitchDelta, true);
                i.pitchDelta += prev.pitchDelta;
            } else {
                const float pitch = flight::look_pitch(slot.player, prev.pitchDelta);
                i.pitchDelta = flight::ground_pitch(pitch, i.pitchDelta) - slot.player.pitch;
            }
        } else
            i.pitchDelta += prev.pitchDelta;
        i.yawDelta += prev.yawDelta;
        if (deploy >= 0)
            slot.deployment = deploy;
        slot.input = i;
        slot.idle = 0;
        session.receivedSequence = seq;
    } catch (const std::runtime_error &) {
        return;
    }
}

void BasinHost::step_game() {
    auto &match=game_.match_;
    const bool live = match.live();
    game_.careerEvents_.clear();
    game_.collectCareer_ = bool(onReward);
    if (game_.assault_ && game_.phase_ != Phase::active) {
        if (++game_.tick_ - game_.assault_->stageStart >= 10 * 60)
            reset_assault_room();
        return;
    }
    game_.step_basin();
    if (game_.assault_ && game_.phase_ != Phase::active)
        game_.assault_->stageStart = game_.tick_;
    if (onReward)
        for (const auto &[actor, session] : sessions_) {
            // A local AI host credits its first pilot only, never a LAN guest.
            if (!session.pilot.account && actor != 1)
                continue;
            for (const auto &reward : game_.careerEvents_)
                if (reward.seat == session.seat)
                    onReward(session.pilot.account, match.round, reward.gun, reward.kind);
            const auto &s = match.roster[session.seat];
            if (live && match.results() && s.participated && !s.disconnected && !s.awaitingMap)
                onReward(session.pilot.account, match.round, -1,
                         match.winner == DominationMatch::team(session.seat) ? 5 : 4);
        }
    // A completed step has consumed the batch, or explicitly discarded it
    // (death, bot takeover, intermission). Receipt alone never advances the ACK.
    for (auto &[actor, session] : sessions_)
        session.resolvedSequence = session.receivedSequence;
}

void BasinHost::pump() {
    std::erase_if(pending_,
                  [&](const auto &entry) { return scheduler_.host_tick() > entry.second.expiry; });
    const bool simulate = scheduler_.host_tick() % simulationDivisor == 0;
    server_.pump_and_step(
        [this](birch::GrowthTick) {
            if (game_.team_match()) {
                for (auto it = sessions_.begin(); it != sessions_.end();) {
                    auto &[actor, session] = *it;
                    auto life = scheduler_.session_lifecycle(session.id);
                    auto row = std::ranges::find(lobby_.members, actor, &LobbyMember::id);
                    if (!life || *life == SessionLifecycle::detached) {
                        game_.replace_seat(session.seat, {});
                        lobby_.members.erase(row);
                        ++lobby_.revision;
                        it = sessions_.erase(it);
                        continue;
                    }
                    const bool connected = *life == SessionLifecycle::connected;
                    if (row->connected != connected) {
                        row->ready = row->connected = connected;
                        if (!connected) {
                            auto &slot = game_.squad_.at(session.seat);
                            game_.bots_[session.seat] = {};
                            slot.input = {};
                            slot.player.targeting = false;
                            slot.deployment = -1;
                        }
                        ++lobby_.revision;
                    }
                    auto &seat = game_.match_.roster[session.seat];
                    seat.disconnected = !connected;
                    ++it;
                }
                if (sessions_.empty() && lobby_.start) {
                    lobby_.start.reset();
                    if (game_.assault_) {
                        reset_assault_room();
                        return;
                    }
                    if (game_.match_.online && !game_.match_.featured && !game_.match_.station() &&
                        !game_.match_.mini_deathmatch())
                        game_.set_arena(*game_.domArenas_[size_t(opening_map(true, {}))]);
                    game_.start_match();
                }
                if (!lobby_.start && lobby_.can_start()) {
                    // Handoff on the existing authenticated game stream.
                    const auto start = lobby_.begin(scheduler_.host_tick());
                    if (start != LobbyError::none)
                        return;
                }
                if (lobby_.start)
                    step_game();
                else
                    ++game_.tick_;
                return;
            }
            std::erase_if(sessions_, [&](const auto &entry) {
                if (scheduler_.session_lifecycle(entry.second.id) == SessionLifecycle::connected)
                    return false;
                scheduler_.detach_permanent(entry.second.id);
                game_.remove_member(entry.first);
                return true;
            });
            step_game();
        },
        simulate, true);
}
void BasinHost::run(std::stop_token stop) {
    HostTickPacer clock(120);
    while (!stop.stop_requested()) {
        clock.wait();
        pump();
    }
}
GameSnapshotWire BasinHost::snapshot(SessionId id) {
    const auto owner = scheduler_.session_actor(id).value();
    const auto &session = controller(owner);
    const auto actor = seat_for(owner);
    const auto &slot = game_.squad_.at(actor);
    const auto &p = slot.player;
    Writer pub, own;
    if (game_.mission().olympus())
        own.datum = olympus::wireDatum;
    pub.bytes.reserve(publicBudget);
    own.bytes.reserve(payloadLimit);
    const bool dom = game_.team_match();
    pub.word(dom ? input_protocol(game_) : invite_.empty() ? namedSquadProtocol : protocol);
    pub.word(game_.tick());
    pub.word(static_cast<unsigned>(game_.harborTime));
    pub.word(game_.assault_ ? game_.match_.roster[actor].kills : game_.kills());
    if (dom) {
        if (game_.assault_) {
            pub.assaultRoom = own.assaultRoom = true;
            write_assault(pub, game_, int(actor));
        } else
            write_match(pub, game_.match_, int(actor));
        write_team_feed(pub, game_.match_);
        write_team_actors(pub, own, game_.match_, int(actor), game_.squad_);
        write_doubles(pub, game_);
    } else {
        pub.word(slot.pad + 1 + (game_.mission().eden() ? 8u : 0u));
        for (unsigned n = 1; n <= partySize; ++n) {
            const auto &s = game_.match_.roster[n];
            pub.word(unsigned(s.drop) | unsigned(s.vehicle) << 8);
            pub.compact(s.landing);
        }
        pub.word(static_cast<unsigned>(game_.squad_.size() - 1));
        for (const auto &[other, member] : game_.squad_)
            if (other != actor) {
                pub.word(other >= parkedBase ? 0x80000000u + unsigned(other - parkedBase)
                                             : static_cast<unsigned>(other));
                pub.pose(member.player);
                if (invite_.empty())
                    pub.name(member.player.callsign);
            }
    }
    // Retain the subjects of an orbit camera, even above a crowded district.
    auto units = nearest(
        game_.defenders_, p, [](const Defender &u) { return u.feet; }, maxUnits,
        [&](const Defender &u) {
            return std::find(p.tracked.begin(), p.tracked.begin() + p.targetCount, u.id) !=
                   p.tracked.begin() + p.targetCount;
        });
    pub.word(static_cast<unsigned>(units.size()));
    for (auto *u : units) {
        pub.word(u->id.index);
        pub.word(u->id.generation);
        // Only a bar is drawn for a defender. Keep 1/64 HP precision in the
        // spare flag bits so all 56 defenders still fit beside the airspace.
        const auto charge = static_cast<unsigned>(std::lround(u->shields.charge * 64.F));
        pub.word(static_cast<unsigned>(u->unit) | (u->shield ? 4 : 0) |
                 (static_cast<unsigned>(u->tactic) << 3) | (unsigned(u->muzzleFlash) << 5) |
                 (charge << 8));
        pub.vec(u->feet);
        pub.scalar(u->yaw);
        pub.scalar(u->health);
    }
    pub.word(game_.relay_.remaining);
    const auto alive = [](const Drone &d) { return d.health > 0.F; };
    pub.word(static_cast<unsigned>(std::ranges::count_if(game_.drones_, alive)));
    for (const auto &d : game_.drones_) {
        if (!alive(d))
            continue;
        auto &out = pub.bytes.size() + (dom ? matchDroneBytes : droneBytes) <= publicBudget ? pub : own;
        if (dom) {
            write_match_drone(out, d);
            continue;
        }
        out.byte(d.slot | (d.diving ? 128 : 0));
        out.word(d.id.index);
        out.word(d.id.generation);
        out.compact(d.position);
        out.compact(d.velocity);
        out.scalar(d.health);
    }
    Reader::require(game_.effects_.size() <= FieldEffect::capacity);
    const auto fields = static_cast<unsigned>(game_.effects_.size());
    if (dom)
        for (const auto &t : game_.transports_) {
            own.byte(t.phase);
            if (t.phase == Transport::idle)
                continue;
            own.point(t.position);
            own.hp(t.hull);
            own.hp(t.shield);
            own.half(t.age);
            own.half(t.stall);
            own.byte(t.doors);
            own.byte(t.count);
            own.byte(t.released);
            if (!t.carrier)
                for (int j = 0; j < 2; ++j) {
                    own.byte(t.riders[j].actor);
                    own.hp(t.position.y - t.feet[j].y);
                    own.hp(t.riders[j].actor ? t.position.y - t.riders[j].height : 0);
                }
        }
    if (dom) {
        const auto &ability = game_.ability(int(actor));
        own.half(unsigned(std::max(0, ability.readyAt - game_.tick())));
        own.half(ability.recharge);
        own.half(unsigned(std::max(0, p.jamUntil - game_.tick())));
        unsigned active = 0, jammed = 0;
        for (int n = 1; n <= game_.pilot_capacity(); ++n) {
            if (game_.ability(n).activeUntil > game_.tick())
                active |= 1u << (n - 1);
            if (game_.squad_.at(n).player.jamUntil > game_.tick())
                jammed |= 1u << (n - 1);
        }
        own.word(active);
        own.word(jammed);
        for (int start = 1; start <= Match::lastActor; start += 32) {
            unsigned burning = 0;
            for (int n = start; n < start + 32; ++n) {
                const auto it = game_.squad_.find(n);
                if (it != game_.squad_.end() && it->second.player.burnUntil > game_.tick())
                    burning |= 1u << (n - start);
            }
            own.word(burning);
        }
        for (int n = Match::team(int(actor)) ? 1 : 2; n <= Game::lastDouble; n += 2)
            own.byte(game_.reveal_time(int(actor), n));
    }
    if (dom)
        for (const auto &c : game_.convoys_)
            write_convoy(own, c);
    const auto limits = snapshot_limits(fields, static_cast<unsigned>(own.bytes.size()), dom);
    own.word(fields);
    for (const auto &field : game_.effects_) {
        const int age = game_.tick() - field.start;
        Reader::require(age >= 0 && age <= 128 * 60);
        const auto durability = unsigned(std::ceil(std::max(0.F, field.durability)));
        if (dom) {
            static_assert(unsigned(FieldKind::smoke) < 8);
            Reader::require(durability <= 100);
            own.half(unsigned(field.kind) | unsigned(age) << 3);
            own.byte(durability);
        } else
            own.word(unsigned(field.kind) | unsigned(age) << 8 | durability << 22);
        own.point(field.point);
        own.word(field.seed);
    }
    auto shots = nearest(
        game_.projectiles_, p, [](const Projectile &s) { return s.position; }, limits.shots,
        [&](const Projectile &s) { return s.target == slot.entity || s.source == slot.entity; });
    own.word(static_cast<unsigned>(shots.size()));
    for (auto *s : shots) {
        own.word(static_cast<unsigned>(s->kind) | static_cast<unsigned>(s->effect) << 2);
        own.point(s->position);
        own.compact(s->velocity);
        own.scalar(s->size);
        static_assert(stickyFuseTicks <= 255);
        own.color(s->color, s->effect == ShotKind::sticky ? unsigned(s->life) : 0U);
    }
    own.word(session.resolvedSequence);
    own.word(slot.entity.index);
    own.word(slot.entity.generation);
    own.pose(p);
    own.instruments(p);

    // Keep the private snapshot the same size by sharing the camera flag's word.
    const int equipTicks = dom && game_.match_.live() ? game_.equip_window_ticks(int(actor)) : 0;
    own.word(int(p.firstPerson) | (equipTicks << 1));
    if (dom) {
        const auto &spawn = game_.match_.roster[actor].spawn;
        own.word(unsigned(spawn.kind) | unsigned(spawn.location + 1) << 2 |
                 unsigned(spawn.descent) << 5);
        if (spawn.descent)
            own.point(spawn.feet);
    }
    own.word(p.ammo);
    own.word(p.reloadTicks);
    own.word(p.equipTicks);
    own.word(p.selected);
    own.word(p.previousWeapon);
    own.word(p.damageFlash);
    own.word(p.breakFlash);
    own.word(p.shields.delay);
    for (const auto &hit : p.incoming) {
        const bool visible = hit.visible(game_.tick());
        own.word(visible ? hit.tick : 0);
        own.vec(visible ? hit.direction : Vec3{});
    }
    // An owner can receive several snapshots together. Preserve the recent
    // confirmations on that player's clock through the newest snapshot.
    for (size_t i = 0; i < p.hits.ticks.size(); ++i) {
        const int hit = p.hits.ticks[i];
        const bool recent = hit > 0 && game_.tick() - hit < HitPulses::lifetime;
        own.word(recent ? hit : 0);
        own.word(recent ? static_cast<unsigned>(p.hits.kinds[i]) : 0);
    }
    own.word(p.hook.cooldown);
    own.word(p.hook.latchTick);
    own.scalar(p.traversal.slidePose);
    own.word(p.lurch.stamina);
    const auto *score = dom ? &game_.match_.roster[actor] : nullptr;
    own.word(score ? score->points : p.points);
    if (score)
        own.awards(score->awards, session.pilot.account != 0);
    else
        for (const auto &a : std::span(p.awards).first<squadAwards>()) {
            own.word(a.points);
            own.word(a.tick);
        }
    own.word(p.jumpPrep | p.fragFuse << 8);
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
    own.word(static_cast<int>(s.primary) | s.ability << 1 | (s.hit != 0) << 2 | s.hurt << 3 |
             s.reload << 4 | s.footfall << 5 | (s.blast || localBlast) << 6 |
             (slot.input.focus && p.can_focus()) << 7 |
             (game_.sounds_.incoming && lengthSquared(game_.sounds_.hostilePort - p.feet) < 90 * 90)
                 << 8 |
             s.shieldBreak << 9);
    own.vec(game_.sounds_.hostilePort);
    std::vector<const Tracer *> tracers;
    constexpr float tracerInterestSq = 820.F * 820.F;
    const auto tracer_distance_sq = [&](const Tracer &t) {
        const auto [a, b] = t.segment();
        const auto ab = b - a;
        const float lenSq = lengthSquared(ab);
        const float u = lenSq > 1.e-6F ? std::clamp(dot(p.feet - a, ab) / lenSq, 0.F, 1.F) : 0.F;
        return lengthSquared((a + ab * u) - p.feet);
    };
    const auto tracer_rank = [&](const Tracer *t) {
        const int tier = t->source == slot.entity               ? 0
                         : (t->source.generation || t->laser()) ? 1
                                                                : 2;
        return std::pair{tier, tracer_distance_sq(*t)};
    };
    for (const auto &t : game_.tracers_)
        if (t.source == slot.entity || tracer_distance_sq(t) < tracerInterestSq)
            tracers.push_back(&t);
    const auto tracerLimit = limits.tracers;
    if (tracers.size() > tracerLimit) {
        std::nth_element(
            tracers.begin(), tracers.begin() + tracerLimit, tracers.end(),
            [&](const Tracer *a, const Tracer *b) { return tracer_rank(a) < tracer_rank(b); });
        tracers.resize(tracerLimit);
    }
    own.word(static_cast<unsigned>(tracers.size()));
    for (auto *t : tracers) {
        const auto [tail, tip] = t->segment();
        own.vec(tail);
        own.vec(tip);
        const bool local = t->source == slot.entity && (t->age == 0 || t->trail == Trail::beam);
        // Four trail bits, three for the remaining beam frames and one for ownership.
        static_assert(Tracer::beamTicks <= 8 && static_cast<unsigned>(Trail::targeting) < 16);
        const auto life = t->trail == Trail::beam ? unsigned(t->life - 1) : 0U;
        own.color(t->color, static_cast<unsigned>(t->trail) | life << 4 | unsigned(local) << 7);
        own.scalar(t->width);
        own.scalar(t->span);
    }
    auto bursts =
        nearest(game_.bursts_, p, [](const Burst &b) { return b.position; }, limits.bursts,
                [&](const Burst &b) {
                    return b.contact == Contact::jamWave &&
                           lengthSquared(b.position - p.feet) < ViperKit::jammer * ViperKit::jammer;
                });
    own.word(static_cast<unsigned>(bursts.size()));
    for (auto *b : bursts) {
        own.vec(b->position);
        own.color(b->color, static_cast<unsigned>(b->contact));
        own.scalar(b->radius);
        const auto life = game_.assault_ && tank_blast(*b)
                              ? effect_ticks(b->life, b->duration, Burst::impactTicks)
                              : b->life;
        own.word(life);
    }
    auto deaths =
        nearest(game_.deaths_, p, [](const TitanDeath &d) { return d.feet; }, TitanDeath::capacity);
    own.word(static_cast<unsigned>(deaths.size()));
    for (auto *d : deaths) {
        own.vec(d->feet);
        own.scalar(d->yaw);
        own.word(static_cast<unsigned>(d->chassis) | d->hostile << 4 | d->explosion << 5);
        own.word(d->seed);
        own.word(d->age);
    }
    Reader::require(pub.bytes.size() <= (dom ? payloadLimit : publicBudget) &&
                    own.bytes.size() <= payloadLimit);
    return {static_cast<std::uint64_t>(game_.tick()), visit_for(game_), std::move(pub.bytes),
            std::move(own.bytes)};
}

BasinClient::BasinClient(Arena &arena, std::string_view invite) : BasinClient(arena) {
    const auto ref = birch::identity::decode_opaque_invite(invite);
    if (!ref)
        throw std::runtime_error("Copy a Bit Titans invite first.");
    address_ = ref->host;
    port_ = ref->port;
    if (!socket_.connect_nonblocking(ref->host, ref->port) ||
        !socket_.enqueue_join(ref->inviteToken, "Pilot"))
        throw std::runtime_error("Could not reach the match.");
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
            resuming_ = false;
            if (!grant_ || grant_->visit != visit_for(view))
                throw std::runtime_error("Wrong game or version.");
        } else if (message->type == kMsgGameSnapshot) {
            auto snap = decode_game_snapshot(message->body);
            if (!grant_ || !snap || snap->visit != grant_->visit)
                throw std::runtime_error("Invalid host update.");
            if (received_ && snap->revision <= static_cast<unsigned>(view.tick()))
                continue;
            apply(*snap);
            publicBytes = static_cast<unsigned>(snap->publicPayload.size());
            privateBytes = static_cast<unsigned>(snap->privatePayload.size());
            // A frame may drain several snapshots when rendering below 60 Hz.
            const auto &s = view.sounds();
            cues.primary |= s.primary;
            cues.ability |= s.ability;
            cues.hurt |= s.hurt;
            // Do not carry an old break across a redeployment or a long pause.
            cues.shieldBreak = s.shieldBreak || (cues.shieldBreak && view.player_.breakFlash);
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
    if (!socket_.is_connected() && !socket_.is_connecting()) {
        if (socket_.close_reason() == ConnectionClose::protocol)
            throw std::runtime_error("Connection lost. Invalid network frame.");
        const auto now = std::chrono::steady_clock::now();
        if (view.team_match() && grant_ && now - last_ < std::chrono::seconds(5)) {
            pending_.clear();
            resuming_ = true;
            if (now >= retry_) {
                retry_ = now + std::chrono::milliseconds(200);
                socket_.disconnect();
                if (socket_.connect_nonblocking(address_, port_) &&
                    !socket_.enqueue_resume(grant_->session, grant_->resumeProof.token))
                    socket_.disconnect();
            }
            return false;
        }
        if (socket_.close_reason() == ConnectionClose::eof)
            throw std::runtime_error("Connection to the match closed.");
        throw std::runtime_error("Connection lost. Check the host and invite.");
    }
    // Pausing Uplink also stops its in-process host. Keep the initial join deadline.
    if ((!received_ || !view.mission().uplink()) &&
        std::chrono::steady_clock::now() - last_ > std::chrono::seconds(6))
        throw std::runtime_error("Connection timed out. No host updates for 6 seconds.");
    // The final owner history carries the current deployment and its unexpired
    // confirmations. Intermediate snapshots may describe an older deployment.
    if (updated && previousTick >= 0)
        cues.hit = view.player_.hits.fresh_since(previousTick, view.tick());
    view.sounds_ = cues;
    return updated;
}

void BasinClient::Look::apply(Player &player) const {
    flight::predict_look(player, yaw, pitch, freeLook).apply(player);
}

void BasinClient::set_arena(Arena &next) {
    view.set_arena(next);
    last_ = std::chrono::steady_clock::now();
}

void BasinClient::send(Input i, int deployment) {
    if (!received_ || resuming_)
        return;
    if (!socket_.enqueue_actor_input(prepare_input(i, deployment)))
        throw std::runtime_error("Connection too slow.");
    socket_.pump_io();
}

ActorInputWire BasinClient::prepare_input(Input i, int deployment) {
    if (pending_.size() >= 360)
        throw std::runtime_error("Host stopped responding.");
    if (!view.team_match() && view.phase_ == Phase::defeat && is_aircraft(view.player_.chassis)) {
        if (view.player_.wreckTicks)
            deployment = -1;
        i = {.restart = i.restart && !view.player_.wreckTicks, .skipCam = i.skipCam};
    }
    if (view.team_match() && !view.match().live()) {
        const int kit = i.loadout;
        const bool replay = i.restart && view.match().results();
        i = {};
        i.loadout = kit;
        i.restart = replay;
        deployment = -1;
    }
    Writer w;
    const bool targeting = view.player_.targeting;
    w.word(input_protocol(view));
    w.scalar(i.forward);
    w.scalar(i.right);
    w.scalar(i.lift);
    const auto limit = targeting ? 1.F : 8.F;
    i.yawDelta = std::clamp(i.yawDelta, -limit, limit);
    i.pitchDelta = std::clamp(i.pitchDelta, -limit, limit);
    w.scalar(i.yawDelta);
    w.scalar(i.pitchDelta);
    w.word(i.weapon + 1);
    w.word((i.restart && !view.team_match() ? static_cast<int>(view.player_.chassis) : deployment) +
           1);
    w.word(static_cast<int>(i.fire) | i.focus << 1 | i.sprint << 2 | i.jump << 3 | i.reload << 4 |
           i.slide << 5 | i.toggleCamera << 6 | i.ability[0] << 7 | i.ability[1] << 8 |
           i.ability[2] << 9 | i.grapple << 10 | i.lurch << 11 | i.slideHeld << 12 |
           i.freeLook << 13 | i.nightVision << 14 | i.track << 15 | i.cycleTarget << 16 |
           i.skipCam << 17 | i.interact << 18 | i.eject << 19 | i.core << 20 | i.flare << 21 |
           i.orbit << 22 | i.confirmStrike << 23 | i.cancelStrike << 24 | targeting << 25 |
           i.melee << 26 | i.callDrop << 27 | i.grenade << 28 | i.grenadeHeld << 29 |
           unsigned(i.grenade ? i.grenadeSlot : i.smoke ? Loadout::smokeSlot : 0) << 30);
    w.word(controlled_.index);
    w.word(controlled_.generation);
    w.scalar(i.confirmStrike ? i.strikeX : 0.F);
    w.scalar(i.confirmStrike ? i.strikeZ : 0.F);
    if (view.team_match()) {
        w.word(i.loadout + 1);
        w.word(view.match().round);
        w.word(unsigned(view.match().stage) | unsigned(i.restart) << 3 |
               unsigned(i.spawnChoice + 1) << 4 | unsigned(i.switchTeam) << 7);
    }
    // Local camera response is immediate. Reapply only look deltas the host
    // has not yet acknowledged when the next authoritative pose arrives.
    ++sequence_;
    if (!targeting) {
        pending_.push_back({sequence_, i.yawDelta, i.pitchDelta, i.freeLook, controlled_});
        if (view.player_.armor > 0)
            pending_.back().apply(view.player_);
    }
    return {grant_->controlGeneration, grant_->visit, sequence_, std::move(w.bytes)};
}
void BasinClient::apply(const GameSnapshotWire &snapshot) {
    const int previousTick = view.tick();
    Reader pub{snapshot.publicPayload}, own{snapshot.privatePayload};
    const auto format = pub.word();
    if (view.team_match() ? format != input_protocol(view)
                          : (format != protocol && format != namedSquadProtocol))
        throw std::runtime_error("Incompatible match. Use the same Bit Titans build as the host.");
    const auto tick = pub.word(0x7fffffff);
    if (view.team_match() && tick < unsigned(previousTick))
        return;
    view.tick_ = tick;
    if (view.mission().roam())
        view.match_.elapsed = view.tick_;
    view.harborTime = static_cast<HarborTime>(pub.word(static_cast<unsigned>(HarborTime::cycle)));
    Reader::require(snapshot.revision == static_cast<unsigned>(view.tick_));
    view.kills_ = pub.word(0x7fffffff);
    auto allies = std::move(view.allies_);
    view.allies_.clear();
    int critical = 0;
    if (view.team_match()) {
        const auto previousMap = view.match_.map;
        const auto previousRound = view.match_.round;
        if (view.assault_) {
            pub.assaultRoom = own.assaultRoom = true;
            view.phase_ =
                read_assault(pub, view.match_, *view.assault_, view.tick_, view.arena_->physics());
        } else
            read_match(pub, view.match_);
        read_team_feed(pub, view.match_);
        critical = read_team_actors(pub, own, view.match_, view.allies_, allies,
                                    view.tick_ - previousTick, previousMap, previousRound);
        own.datum = pub.datum;
        read_doubles(pub, view.match_, view.tick_, view.doubles_);
    } else {
        const auto room = pub.word(8 + partySize);
        view.match_.map = room & 8 ? Match::Map::eden : Match::Map::downtown;
        view.match_.local = int(room & 7);
        Reader::require(view.match_.local >= 1 && view.match_.local <= int(partySize));
        for (unsigned n = 1; n <= partySize; ++n) {
            auto &s = view.match_.roster[n];
            auto bits = pub.word(0xfff);
            Reader::require((bits >> 8) < deploymentCount);
            s.drop = bits & 255;
            s.vehicle = Chassis(bits >> 8);
            s.landing = pub.compact();
        }
        for (auto count = pub.word(partySize * 2 - 1); count; --count) {
            auto id = pub.word();
            auto &other = view.allies_[id];
            if (allies.contains(id))
                other = allies.at(id);
            pub.pose(other);
            if (format == namedSquadProtocol)
                other.callsign = pub.name();
        }
    }
    std::vector<Defender> units;
    for (auto count = pub.word(maxUnits); count; --count) {
        birch::EntityHandle id{pub.word(), pub.word()};
        auto flags = pub.word();
        Reader::require((flags & 3) < 3);
        auto type = static_cast<Unit>(flags & 3);
        auto old = std::ranges::find(view.defenders_, id, &Defender::id);
        auto d = old == view.defenders_.end() ? defender_template(type) : *old;
        d.id = id;
        d.shield = flags & 4;
        d.tactic = static_cast<Tactic>((flags >> 3) & 3);
        const float capacity = type == Unit::rifleman ? 0.F : TitanShield::capacity(d.maxHealth);
        d.muzzleFlash = (flags >> 5) & 7;
        Reader::require(d.muzzleFlash <= 5);
        d.shields.charge = float(flags >> 8) / 64.F;
        auto pos = pub.vec();
        if (old != view.defenders_.end()) {
            d.velocity = (pos - d.feet) / stepSeconds;
            d.stride += length(pos - d.feet);
        }
        d.feet = pos;
        d.yaw = pub.scalar(1.e8F);
        d.health = pub.scalar(d.maxHealth);
        Reader::require(d.shields.charge <= capacity && d.shields.charge <= d.health + .01F &&
                        d.health - d.shields.charge <= d.maxHealth - capacity + .01F);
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
    view.relay_.remaining = pub.word(AirRelay::cycle);
    struct PreviousFlight {
        birch::EntityHandle id;
        Vec3 velocity;
        float bank;
    };
    std::array<PreviousFlight, Drone::capacity> previousFlights{};
    for (const auto &d : view.drones_)
        previousFlights[d.slot] = {d.id, d.velocity, d.bank};
    view.drones_.clear();
    std::bitset<Drone::capacity> seen;
    const auto maxDrones = view.drone_roster().count();
    const auto liveDrones = pub.word(maxDrones);
    const unsigned recordSize = view.team_match() ? matchDroneBytes : droneBytes;
    const auto available =
        (publicBudget - snapshot.publicPayload.size() + pub.bytes.size()) / recordSize;
    const auto publicDrones = std::min<size_t>(liveDrones, available);
    Reader::require(pub.bytes.size() == publicDrones * recordSize);
    auto overflow = static_cast<unsigned>(liveDrones - publicDrones) * recordSize;
    Reader::require(overflow <= maxDroneOverflow);
    for (unsigned i = 0; i < liveDrones; ++i) {
        Drone d{};
        auto &in = i < publicDrones ? pub : own;
        if (view.team_match())
            read_match_drone(in, d);
        else {
            const auto code = in.byte(255);
            d.assign(code & 127, Drone::neutral);
            d.diving = (code & 128) != 0;
            d.id = {in.word(), in.word()};
            d.position = in.compact();
            d.velocity = in.compact();
            d.health = in.scalar(d.max_health());
        }
        Reader::require(!d.diving || d.harpoon() || (view.team_match() && d.hornet()));
        Reader::require(d.slot < maxDrones && !seen.test(d.slot));
        seen.set(d.slot);
        Reader::require(d.id.generation && d.health > 0.F && d.health <= d.max_health());
        const auto &old = previousFlights[d.slot];
        if (old.id == d.id) {
            d.bank = old.bank;
            d.update_bank(old.velocity, view.tick_ - previousTick);
        }
        view.drones_.push_back(d);
    }
    view.transports_ = {};
    if (view.team_match())
        for (int i = 0; i < 4; ++i) {
            auto &t = view.transports_[i];
            t.team = i / 2;
            t.carrier = i % 2 != 0;
            auto phase = own.byte();
            Reader::require(phase <= Transport::wreck);
            t.phase = Transport::Phase(phase);
            if (t.phase == Transport::idle)
                continue;
            t.position = own.point();
            t.hull = own.hp(3000);
            t.shield = own.hp(500);
            t.age = own.half(1200);
            t.stall = own.half(300);
            t.doors = own.byte();
            t.count = own.byte();
            t.released = own.byte();
            Reader::require(t.doors <= 45 && t.count <= (t.carrier ? 8 : 10) &&
                            t.released <= t.count);
            if (!t.carrier)
                for (int j = 0; j < 2; ++j) {
                    auto &r = t.riders[j];
                    r.actor = own.byte();
                    Reader::require(!r.actor || (r.actor > DominationMatch::parkedLast &&
                                                 r.actor <= DominationMatch::lastActor));
                    t.feet[j] = t.rope(j) - Vec3{0, own.hp(1024), 0};
                    r.height = t.position.y - own.hp(1024);
                }
        }
    int localJam = 0;
    bool localBurn = false;
    if (view.team_match()) {
        const int local = view.match_.local;
        view.abilities_ = {};
        auto &ability = view.abilities_[local];
        const int wait = int(own.half(1800));
        ability.readyAt = view.tick_ + wait;
        ability.recharge = int(own.half(1800));
        Reader::require(wait <= ability.recharge);
        localJam = int(own.half(300));
        const auto active = own.word(), jammed = own.word();
        for (int n = 1; n <= view.pilot_capacity(); ++n) {
            if (active & (1u << (n - 1)))
                view.abilities_[n].activeUntil = view.tick_ + 1;
            if (view.allies_.contains(n))
                view.allies_.at(n).jamUntil = (jammed & (1u << (n - 1))) ? view.tick_ + 1 : 0;
        }
        for (int start = 1; start <= Match::lastActor; start += 32) {
            const auto burning = own.word();
            for (int n = start; n < start + 32; ++n) {
                const bool lit = burning & (1u << (n - start));
                if (n == local)
                    localBurn = lit;
                else if (view.allies_.contains(n))
                    view.allies_.at(n).burnUntil = lit ? view.tick_ + 1 : 0;
            }
        }
        view.revealedUntil_.fill(0);
        for (int n = Match::team(local) ? 1 : 2; n <= Game::lastDouble; n += 2)
            view.revealedUntil_[n] = view.tick_ + int(own.byte(240));
    }
    view.convoys_ = {};
    if (view.team_match())
        for (int team : {0, 1})
            read_convoy(own, view.convoys_[team], team);
    overflow = static_cast<unsigned>(snapshot.privatePayload.size() - own.bytes.size());
    view.effects_.clear();
    const auto fields = own.word(FieldEffect::capacity);
    const auto limits = snapshot_limits(fields, overflow, view.team_match());
    for (unsigned i = 0; i < fields; ++i) {
        FieldEffect field{};
        const auto bits = view.team_match() ? own.half() : own.word();
        const auto kind = bits & (view.team_match() ? 7u : 255u);
        field.durability = float(view.team_match() ? own.byte(100) : bits >> 22);
        Reader::require(field.durability <= 100);
        const auto age = view.team_match() ? bits >> 3 : (bits >> 8) & 16383;
        Reader::require(kind <= unsigned(FieldKind::smoke) && age <= 128 * 60 &&
                        age <= unsigned(view.tick_));
        field.kind = static_cast<FieldKind>(kind);
        field.start = view.tick_ - int(age);
        field.point = own.point();
        field.seed = own.word();
        view.effects_.push_back(field);
    }
    view.projectiles_.clear();
    for (auto count = own.word(limits.shots); count; --count) {
        Projectile s{};
        const auto kind = own.word((static_cast<unsigned>(ShotKind::count) << 2) - 1);
        s.kind = static_cast<ProjectileKind>(kind & 3);
        s.effect = static_cast<ShotKind>(kind >> 2);
        s.position = own.point();
        s.velocity = own.compact();
        s.size = own.scalar(16);
        unsigned fuse{};
        s.color = own.color(&fuse);
        Reader::require(s.effect == ShotKind::sticky ? fuse > 0 && fuse <= unsigned(stickyFuseTicks)
                                                    : fuse == 0);
        s.life = int(fuse);
        view.projectiles_.push_back(s);
    }
    auto ack = own.word(sequence_);
    controlled_ = {own.word(), own.word()};
    Reader::require(controlled_.generation != 0);
    while (!pending_.empty() && pending_.front().sequence <= ack)
        pending_.pop_front();
    auto &p = view.player_;
    own.pose(p);
    own.instruments(p);
    if (view.team_match()) {
        p.actor = view.match_.local;
        p.critical = critical;
        p.jamUntil = view.tick_ + localJam;
        p.burnUntil = localBurn ? view.tick_ + 1 : 0;
        p.callsign = view.match_.roster[p.actor].name;
    }
    if (!view.assault_)
        view.phase_ = p.armor <= 0 ? Phase::defeat : Phase::active;
    const auto cameraAndWindow =
        own.word(view.team_match() ? DominationMatch::equipWindow * 2 + 1 : 1);
    p.firstPerson = (cameraAndWindow & 1) || !is_aircraft(p.chassis);
    view.match_.localEquipTicks = int(cameraAndWindow >> 1);
    if (view.team_match()) {
        auto &spawn = view.match_.roster[view.match_.local].spawn;
        const unsigned state = own.word((Match::descentTicks << 5) | 31);
        spawn = {};
        spawn.kind = Match::Spawn::Kind(state & 3);
        spawn.location = int((state >> 2) & 7) - 1;
        spawn.descent = int(state >> 5);
        Reader::require(spawn.kind <= Match::Spawn::Kind::joining &&
                        spawn.location <= Match::home && (spawn.pending() || !state) &&
                        (!spawn.descent || spawn.location >= 0));
        if (spawn.descent)
            spawn.feet = own.point();
    }
    p.ammo = own.word(INT_MAX);
    p.reloadTicks = own.word(500);
    p.equipTicks = own.word(100);
    p.selected = own.word(p.chassis == Chassis::pilot     ? pilotSlots - 1
                          : p.chassis == Chassis::goliath ? 2
                          : p.chassis == Chassis::lynx    ? 1
                                                          : 0);
    Reader::require(p.ammo <= p.magazine());
    // Only the active magazine is sent. Keep its last count for the stow animation.
    if (p.chassis == Chassis::pilot)
        p.clips[p.selected] = p.ammo;
    p.previousWeapon = own.word(pilotSlots - 1);
    p.damageFlash = own.word(30);
    p.breakFlash = own.word(Burst::breakTicks);
    p.shields.delay = own.word(12 * 60);
    for (auto &hit : p.incoming) {
        hit.tick = own.word(view.tick_);
        hit.direction = own.vec();
        Reader::require(hit.tick ? hit.visible(view.tick_) &&
                                       std::abs(lengthSquared(hit.direction) - 1.F) < .001F
                                 : hit.direction == Vec3{});
    }
    Reader::require(std::ranges::is_sorted(p.incoming, std::greater<>{}, &DamageBearing::tick));
    for (size_t i = 0; i < p.hits.ticks.size(); ++i) {
        p.hits.ticks[i] = static_cast<int>(own.word(view.tick_));
        p.hits.kinds[i] = static_cast<HitKind>(own.word(static_cast<unsigned>(HitKind::headshot)));
    }
    Reader::require(std::ranges::is_sorted(p.hits.ticks, std::greater<>{}));
    p.hook.cooldown = own.word(Hook::capacity);
    p.hook.latchTick = own.word(view.tick_);
    p.traversal.slidePose = own.scalar(1);
    Reader::require(p.traversal.slidePose >= 0.F);
    p.lurch.stamina = own.word(frame(p.chassis).lurchCharges * Lurch::charge);
    p.points = own.word(0x7fffffff);
    if (view.team_match()) {
        own.awards(p, view.tick_);
    } else {
        // Legacy co-op only carries the three individual point values and ticks.
        std::array<Award, squadAwards> events{};
        for (auto &a : events) {
            a.points = own.word(5 * (partySize - 1));
            a.tick = own.word(view.tick_);
        }
        p.awards = {};
        for (auto it = events.rbegin(); it != events.rend(); ++it)
            if (it->points)
                record_award(p.awards, *it);
    }
    const auto timers = own.word((fragFuseTicks << 8) | 30);
    p.jumpPrep = timers & 255;
    Reader::require(p.jumpPrep <= 30);
    p.fragFuse = timers >> 8;
    p.aimKick = own.scalar(1);
    p.aimDrift = own.scalar(1);
    // Replay against this snapshot's recoil, never the previous frame's prediction.
    if (p.armor > 0 && !p.targeting)
        for (const auto &delta : pending_)
            if (delta.controlled == controlled_)
                delta.apply(p);
    p.traversal.stance = own.scalar(1);
    p.traversal.lean = own.scalar(1);
    p.traversal.wallSide = static_cast<int>(own.word(2)) - 1;
    for (auto &cd : p.cooldown)
        cd = own.word(timerLimit);
    auto bits = own.word(1023);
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
    s.shieldBreak = bits & 512;
    s.hostilePort = own.vec();
    // Remote players and grunts replicate muzzle flashes, not the owner's
    // trigger cue. Pick the closest new shot and ignore a fading flash.
    const int elapsed = view.tick() - previousTick;
    if (!s.incoming && elapsed > 0 && elapsed <= 12) {
        float nearest = 105.F * 105.F;
        for (const auto &[id, other] : view.allies_) {
            if (!other.muzzleFlash || other.armor <= 0)
                continue;
            const auto old = allies.find(id);
            if (old == allies.end() || other.muzzleFlash <= old->second.muzzleFlash - elapsed)
                continue;
            const float distance = lengthSquared(other.feet - p.feet);
            if (distance < nearest) {
                nearest = distance;
                s.incoming = true;
                s.hostilePort = other.feet;
            }
        }
    }
    view.animate_player();
    view.tracers_.clear();
    for (auto count = own.word(limits.tracers); count; --count) {
        auto from = own.vec(), to = own.vec();
        unsigned tag{};
        Tracer t(from, to, own.color(&tag), 0);
        t.localLaunch = (tag & 128U) != 0;
        const auto life = (tag >> 4) & 7U;
        t.trail = static_cast<Trail>(tag & 15U);
        Reader::require(t.trail <= Trail::targeting && life < Tracer::beamTicks &&
                        (t.trail == Trail::beam || life == 0));
        if (t.laser())
            t.life = life + 1;
        t.width = own.scalar(2);
        t.span = own.scalar(64);
        view.tracers_.push_back(t);
    }
    view.bursts_.clear();
    for (auto count = own.word(limits.bursts); count; --count) {
        unsigned tag{};
        Burst b{own.vec(), own.color(&tag), 0, 0, 0};
        Reader::require(tag <= static_cast<unsigned>(Contact::flakBurst));
        b.contact = static_cast<Contact>(tag);
        b.radius = own.scalar(b.contact == Contact::jamWave ? ViperKit::jammer : 200.F);
        int wireDuration = Burst::lifetime(b.contact);
        if (view.assault_state() && tank_blast(b)) {
            b.scale = assault::Tank::blastScale;
        } else if (view.assault_state() && b.contact == Contact::standard && b.radius == 90.F) {
            // Earlier Olympus hosts sent the original 90 m tank's full 58 ticks.
            b.scale = 7.F;
            wireDuration = Burst::scaled_lifetime(b.contact, b.scale);
        }
        b.duration = Burst::scaled_lifetime(b.contact, b.scale);
        b.life = effect_ticks(int(own.word(wireDuration)), wireDuration, b.duration);
        view.bursts_.push_back(b);
    }
    view.deaths_.clear();
    for (auto count = own.word(TitanDeath::capacity); count; --count) {
        TitanDeath d{};
        d.feet = own.vec();
        d.yaw = own.scalar(1.e8F);
        const auto flags = own.word(63);
        Reader::require((flags & 15) < deploymentCount &&
                        (flags & 15) != static_cast<unsigned>(Chassis::pilot));
        d.chassis = static_cast<Chassis>(flags & 15);
        d.hostile = flags & 16;
        d.explosion = flags & 32;
        d.seed = own.word();
        d.age = own.word(d.duration() - 1);
        view.deaths_.push_back(d);
    }
    Reader::require(pub.bytes.empty() && own.bytes.empty());
}
#include "assault_network_checks.inc"
#include "domination_checks.inc"
#include "fissure_checks.inc"
#include "heavenfall_checks.inc"
#include "snapshot_checks.inc"
#include "transport_checks.inc"
#include "uplink_checks.inc"
} // namespace bittitan
#endif
