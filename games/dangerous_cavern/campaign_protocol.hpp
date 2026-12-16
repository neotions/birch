#pragma once

#include "../shared/dangerous/encounter_visual_pose.hpp"
#include "brook_supplies.hpp"
#include "campaign_name.hpp"
#include "class_equipment_specs.hpp"
#include "disciplines.hpp"
#include "knockwater_state.hpp"
#include "birch/lighting.hpp"
#include "birch/math.hpp"
#include "birch/net_wire.hpp"
#include "birch/physics.hpp"
#include "birch/sound_events.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace dangerous_cavern::campaign {

enum class Area : std::uint8_t { brook = 1, cave, dimension };

inline constexpr std::uint16_t actionCommand = 201;
inline constexpr std::size_t maxParty = 2;
inline constexpr std::size_t maxAccountParty = 5;
using birch_demo::EnemyModel;
using birch_demo::EnemyPose;

struct Aim {
    float yaw{};
    float pitch{};

    [[nodiscard]] birch::Vec3 forward() const noexcept {
        const auto horizontal = std::cos(pitch);
        return {std::sin(yaw) * horizontal, -std::sin(pitch), std::cos(yaw) * horizontal};
    }

    [[nodiscard]] birch::Vec3 motion(float forward, float right) const noexcept {
        const auto s = std::sin(yaw);
        const auto c = std::cos(yaw);
        return {s * forward + c * right, 0.F, c * forward - s * right};
    }
};

struct Motion {
    Aim aim{};
    float forward{};
    float right{};
    float vertical{};
    bool sprint{};
    bool sweepHeld{};
};

// One fixed-tick movement sample. The host applies each in order as one motor
// step; the client quantizes axes before predicting with the same frame, so
// both step the motor with identical input.
struct InputFrame {
    std::uint32_t sequence{};
    Aim aim{};
    std::int8_t forward{}, right{}, vertical{};
    bool sprint{}, jump{}, slide{};
    std::uint32_t life{1};
    bool sweepHeld{};

    [[nodiscard]] static std::int8_t quantize(float axis) noexcept {
        return std::isfinite(axis) ? static_cast<std::int8_t>(std::lround(std::clamp(axis, -1.F, 1.F) * 127.F)) : 0;
    }
    [[nodiscard]] static InputFrame from(std::uint32_t sequence, const Motion &motion, bool jump, bool slide) noexcept {
        return {sequence, motion.aim, quantize(motion.forward), quantize(motion.right), quantize(motion.vertical),
                motion.sprint, jump, slide, 1U, motion.sweepHeld};
    }
    [[nodiscard]] Motion motion() const noexcept {
        return {aim, forward / 127.F, right / 127.F, vertical / 127.F, sprint, sweepHeld};
    }
};

// The single conversion both host and client use to step the motor.
[[nodiscard]] inline birch::MotorInput motor_input(const InputFrame &frame) noexcept {
    const auto motion = frame.motion();
    return {motion.aim.motion(motion.forward, motion.right), frame.jump, motion.sprint, motion.vertical,
            motion.aim.forward().y * motion.forward, frame.slide};
}

enum class Action : std::uint8_t {
    interact, attack, release, secondary, select_slot, ability, jump, slide, cancel, choose_discipline, toggle_shield, respawn, assign, drink, buy, eat, discard, share, accept, skip_scene, arrived, choose_ingredient, equipment, travel_orb, reply, loot
};

struct Intent {
    Action action{};
    Aim aim{};
    std::uint8_t slot{};
    // Binds a supply, dialogue or loot decision to the actor's current offer.
    std::uint32_t life{1}, generation{1}, attempt{}, offerSerial{};
};

struct PlayerView {
    std::uint64_t actor{};
    birch::Vec3 feet{};
    Aim aim{};
    std::string name{};
    bool connected{};
    std::uint8_t discipline{};
    std::string heldItem;
    bool dead{}, mounted{};
    bool discordVerified{};
    bool lit{};
    Work activity{};
    birch::Vec3 bobber{};
    std::uint8_t gather{};
};

struct EnemyView {
    std::uint64_t id{};
    birch::Vec3 feet{};
    birch::Vec3 aimPoint{};
    float health{};
    std::string name;
    float maximumHealth{};
    bool windingUp{};
    EnemyPose pose;
};

struct PickupView {
    std::uint64_t id{};
    std::string item;
    birch::Vec3 position{};
};

struct ProjectileView {
    std::uint64_t id{};
    birch::Vec3 position{}, velocity{};
    birch::Color color{};
    std::uint32_t visualTag{};
    std::optional<birch::PointLight> light;
    birch::Vec3 acceleration{}; // Lets clients evaluate the host's exact ballistic path between snapshots.
    std::uint64_t owner{};      // Launching player's actor ID; zero for anyone else.
};

// One wand or shell contact, for every player in the area. Age is in ticks at the
// snapshot; the client replays it through the same WandImpacts the solo game draws.
struct ImpactView {
    std::uint32_t age{};
    birch::Vec3 point{}, incoming{};
    birch::Color tint{};
    bool shell{};
};

// A projectile can already have hit a wall by the next snapshot. Keep
// releases independent of projectile presence, selected slot and animation.
struct WandReleaseView {
    std::uint64_t serial{}, caster{};
    birch::Vec3 origin{};
    birch::SoundCue cue{};
    std::uint8_t age{};
};

struct PublicView {
    Area area{Area::brook};
    std::uint64_t tick{};
    std::vector<PlayerView> players;
    std::vector<EnemyView> enemies;
    knockwater::ExpeditionView expedition;
    float solarHour{8.F};
    std::vector<PickupView> pickups;
    std::vector<ProjectileView> projectiles;
    std::vector<ImpactView> impacts;
    std::vector<WandReleaseView> wandReleases;
    std::vector<EquipmentEffectView> equipmentEffects;
    std::uint32_t dimensionSeed{};
    bool accountSession{}; // Keep the same format even when no players have spawned yet.
};

// Fixed-clock facts for the owner's selected item. Ages and elapsed ticks
// are measured at the snapshot tick so the client never mixes host clocks.
struct HeldActionView {
    struct Use {
        std::uint8_t kind{};
        std::uint32_t age{};
        bool heavy{}, matchesHeld{};
    };
    std::uint8_t kind{}; // birch_demo::DangerousItem of the selected slot, or noHeldKind.
    bool owned{}, inHand{}, lit{}, castOnHeld{};
    std::optional<Use> lastUse;
};

// The owner's authoritative movement after the host's last applied input.
// Mirrors birch::ActorMotion without making the wire depend on WorldPlay.
struct MotionView {
    birch::Vec3 feet{}, velocity{};
    float slideRemaining{}, coyoteRemaining{}, bufferRemaining{};
    bool lowered{}, slideArmed{}, grounded{};
    std::uint8_t water{}; // birch::WaterMovement
};

struct OwnerView {
    std::uint64_t actor{};
    birch::Vec3 eye{};
    float health{};
    float experience{};
    std::uint32_t inputAck{}; // Sequence of the last InputFrame the host applied.
    std::vector<std::string> items;
    brook::Stock stock{};
    std::uint8_t discipline{}, selectedSlot{};
    float maximumHealth{};
    std::string heldItem;
    bool shieldEquipped{}, shieldRaised{}, mounted{}, dead{}, travelPending{}, credits{};
    std::optional<birch::SpotLight> heldSpot;
    std::string focusName, focusDetail, castLabel;
    birch::PickupAvailability focusPickup{};
    bool focusInteractable{}, castAwaitingRelease{};
    std::uint32_t castElapsed{}, castDuration{}; // Ticks at the snapshot; zero duration means no cast.
    HeldActionView held{};
    std::uint32_t resourceCurrent{}, resourceMaximum{};
    std::uint64_t lastHitTick{}, lastHurtTick{};
    birch::Vec3 lastHitPoint{};
    std::optional<birch::Vec3> lastHurtOrigin;
    float lastHitDamage{}, lastHurtDamage{};
    bool hitCritical{};
    std::optional<MotionView> motion; // Absent while the actor has no motor.
    knockwater::Personal personal;
    Provisions bag{};
    std::uint64_t serverSeconds{};
    std::uint32_t life{1}, breathTicks{birch::kWorldBreathTicks};
    bool breathSubmerged{};
    AbilityView ability{};            // Class ability state; discipline matches the field above.
    std::uint16_t equipmentCooldown{};
    std::uint32_t damageBoostTicks{};
    float swordDamageScale{1.F};
    std::optional<std::uint8_t> heldServings;
};

namespace wire {
// Each payload has its own marker so older clients cannot attach a partial
// or differently interpreted baseline to a current control grant.
// Brook 16 changes collision on the new trails. Keep clients with
// older terrain from predicting movement against this snapshot.
inline constexpr std::uint32_t publicViewV20 = 0x43441401;
inline constexpr std::uint32_t publicViewV21 = 0x43441501;
inline constexpr std::uint32_t ownerViewV14 = 0x43440E01;
inline constexpr std::uint32_t inputsV4 = 0x43440404;
// Fits the transport's 256-byte input payload: 13 header + 16 x 12 bytes.
inline constexpr std::size_t maxInputBatch = 16;
inline constexpr std::uint32_t intentV8 = 0x43440802;
inline constexpr std::size_t maxEnemies = 16, maxImpacts = 4;
inline constexpr std::size_t maxWandReleases = maxParty * 2;
inline constexpr std::size_t maxAccountWandReleases = maxAccountParty * 2;
inline constexpr std::uint8_t maxWandAgeTicks = 24;
// Reserve the full cave roster, all players, release cues and lit
// projectiles before optional pickups and impacts on either format.
inline constexpr std::size_t maxHunters = 24;
inline constexpr std::uint32_t maxImpactAgeTicks = 40, maxAbilityTicks = 120U * 120U;
inline constexpr std::size_t maxItems = 32;
inline constexpr std::size_t maxPickups = 15, maxProjectiles = 16;
inline constexpr std::size_t payloadBytes = 4096;
static_assert(15 + maxAccountParty * (36 + maxPlayerNameLength + 48) + 5 + 42 +
              maxHunters * 56 + 1 + maxAccountWandReleases * 30 + 1 + maxEquipmentEffects * 17 +
              3 + maxProjectiles * 105 <= payloadBytes);
// Matches birch_demo::dangerousItemSpecs; the host checks it at compile time.
inline constexpr std::uint8_t heldKindCount = 6, noHeldKind = 255;
// Older uses no longer change any pose; the host omits them.
inline constexpr std::uint32_t maxUseAgeTicks = 4U * 120U;
inline constexpr std::uint32_t maxCastTicks = 60U * 120U;

struct Writer {
    std::vector<std::byte> bytes;
    void u8(std::uint8_t value) { bytes.push_back(static_cast<std::byte>(value)); }
    void u32(std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i) u8(static_cast<std::uint8_t>(value >> (i * 8)));
    }
    void u64(std::uint64_t value) {
        for (unsigned i = 0; i < 8; ++i) u8(static_cast<std::uint8_t>(value >> (i * 8)));
    }
    void f32(float value) { u32(std::bit_cast<std::uint32_t>(value)); }
    void vec(birch::Vec3 value) { f32(value.x); f32(value.y); f32(value.z); }
    void color(birch::Color value) { f32(value.r); f32(value.g); f32(value.b); f32(value.a); }
    void aim(Aim value) { f32(value.yaw); f32(value.pitch); }
    void string(std::string_view value, std::size_t limit = birch::net::kMaxWireStringBytes) {
        value = value.substr(0, limit);
        u8(static_cast<std::uint8_t>(value.size()));
        for (unsigned char byte : value) u8(byte);
    }
};

class Reader {
  public:
    explicit Reader(std::span<const std::byte> bytes) : tail_(bytes) {}

    std::uint8_t u8() { return static_cast<std::uint8_t>(read(1)); }
    std::uint32_t u32() { return static_cast<std::uint32_t>(read(4)); }
    std::uint64_t u64() { return read(8); }
    float f32() {
        const auto value = std::bit_cast<float>(u32());
        valid_ = valid_ && std::isfinite(value);
        return value;
    }
    bool flag() {
        const auto value = u8();
        valid_ = valid_ && value <= 1;
        return value == 1;
    }
    birch::Vec3 vec() { return {f32(), f32(), f32()}; }
    birch::Color color() { return {f32(), f32(), f32(), f32()}; }
    Aim aim() {
        const Aim value{f32(), f32()};
        valid_ = valid_ && std::abs(value.yaw) <= std::numbers::pi_v<float> &&
                 std::abs(value.pitch) <= std::numbers::pi_v<float> * .5F;
        return value;
    }
    std::string string() {
        const auto n = u8();
        if (n > birch::net::kMaxWireStringBytes || n > tail_.size()) {
            valid_ = false;
            return {};
        }
        std::string value;
        value.reserve(n);
        for (unsigned i = 0; i < n; ++i) value.push_back(static_cast<char>(u8()));
        return value;
    }
    [[nodiscard]] bool done() const noexcept { return valid_ && tail_.empty(); }

  private:
    std::uint64_t read(unsigned n) {
        if (tail_.size() < n) {
            valid_ = false;
            return 0;
        }
        std::uint64_t value{};
        for (unsigned i = 0; i < n; ++i)
            value |= std::to_integer<std::uint64_t>(tail_[i]) << (i * 8);
        tail_ = tail_.subspan(n);
        return value;
    }

    std::span<const std::byte> tail_;
    bool valid_{true};
};

inline void pose(Writer &out, const EnemyPose &value) {
    out.u8(static_cast<std::uint8_t>(value.model));
    if (value.model == EnemyModel::none) return;
    out.vec(value.origin);
    out.vec(value.committed);
    out.f32(value.yaw);
    out.f32(value.seconds);
    out.f32(value.phase);
    out.f32(value.walkPhase);
    out.f32(value.walkWeight);
    out.f32(value.charge);
    out.f32(value.load);
    out.f32(value.strike);
    out.f32(value.recovery);
    out.f32(value.aura);
    out.u8(static_cast<std::uint8_t>((value.superior ? 1 : 0) | (value.frozen ? 2 : 0) |
        (value.windingUp ? 4 : 0) | (value.attacking ? 8 : 0) | (value.swarm ? 16 : 0)));
}

inline std::optional<EnemyPose> pose(Reader &in) {
    EnemyPose value;
    value.model = static_cast<EnemyModel>(in.u8());
    if (value.model > EnemyModel::woodTroll) return {};
    if (value.model == EnemyModel::none) return value;
    value.origin = in.vec();
    value.committed = in.vec();
    value.yaw = in.f32();
    value.seconds = in.f32();
    value.phase = in.f32();
    value.walkPhase = in.f32();
    value.walkWeight = in.f32();
    value.charge = in.f32();
    value.load = in.f32();
    value.strike = in.f32();
    value.recovery = in.f32();
    value.aura = in.f32();
    const auto flags = in.u8();
    if (flags > 31) return {};
    value.superior = (flags & 1) != 0;
    value.frozen = (flags & 2) != 0;
    value.windingUp = (flags & 4) != 0;
    value.attacking = (flags & 8) != 0;
    value.swarm = (flags & 16) != 0;
    return value;
}
} // namespace wire

// Frames must be consecutive; the batch carries only the first sequence.
inline std::vector<std::byte> encode_inputs(std::span<const InputFrame> frames) {
    wire::Writer out;
    out.u32(wire::inputsV4);
    out.u32(frames.empty() ? 0U : frames.front().sequence);
    out.u32(frames.empty() ? 0U : frames.front().life);
    out.u8(static_cast<std::uint8_t>(std::min(frames.size(), wire::maxInputBatch)));
    for (const auto &frame : frames.first(std::min(frames.size(), wire::maxInputBatch))) {
        if (frame.life != frames.front().life) return {};
        out.aim(frame.aim);
        out.u8(static_cast<std::uint8_t>(frame.forward));
        out.u8(static_cast<std::uint8_t>(frame.right));
        out.u8(static_cast<std::uint8_t>(frame.vertical));
        out.u8(static_cast<std::uint8_t>((frame.sprint ? 1 : 0) | (frame.jump ? 2 : 0) |
                                         (frame.slide ? 4 : 0) | (frame.sweepHeld ? 8 : 0)));
    }
    return std::move(out.bytes);
}

inline std::optional<std::vector<InputFrame>> decode_inputs(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::inputsV4) return {};
    const auto first = in.u32();
    const auto life = in.u32();
    const auto count = in.u8();
    if (first == 0 || life == 0 || count == 0 || count > wire::maxInputBatch ||
        first > std::numeric_limits<std::uint32_t>::max() - (count - 1U))
        return {};
    std::vector<InputFrame> frames;
    frames.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        InputFrame frame{first + i, in.aim()};
        frame.life = life;
        const auto axis = [&](std::int8_t &value) {
            value = static_cast<std::int8_t>(in.u8());
            return value != std::numeric_limits<std::int8_t>::min();
        };
        if (!axis(frame.forward) || !axis(frame.right) || !axis(frame.vertical)) return {};
        const auto flags = in.u8();
        if (flags > 15) return {};
        frame.sprint = (flags & 1) != 0;
        frame.jump = (flags & 2) != 0;
        frame.slide = (flags & 4) != 0;
        frame.sweepHeld = (flags & 8) != 0;
        frames.push_back(frame);
    }
    if (!in.done()) return {};
    return frames;
}

inline std::vector<std::byte> encode(const Intent &intent) {
    wire::Writer out;
    out.u32(wire::intentV8);
    out.u8(static_cast<std::uint8_t>(intent.action));
    out.aim(intent.aim);
    out.u8(intent.slot);
    out.u32(intent.life);
    out.u32(intent.generation);
    out.u32(intent.attempt);
    out.u32(intent.offerSerial);
    return std::move(out.bytes);
}

inline std::optional<Intent> decode_intent(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::intentV8) return {};
    const auto action = in.u8();
    const Intent value{static_cast<Action>(action), in.aim(), in.u8(), in.u32(), in.u32(), in.u32(), in.u32()};
    const bool offered = value.action == Action::accept || value.action == Action::reply || value.action == Action::loot;
    if (offered != (value.offerSerial != 0)) return {};
    if (!in.done() || !value.life || !value.generation || action > static_cast<std::uint8_t>(Action::loot)) return {};
    if (value.action == Action::loot) {
        if (value.slot > static_cast<unsigned>(LootItem::manifest) && value.slot != 255) return {};
    } else if (value.action == Action::reply) {
        if (value.slot > static_cast<std::uint8_t>(Reply::leave)) return {};
    } else if (value.action == Action::assign) {
        if (value.slot >= 100) return {};
    } else if (value.action == Action::discard) {
        if (value.slot >= discardCount) return {};
    } else if (value.action == Action::share || value.action==Action::accept) {
        if(value.slot>=brook::supplyCount) return {};
    } else if (value.action == Action::choose_ingredient) {
        if (value.slot >= brook::fishCount) return {};
    } else if (value.action == Action::travel_orb || value.action == Action::eat || value.action == Action::buy || value.action == Action::drink) {
        if (value.slot>1) return {};
    } else if (value.action == Action::select_slot) {
        if (value.slot >= 10) return {};
    } else if (value.action == Action::choose_discipline) {
        if (value.slot < 1 || value.slot > 3) return {};
    } else if (value.slot != 0) {
        return {};
    }
    return value;
}

inline std::vector<std::byte> encode(const PublicView &view) {
    wire::Writer out;
    // Account lobbies use v13 before the first verified actor chooses a class.
    const bool accounts = view.accountSession || std::ranges::any_of(view.players, &PlayerView::discordVerified);
    out.u32(accounts ? wire::publicViewV21 : wire::publicViewV20);
    out.u8(static_cast<std::uint8_t>(view.area));
    out.u64(view.tick);
    if (view.area == Area::dimension) out.u32(view.dimensionSeed);
    out.u8(static_cast<std::uint8_t>(view.players.size()));
    if (accounts) {
        static_assert(maxAccountParty <= 8);
        std::uint8_t verified{};
        for (std::size_t i = 0; i < view.players.size() && i < maxAccountParty; ++i)
            if (view.players[i].discordVerified) verified |= static_cast<std::uint8_t>(1U << i);
        out.u8(verified); // Indexed by this snapshot's player order. No Discord IDs on the game wire.
    }
    for (const auto &player : view.players) {
        out.u64(player.actor);
        out.vec(player.feet);
        out.aim(player.aim);
        out.string(player.name, accounts ? maxPlayerNameLength : birch::net::kMaxWireStringBytes);
        out.u8(player.connected);
        out.u8(player.discipline);
        out.string(player.heldItem, 48);
        out.u8(player.dead);
        out.u8(player.mounted);
        out.u8(player.lit);
        out.u8(player.gather);
        if(view.area==Area::brook) {
            out.u8(static_cast<std::uint8_t>(player.activity));
            if(player.activity>=Work::drift && player.activity<=Work::fight) out.vec(player.bobber);
        }
    }
    out.u8(static_cast<std::uint8_t>(view.enemies.size()));
    for (const auto &enemy : view.enemies) {
        out.u64(enemy.id);
        out.vec(enemy.feet);
        out.vec(enemy.aimPoint);
        out.f32(enemy.health);
        out.string(enemy.name, 48);
        out.f32(enemy.maximumHealth);
        out.u8(enemy.windingUp);
        wire::pose(out, enemy.pose);
    }
    out.f32(view.solarHour);
    if (view.area == Area::cave) {
        const auto &state = view.expedition;
        out.vec(state.cage);
        out.u32(state.generation);
        out.u32(state.attempt);
        out.u32(state.revision);
        out.u8(state.openings);
        out.u8(state.fishery);
        out.u8(state.snags);
        out.u8(state.rig);
        out.u8(state.phase);
        out.u32(state.reveal);
        out.u8(state.cleared);
        out.u8(state.complete);
        out.u8(state.charge);
        out.u8(state.riding);
        out.u32(state.berries);
        out.u8(static_cast<std::uint8_t>(state.enemies.size()));
        for (const auto &enemy : state.enemies) {
            out.u32(enemy.id);
            out.u32(enemy.serial);
            out.u32(enemy.phaseTick);
            out.u8(static_cast<std::uint8_t>(enemy.species));
            out.vec(enemy.feet);
            out.vec(enemy.locked);
            out.f32(enemy.yaw);
            out.f32(enemy.health);
            out.f32(enemy.maximum);
            out.f32(enemy.progress);
            out.u8(enemy.action);
            out.u8(enemy.phase);
            out.u8(enemy.frozen);
        }
    }
    const auto releases = std::min(view.wandReleases.size(),
                                   accounts ? wire::maxAccountWandReleases : wire::maxWandReleases);
    out.u8(static_cast<std::uint8_t>(releases));
    for (const auto &release : std::span{view.wandReleases}.last(releases)) {
        out.u64(release.serial);
        out.u64(release.caster);
        out.vec(release.origin);
        out.u8(static_cast<std::uint8_t>(release.cue));
        out.u8(release.age);
    }
    const auto equipment = std::min(view.equipmentEffects.size(), maxEquipmentEffects);
    out.u8(static_cast<std::uint8_t>(equipment));
    for (const auto &effect : std::span{view.equipmentEffects}.first(equipment)) {
        out.vec(effect.point);
        out.u8(static_cast<std::uint8_t>(effect.discipline));
        out.u32(effect.age);
    }
    // Reserve two more count bytes. Flying hazards take priority over loose loot.
    const auto countAt = out.bytes.size();
    out.u8(0);
    std::uint8_t sent{};
    for (const auto &projectile : view.projectiles) {
        wire::Writer sample;
        sample.u64(projectile.id);
        sample.vec(projectile.position);
        sample.vec(projectile.velocity);
        sample.color(projectile.color);
        sample.u32(projectile.visualTag);
        sample.vec(projectile.acceleration);
        sample.u64(projectile.owner);
        sample.u8(projectile.light.has_value());
        if (projectile.light) {
            sample.vec(projectile.light->position);
            sample.f32(projectile.light->radius);
            sample.vec(projectile.light->color);
        }
        if (sent >= wire::maxProjectiles || out.bytes.size() + sample.bytes.size() + 2 > wire::payloadBytes) break;
        out.bytes.insert(out.bytes.end(), sample.bytes.begin(), sample.bytes.end());
        ++sent;
    }
    out.bytes[countAt] = static_cast<std::byte>(sent);
    const auto pickupsAt = out.bytes.size();
    out.u8(0);
    std::uint8_t pickups{};
    for (const auto &pickup : view.pickups) {
        wire::Writer sample;
        sample.u64(pickup.id);
        sample.string(pickup.item, 48);
        sample.vec(pickup.position);
        if (pickups >= wire::maxPickups || out.bytes.size() + sample.bytes.size() + 1 > wire::payloadBytes) break;
        out.bytes.insert(out.bytes.end(), sample.bytes.begin(), sample.bytes.end());
        ++pickups;
    }
    out.bytes[pickupsAt] = static_cast<std::byte>(pickups);
    // Cosmetic and last: a full payload drops impacts before anything that matters.
    const auto impactsAt = out.bytes.size();
    out.u8(0);
    std::uint8_t impacts{};
    for (const auto &impact : view.impacts) {
        wire::Writer sample;
        sample.u32(impact.age);
        sample.vec(impact.point);
        sample.vec(impact.incoming);
        sample.color(impact.tint);
        sample.u8(impact.shell);
        if (impacts >= wire::maxImpacts || out.bytes.size() + sample.bytes.size() > wire::payloadBytes) break;
        out.bytes.insert(out.bytes.end(), sample.bytes.begin(), sample.bytes.end());
        ++impacts;
    }
    out.bytes[impactsAt] = static_cast<std::byte>(impacts);
    return std::move(out.bytes);
}

inline std::optional<PublicView> decode_public(std::span<const std::byte> bytes) {
    if (bytes.size() > wire::payloadBytes) return {};
    wire::Reader in(bytes);
    const auto version = in.u32();
    if (version != wire::publicViewV20 && version != wire::publicViewV21) return {};
    PublicView view;
    view.accountSession = version == wire::publicViewV21;
    view.area = static_cast<Area>(in.u8());
    view.tick = in.u64();
    if (view.area == Area::dimension) view.dimensionSeed = in.u32();
    const auto players = in.u8();
    if ((view.area != Area::brook && view.area != Area::cave && view.area != Area::dimension) ||
        players > (view.accountSession ? maxAccountParty : maxParty)) return {};
    const auto verified = view.accountSession ? in.u8() : 0U;
    if (verified >> players) return {};
    for (unsigned i = 0; i < players; ++i) {
        PlayerView player{in.u64(), in.vec(), in.aim(), in.string(), in.flag(),
                          in.u8(), in.string(), in.flag(), in.flag()};
        player.lit = in.flag();
        player.gather = in.u8();
        if (player.gather == 128 || (player.gather & 127U) > birch::kWorldTicksPerSecond) return {};
        if(view.area==Area::brook) {
            player.activity=static_cast<Work>(in.u8());
            if(player.activity>Work::pan) return {};
            if(player.activity>=Work::drift && player.activity<=Work::fight) player.bobber=in.vec();
        }
        player.discordVerified = (verified & (1U << i)) != 0;
        if (view.accountSession && player.name.size() > maxPlayerNameLength) return {};
        if (player.actor == 0 || player.discipline < 1 || player.discipline > 3) return {};
        for (const auto &previous : view.players)
            if (previous.actor == player.actor) return {};
        view.players.push_back(std::move(player));
    }
    const auto enemies = in.u8();
    if (enemies > wire::maxEnemies || (view.area == Area::cave && enemies)) return {};
    for (unsigned i = 0; i < enemies; ++i) {
        EnemyView enemy{in.u64(), in.vec(), in.vec(), in.f32(), in.string(), in.f32(), in.flag()};
        const auto pose = wire::pose(in);
        if (!pose || enemy.id == 0 ||
            enemy.health < 0.F || enemy.maximumHealth < enemy.health)
            return {};
        enemy.pose = *pose;
        view.enemies.push_back(std::move(enemy));
    }
    view.solarHour = in.f32();
    if (view.area == Area::cave) {
        auto &state = view.expedition;
        state.cage = in.vec();
        state.generation = in.u32();
        state.attempt = in.u32();
        state.revision = in.u32();
        state.openings = in.u8();
        state.fishery = in.u8();
        state.snags = in.u8();
        state.rig = in.u8();
        state.phase = in.u8();
        const auto reveal=in.u32();
        if(reveal>960 || (reveal && state.phase!=1))return {};
        state.reveal=static_cast<std::uint16_t>(reveal);
        state.cleared = in.flag();
        state.complete = in.flag();
        state.charge = in.flag();
        state.riding = in.flag();
        const auto berries = in.u32();
        if (!state.generation || state.openings > 31 || state.fishery > 7 || state.snags > 3 ||
            state.rig > 7 || state.phase > 4 || berries > 65535U) return {};
        state.berries = static_cast<std::uint16_t>(berries);
        const auto hunters = in.u8();
        if (hunters > wire::maxHunters) return {};
        for (unsigned i = 0; i < hunters; ++i) {
            knockwater::Enemy enemy{in.u32(), in.u32(), in.u32(), static_cast<knockwater::Species>(in.u8()),
                in.vec(), in.vec(), in.f32(), in.f32(), in.f32(), in.f32(), in.u8(), in.u8(), in.flag()};
            if (enemy.species > knockwater::Species::echo || enemy.action > 8 || enemy.phase > 4 ||
                enemy.health < 0.F || enemy.maximum < enemy.health || enemy.progress < 0.F || enemy.progress > 1.F ||
                std::ranges::find(state.enemies, enemy.id, &knockwater::Enemy::id) != state.enemies.end()) return {};
            state.enemies.push_back(enemy);
        }
    }
    const auto releases = in.u8();
    if (releases > (view.accountSession ? wire::maxAccountWandReleases : wire::maxWandReleases)) return {};
    for (unsigned i = 0; i < releases; ++i) {
        const WandReleaseView release{in.u64(), in.u64(), in.vec(),
                                      static_cast<birch::SoundCue>(in.u8()), in.u8()};
        if (!release.serial || !release.caster || release.age > wire::maxWandAgeTicks ||
            release.age > view.tick || release.cue < birch::SoundCue::gameAction1 ||
            release.cue > birch::SoundCue::gameAction3 ||
            (!view.wandReleases.empty() && release.serial <= view.wandReleases.back().serial))
            return {};
        view.wandReleases.push_back(release);
    }
    const auto equipment = in.u8();
    if (equipment > maxEquipmentEffects) return {};
    for (unsigned i = 0; i < equipment; ++i) {
        const auto point = in.vec();
        const auto kind = in.u8();
        const auto age = in.u32();
        if (kind < 1 || kind > 3 || age > view.tick)
            return {};
        const auto discipline = static_cast<Discipline>(kind);
        if (age >= equipment_effect_duration(discipline))
            return {};
        view.equipmentEffects.push_back({point, discipline, static_cast<std::uint16_t>(age)});
    }
    const auto projectiles = in.u8();
    if (projectiles > wire::maxProjectiles) return {};
    for (unsigned i = 0; i < projectiles; ++i) {
        ProjectileView projectile{in.u64(), in.vec(), in.vec(), in.color(), in.u32(), {}};
        projectile.acceleration = in.vec();
        projectile.owner = in.u64();
        if (lengthSquared(projectile.acceleration) > 1.e6F) return {};
        if (in.flag()) {
            projectile.light = birch::PointLight{in.vec(), in.f32(), in.vec()};
            if (projectile.light->radius <= 0.F) return {};
        }
        if (!projectile.id) return {};
        view.projectiles.push_back(projectile);
    }
    const auto pickups = in.u8();
    if (pickups > wire::maxPickups) return {};
    for (unsigned i = 0; i < pickups; ++i) {
        PickupView pickup{in.u64(), in.string(), in.vec()};
        if (!pickup.id || pickup.item.empty()) return {};
        view.pickups.push_back(std::move(pickup));
    }
    const auto impacts = in.u8();
    if (impacts > wire::maxImpacts) return {};
    for (unsigned i = 0; i < impacts; ++i) {
        ImpactView impact{in.u32(), in.vec(), in.vec(), in.color(), in.flag()};
        if (impact.age > wire::maxImpactAgeTicks) return {};
        view.impacts.push_back(impact);
    }
    if (!in.done() || view.solarHour < 0.F || view.solarHour > 24.F) return {};
    return view;
}

inline std::vector<std::byte> encode(const OwnerView &view) {
    wire::Writer out;
    out.u32(wire::ownerViewV14);
    out.u32(view.life);
    out.u32(view.breathTicks);
    out.u8(view.breathSubmerged);
    out.u8(view.personal.checkpoint);
    out.u8(view.personal.potion);
    out.u8(view.personal.supperTaken);
    out.u8(view.personal.wand);
    out.u8(view.personal.eligible);
    out.u8(view.personal.ready);
    out.u8(view.personal.entered);
    out.u32(view.bag.saved.coins);
    out.u8(view.bag.saved.unlocks);
    out.u64(view.bag.saved.feastUntil);
    out.u64(view.bag.saved.layout);
    out.u64(view.bag.saved.skills.bits);
    out.u64(view.bag.saved.returnUntil);
    out.u64(view.bag.saved.matterUntil);
    out.u8(view.bag.railCue);
    out.u32(view.bag.railSerial);
    out.u8(view.bag.shoalActive);
    out.u32(view.bag.offerSerial);
    out.u8(view.bag.offerItem);
    out.string(view.bag.offerFrom,maxPlayerNameLength);
    const auto &work=view.bag.work;
    out.u8(static_cast<std::uint8_t>(work.mode));
    out.u8(work.site);out.u8(work.species);out.u8(work.held);out.u8(work.turned);out.u8(work.cool);
    out.u8(work.panFish);
    out.u8(view.bag.selectedFish);
    // Implicit item IDs follow the versioned Brook catalog order.
    for (const auto quantity : view.stock) out.u8(quantity);
    out.u32(work.age);out.u32(work.serial);out.u32(work.basket);out.u32(work.smoker);out.u32(work.lockout);
    out.f32(work.tension);out.f32(work.progress);out.f32(work.heat);
    out.vec({work.x,work.y,work.z});
    out.u32(view.bag.browseSerial);
    out.u8(view.bag.stall);
    out.u64(view.serverSeconds);
    out.u8(view.bag.claimed);
    out.u8(view.bag.emptyCaches);
    out.u8(view.bag.highWater);
    out.u8(static_cast<std::uint8_t>(view.bag.talk));
    out.u32(view.bag.talkSerial);
    out.u8(view.bag.fisheryAccepted);
    // Only the open container is visible to this owner. Private rolls and
    // the claim history for all other sites stay on the host.
    out.u32(view.bag.loot.serial);
    out.u8(view.bag.loot.source);
    out.u8(view.bag.loot.coins);
    out.u8(view.bag.loot.remaining);
    out.u64(view.bag.messageUntil);
    out.string(view.bag.message);
    out.u64(view.actor);
    out.vec(view.eye);
    out.f32(view.health);
    out.f32(view.experience);
    out.u32(view.inputAck);
    out.u8(static_cast<std::uint8_t>(view.items.size()));
    for (const auto &item : view.items) out.string(item, 48);
    out.u8(view.discipline);
    out.u8(view.selectedSlot);
    out.f32(view.maximumHealth);
    out.string(view.heldItem, 48);
    out.u8(view.shieldEquipped);
    out.u8(view.shieldRaised);
    out.u8(view.mounted);
    out.u8(view.dead);
    // Existing idle and pending bytes are unchanged. The new third value
    // is private to the jumper, and old readers reject it as an invalid flag.
    out.u8(view.credits ? 2 : view.travelPending);
    out.u8(view.heldSpot.has_value());
    if (view.heldSpot) {
        out.vec(view.heldSpot->light.position);
        out.f32(view.heldSpot->light.radius);
        out.vec(view.heldSpot->light.color);
        out.vec(view.heldSpot->direction);
        out.f32(view.heldSpot->outerCos);
        out.f32(view.heldSpot->innerCos);
    }
    out.string(view.focusName);
    out.string(view.focusDetail);
    out.string(view.castLabel);
    out.u8(static_cast<std::uint8_t>(view.focusPickup));
    out.u8(view.focusInteractable);
    out.u8(view.castAwaitingRelease);
    out.u32(view.castElapsed);
    out.u32(view.castDuration);
    out.u8(view.held.kind);
    out.u8(view.held.owned);
    out.u8(view.held.inHand);
    out.u8(view.held.lit);
    out.u8(view.held.castOnHeld);
    out.u8(view.held.lastUse.has_value());
    if (view.held.lastUse) {
        out.u8(view.held.lastUse->kind);
        out.u32(view.held.lastUse->age);
        out.u8(view.held.lastUse->heavy);
        out.u8(view.held.lastUse->matchesHeld);
    }
    out.u32(view.resourceCurrent);
    out.u32(view.resourceMaximum);
    out.u64(view.lastHitTick);
    out.u64(view.lastHurtTick);
    out.vec(view.lastHitPoint);
    out.u8(view.lastHurtOrigin.has_value());
    if (view.lastHurtOrigin) out.vec(*view.lastHurtOrigin);
    out.f32(view.lastHitDamage);
    out.f32(view.lastHurtDamage);
    out.u8(view.hitCritical);
    out.u8(view.motion.has_value());
    if (view.motion) {
        const auto &motion = *view.motion;
        out.vec(motion.feet);
        out.vec(motion.velocity);
        out.f32(motion.slideRemaining);
        out.f32(motion.coyoteRemaining);
        out.f32(motion.bufferRemaining);
        out.u8(static_cast<std::uint8_t>((motion.lowered ? 1 : 0) | (motion.slideArmed ? 2 : 0) |
                                         (motion.grounded ? 4 : 0)));
        out.u8(motion.water);
    }
    for (const auto remaining : view.ability.active) out.u32(remaining);
    out.u32(view.ability.cooldownRemaining);
    out.u8(view.ability.wardAge.has_value());
    if (view.ability.wardAge) {
        out.u32(*view.ability.wardAge);
        out.u8(view.ability.wardOnBlock);
    }
    out.u32(view.equipmentCooldown);
    out.u32(view.damageBoostTicks);
    out.f32(view.swordDamageScale);
    out.u8(view.heldServings.value_or(2)); // The two potion types each hold one dose.
    return std::move(out.bytes);
}

inline std::optional<OwnerView> decode_owner(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (bytes.size() > wire::payloadBytes || in.u32() != wire::ownerViewV14) return {};
    OwnerView view;
    view.life = in.u32();
    view.breathTicks = in.u32();
    view.breathSubmerged = in.flag();
    view.personal = {in.u8(), in.flag(), in.flag(), in.flag(), in.flag(), in.flag(), in.flag()};
    if (!view.life || view.personal.checkpoint >= 6 || view.breathTicks > birch::kWorldBreathTicks) return {};
    view.bag.saved={in.u32(),in.u8(),in.u64()};
    view.bag.saved.layout=in.u64();
    view.bag.saved.skills.bits=in.u64();
    view.bag.saved.returnUntil=in.u64();
    view.bag.saved.matterUntil=in.u64();
    view.bag.railCue=in.u8();
    view.bag.railSerial=in.u32();
    if (view.bag.railCue > 3) return {};
    view.bag.shoalActive=in.flag();
    view.bag.offerSerial=in.u32();view.bag.offerItem=in.u8();view.bag.offerFrom=in.string();
    if(view.bag.offerItem>=brook::supplyCount || (view.bag.offerSerial!=0)!=(!view.bag.offerFrom.empty()) ||
        (view.bag.offerSerial && !valid_player_name(view.bag.offerFrom)))return {};
    auto &work=view.bag.work;
    work.mode=static_cast<Work>(in.u8());
    work.site=in.u8();work.species=in.u8();work.held=in.flag();work.turned=in.flag();work.cool=in.flag();
    work.panFish=in.u8();view.bag.selectedFish=in.u8();
    if(work.mode>Work::pan || work.site>=10 || work.species>=brook::fishCount ||
       work.panFish>noFish || view.bag.selectedFish>noFish || (work.mode!=Work::pan && work.panFish!=noFish)) return {};
    for (auto &quantity : view.stock) {
        quantity = in.u8();
        if (quantity > brook::cap) return {};
    }
    work.age=in.u32();work.serial=in.u32();work.basket=in.u32();work.smoker=in.u32();work.lockout=in.u32();
    work.tension=in.f32();work.progress=in.f32();work.heat=in.f32();
    work.x=in.f32();work.y=in.f32();work.z=in.f32();
    view.bag.browseSerial=in.u32();
    view.bag.stall=in.u8();
    if (view.bag.stall>2) return {};
    view.serverSeconds=in.u64();
    view.bag.claimed=in.u8();
    view.bag.emptyCaches=in.u8();
    view.bag.highWater=in.u8();
    view.bag.talk = static_cast<Talk>(in.u8());
    view.bag.talkSerial = in.u32();
    view.bag.fisheryAccepted = in.flag();
    if (view.bag.talk > Talk::rail || (view.bag.talk != Talk::none && !view.bag.talkSerial)) return {};
    auto &loot = view.bag.loot;
    loot.serial = in.u32();
    loot.source = in.u8();
    loot.coins = in.u8();
    loot.remaining = in.u8();
    if (loot.source == LootView::closed) {
        if (loot.remaining || loot.coins) return {};
    } else if (!loot.serial || loot.source > LootView::hart || !loot.remaining || loot.coins > 9 ||
               bool(loot.remaining & loot_bit(LootItem::coins)) != (loot.coins != 0) ||
               (loot.source == LootView::hart && loot.remaining != loot_bit(LootItem::ice)) ||
               view.bag.talk != Talk::none) return {};
    view.bag.messageUntil=in.u64();
    view.bag.message=in.string();
    if (!view.bag.saved.valid() || view.bag.highWater>2) return {};
    view.actor = in.u64();
    view.eye = in.vec();
    view.health = in.f32();
    view.experience = in.f32();
    view.inputAck = in.u32();
    const auto count = in.u8();
    if (view.actor == 0 || view.health < 0.F || view.experience < 0.F || count > wire::maxItems) return {};
    for (unsigned i = 0; i < count; ++i) view.items.push_back(in.string());
    view.discipline = in.u8();
    view.selectedSlot = in.u8();
    view.maximumHealth = in.f32();
    view.heldItem = in.string();
    view.shieldEquipped = in.flag();
    view.shieldRaised = in.flag();
    view.mounted = in.flag();
    view.dead = in.flag();
    const auto travel = in.u8();
    if (travel > 2) return {};
    view.travelPending = travel != 0;
    view.credits = travel == 2;
    if (in.flag()) {
        view.heldSpot = birch::SpotLight{{in.vec(), in.f32(), in.vec()}, in.vec(), in.f32(), in.f32()};
        const auto &beam = *view.heldSpot;
        if (beam.light.radius <= 0.F || beam.innerCos <= beam.outerCos) return {};
    }
    view.focusName = in.string();
    view.focusDetail = in.string();
    view.castLabel = in.string();
    const auto pickup = in.u8();
    if (pickup > static_cast<std::uint8_t>(birch::PickupAvailability::hands_full)) return {};
    view.focusPickup = static_cast<birch::PickupAvailability>(pickup);
    view.focusInteractable = in.flag();
    view.castAwaitingRelease = in.flag();
    view.castElapsed = in.u32();
    view.castDuration = in.u32();
    view.held.kind = in.u8();
    view.held.owned = in.flag();
    view.held.inHand = in.flag();
    view.held.lit = in.flag();
    view.held.castOnHeld = in.flag();
    if (in.flag()) {
        view.held.lastUse = HeldActionView::Use{in.u8(), in.u32(), in.flag(), in.flag()};
        if (view.held.lastUse->kind >= wire::heldKindCount || view.held.lastUse->age > wire::maxUseAgeTicks)
            return {};
    }
    view.resourceCurrent = in.u32();
    view.resourceMaximum = in.u32();
    view.lastHitTick = in.u64();
    view.lastHurtTick = in.u64();
    view.lastHitPoint = in.vec();
    if (in.flag()) view.lastHurtOrigin = in.vec();
    view.lastHitDamage = in.f32();
    view.lastHurtDamage = in.f32();
    view.hitCritical = in.flag();
    if (in.flag()) {
        MotionView motion{in.vec(), in.vec(), in.f32(), in.f32(), in.f32()};
        const auto flags = in.u8();
        motion.lowered = (flags & 1) != 0;
        motion.slideArmed = (flags & 2) != 0;
        motion.grounded = (flags & 4) != 0;
        motion.water = in.u8();
        const auto bounded = [](float value, float limit) { return value >= 0.F && value <= limit; };
        if (flags > 7 || motion.water > 2 || !bounded(motion.slideRemaining, 2.F) ||
            !bounded(motion.coyoteRemaining, 1.F) || !bounded(motion.bufferRemaining, 1.F))
            return {};
        view.motion = motion;
    }
    if (view.discipline >= 1 && view.discipline <= 3)
        view.ability.discipline = static_cast<Discipline>(view.discipline);
    for (auto &remaining : view.ability.active) remaining = in.u32();
    view.ability.cooldownRemaining = in.u32();
    if (in.flag()) {
        view.ability.wardAge = in.u32();
        view.ability.wardOnBlock = in.flag();
    }
    const auto equipmentCooldown = in.u32();
    if (equipmentCooldown > maxEquipmentCooldown)
        return {};
    view.equipmentCooldown = static_cast<std::uint16_t>(equipmentCooldown);
    view.damageBoostTicks = in.u32();
    view.swordDamageScale = in.f32();
    const auto servings = in.u8();
    if (servings > 2 || view.damageBoostTicks >
            birch_demo::dangerous_item_detail::damageBoostSeconds * birch::kWorldTicksPerSecond ||
        view.swordDamageScale < 1.F || view.swordDamageScale > 2.F)
        return {};
    if (servings < 2) {
        if (!view.held.owned || !birch_demo::dangerous_item_detail::single_serving(
                static_cast<birch_demo::DangerousItem>(view.held.kind))) return {};
        view.heldServings = servings;
    }
    const auto abilityTicks = [](std::uint32_t ticks) { return ticks <= wire::maxAbilityTicks; };
    if (!std::ranges::all_of(view.ability.active, abilityTicks) || !abilityTicks(view.ability.cooldownRemaining) ||
        (view.ability.wardAge && !abilityTicks(*view.ability.wardAge)))
        return {};
    if (!in.done() || view.discipline > 3 || view.selectedSlot >= 10 || view.maximumHealth < view.health ||
        view.lastHitDamage < 0.F || view.lastHurtDamage < 0.F || view.resourceCurrent > view.resourceMaximum ||
        (view.lastHurtOrigin && (!view.lastHurtTick || view.lastHurtDamage <= 0.F)) ||
        (view.held.kind >= wire::heldKindCount && view.held.kind != wire::noHeldKind) ||
        view.castDuration > wire::maxCastTicks ||
        (view.castDuration == 0 && (view.castElapsed != 0 || view.held.castOnHeld)) ||
        (view.castElapsed > view.castDuration && !view.castAwaitingRelease)) return {};
    return view;
}

} // namespace dangerous_cavern::campaign
