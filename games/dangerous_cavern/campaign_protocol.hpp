#pragma once

#include "../shared/dangerous/encounter_visual_pose.hpp"
#include "disciplines.hpp"
#include "birch/lighting.hpp"
#include "birch/math.hpp"
#include "birch/net_wire.hpp"
#include "birch/physics.hpp"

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

enum class Area : std::uint8_t { brook = 1, descent };

inline constexpr std::uint16_t actionCommand = 201;
inline constexpr std::size_t maxParty = 2;
inline constexpr std::size_t roomCount = 3;
inline constexpr std::uint8_t outsideRoom = 255;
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
};

// One fixed-tick movement sample. The host applies each in order as one motor
// step; the client quantizes axes before predicting with the same frame, so
// both step the motor with identical input.
struct InputFrame {
    std::uint32_t sequence{};
    Aim aim{};
    std::int8_t forward{}, right{}, vertical{};
    bool sprint{}, jump{}, slide{};

    [[nodiscard]] static std::int8_t quantize(float axis) noexcept {
        return std::isfinite(axis) ? static_cast<std::int8_t>(std::lround(std::clamp(axis, -1.F, 1.F) * 127.F)) : 0;
    }
    [[nodiscard]] static InputFrame from(std::uint32_t sequence, const Motion &motion, bool jump, bool slide) noexcept {
        return {sequence, motion.aim, quantize(motion.forward), quantize(motion.right), quantize(motion.vertical),
                motion.sprint, jump, slide};
    }
    [[nodiscard]] Motion motion() const noexcept {
        return {aim, forward / 127.F, right / 127.F, vertical / 127.F, sprint};
    }
};

// The single conversion both host and client use to step the motor.
[[nodiscard]] inline birch::MotorInput motor_input(const InputFrame &frame) noexcept {
    const auto motion = frame.motion();
    return {motion.aim.motion(motion.forward, motion.right), frame.jump, motion.sprint, motion.vertical,
            motion.aim.forward().y * motion.forward, frame.slide};
}

enum class Action : std::uint8_t {
    interact, attack, release, secondary, select_slot, ability, jump, slide, cancel, choose_discipline, toggle_shield
};

struct Intent {
    Action action{};
    Aim aim{};
    std::uint8_t slot{};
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
};

struct EnemyView {
    std::uint64_t id{};
    std::uint8_t room{outsideRoom};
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

// One wand bolt contact, for every player in the area. Age is in ticks at the
// snapshot; the client replays it through the same WandImpacts the solo game draws.
struct ImpactView {
    std::uint32_t age{};
    birch::Vec3 point{}, incoming{};
    birch::Color tint{};
};

struct RoomView {
    std::uint8_t guardsRemaining{};
    bool opened{};
    bool bonusClaimed{};
    float chestPhase{};
};

struct PublicView {
    Area area{Area::brook};
    std::uint64_t tick{};
    std::vector<PlayerView> players;
    std::vector<EnemyView> enemies;
    std::array<RoomView, roomCount> rooms{};
    std::uint8_t keys{};
    bool spillwayOpen{};
    bool spillwayReceiverWet{};
    bool sealOpen{};
    float solarHour{8.F}, wheelPhase{};
    birch::Vec3 trolleyPosition{};
    std::vector<PickupView> pickups;
    std::vector<ProjectileView> projectiles;
    std::vector<ImpactView> impacts;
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
    std::uint8_t discipline{}, selectedSlot{};
    float maximumHealth{};
    std::string heldItem;
    bool shieldEquipped{}, shieldRaised{}, mounted{}, dead{}, travelPending{};
    std::optional<birch::SpotLight> heldSpot;
    std::string focusName, focusDetail, castLabel;
    bool focusPickup{}, castAwaitingRelease{};
    std::uint32_t castElapsed{}, castDuration{}; // Ticks at the snapshot; zero duration means no cast.
    HeldActionView held{};
    std::uint32_t resourceCurrent{}, resourceMaximum{};
    std::uint64_t lastHitTick{}, lastHurtTick{};
    birch::Vec3 lastHitPoint{};
    float lastHitDamage{}, lastHurtDamage{};
    bool hitCritical{};
    std::optional<MotionView> motion; // Absent while the actor has no motor.
    AbilityView ability{};            // Class ability state; discipline matches the field above.
};

namespace wire {
// Each payload has its own marker so older clients cannot attach a partial
// or differently interpreted baseline to a current control grant.
inline constexpr std::uint32_t publicViewV4 = 0x43440401;
inline constexpr std::uint32_t ownerViewV5 = 0x43440502;
inline constexpr std::uint32_t inputsV2 = 0x43440203;
// Fits the transport's 256-byte input payload: 9 header + 16 x 12 bytes.
inline constexpr std::size_t maxInputBatch = 16;
inline constexpr std::uint32_t intentV1 = 0x43440104;
inline constexpr std::size_t maxEnemies = 16, maxImpacts = 4;
inline constexpr std::uint32_t maxImpactAgeTicks = 40, maxAbilityTicks = 120U * 120U;
inline constexpr std::size_t maxItems = 32;
inline constexpr std::size_t maxPickups = 15, maxProjectiles = 16;
inline constexpr std::size_t payloadBytes = 4096;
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
    out.u32(wire::inputsV2);
    out.u32(frames.empty() ? 0U : frames.front().sequence);
    out.u8(static_cast<std::uint8_t>(std::min(frames.size(), wire::maxInputBatch)));
    for (const auto &frame : frames.first(std::min(frames.size(), wire::maxInputBatch))) {
        out.aim(frame.aim);
        out.u8(static_cast<std::uint8_t>(frame.forward));
        out.u8(static_cast<std::uint8_t>(frame.right));
        out.u8(static_cast<std::uint8_t>(frame.vertical));
        out.u8(static_cast<std::uint8_t>((frame.sprint ? 1 : 0) | (frame.jump ? 2 : 0) | (frame.slide ? 4 : 0)));
    }
    return std::move(out.bytes);
}

inline std::optional<std::vector<InputFrame>> decode_inputs(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::inputsV2) return {};
    const auto first = in.u32();
    const auto count = in.u8();
    if (first == 0 || count == 0 || count > wire::maxInputBatch ||
        first > std::numeric_limits<std::uint32_t>::max() - (count - 1U))
        return {};
    std::vector<InputFrame> frames;
    frames.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        InputFrame frame{first + i, in.aim()};
        const auto axis = [&](std::int8_t &value) {
            value = static_cast<std::int8_t>(in.u8());
            return value != std::numeric_limits<std::int8_t>::min();
        };
        if (!axis(frame.forward) || !axis(frame.right) || !axis(frame.vertical)) return {};
        const auto flags = in.u8();
        if (flags > 7) return {};
        frame.sprint = (flags & 1) != 0;
        frame.jump = (flags & 2) != 0;
        frame.slide = (flags & 4) != 0;
        frames.push_back(frame);
    }
    if (!in.done()) return {};
    return frames;
}

inline std::vector<std::byte> encode(const Intent &intent) {
    wire::Writer out;
    out.u32(wire::intentV1);
    out.u8(static_cast<std::uint8_t>(intent.action));
    out.aim(intent.aim);
    out.u8(intent.slot);
    return std::move(out.bytes);
}

inline std::optional<Intent> decode_intent(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::intentV1) return {};
    const auto action = in.u8();
    const Intent value{static_cast<Action>(action), in.aim(), in.u8()};
    if (!in.done() || action > static_cast<std::uint8_t>(Action::toggle_shield)) return {};
    if (value.action == Action::select_slot) {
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
    out.u32(wire::publicViewV4);
    out.u8(static_cast<std::uint8_t>(view.area));
    out.u64(view.tick);
    out.u8(static_cast<std::uint8_t>(view.players.size()));
    for (const auto &player : view.players) {
        out.u64(player.actor);
        out.vec(player.feet);
        out.aim(player.aim);
        out.string(player.name);
        out.u8(player.connected);
        out.u8(player.discipline);
        out.string(player.heldItem, 48);
        out.u8(player.dead);
        out.u8(player.mounted);
    }
    out.u8(static_cast<std::uint8_t>(view.enemies.size()));
    for (const auto &enemy : view.enemies) {
        out.u64(enemy.id);
        out.u8(enemy.room);
        out.vec(enemy.feet);
        out.vec(enemy.aimPoint);
        out.f32(enemy.health);
        out.string(enemy.name, 48);
        out.f32(enemy.maximumHealth);
        out.u8(enemy.windingUp);
        wire::pose(out, enemy.pose);
    }
    for (const auto &room : view.rooms) {
        out.u8(room.guardsRemaining);
        out.u8(room.opened);
        out.u8(room.bonusClaimed);
        out.f32(room.chestPhase);
    }
    out.u8(view.keys);
    out.u8(view.spillwayOpen);
    out.u8(view.spillwayReceiverWet);
    out.u8(view.sealOpen);
    out.f32(view.solarHour);
    out.f32(view.wheelPhase);
    out.vec(view.trolleyPosition);
    out.u8(static_cast<std::uint8_t>(view.pickups.size()));
    for (const auto &pickup : view.pickups) {
        out.u64(pickup.id);
        out.string(pickup.item, 48);
        out.vec(pickup.position);
    }
    // The mandatory actor and prop samples precede transient projectiles.
    // The envelope keeps the transport's existing fixed 4096-byte audience cap.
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
        if (sent >= wire::maxProjectiles || out.bytes.size() + sample.bytes.size() > wire::payloadBytes) break;
        out.bytes.insert(out.bytes.end(), sample.bytes.begin(), sample.bytes.end());
        ++sent;
    }
    out.bytes[countAt] = static_cast<std::byte>(sent);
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
        if (impacts >= wire::maxImpacts || out.bytes.size() + sample.bytes.size() > wire::payloadBytes) break;
        out.bytes.insert(out.bytes.end(), sample.bytes.begin(), sample.bytes.end());
        ++impacts;
    }
    out.bytes[impactsAt] = static_cast<std::byte>(impacts);
    return std::move(out.bytes);
}

inline std::optional<PublicView> decode_public(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::publicViewV4) return {};
    PublicView view;
    view.area = static_cast<Area>(in.u8());
    view.tick = in.u64();
    const auto players = in.u8();
    if ((view.area != Area::brook && view.area != Area::descent) || players > maxParty) return {};
    for (unsigned i = 0; i < players; ++i) {
        PlayerView player{in.u64(), in.vec(), in.aim(), in.string(), in.flag(),
                          in.u8(), in.string(), in.flag(), in.flag()};
        if (player.actor == 0 || player.discipline < 1 || player.discipline > 3) return {};
        for (const auto &previous : view.players)
            if (previous.actor == player.actor) return {};
        view.players.push_back(std::move(player));
    }
    const auto enemies = in.u8();
    if (enemies > wire::maxEnemies) return {};
    for (unsigned i = 0; i < enemies; ++i) {
        EnemyView enemy{in.u64(), in.u8(), in.vec(), in.vec(), in.f32(), in.string(), in.f32(), in.flag()};
        const auto pose = wire::pose(in);
        if (!pose || enemy.id == 0 || (enemy.room >= roomCount && enemy.room != outsideRoom) ||
            enemy.health < 0.F || enemy.maximumHealth < enemy.health)
            return {};
        enemy.pose = *pose;
        view.enemies.push_back(std::move(enemy));
    }
    for (auto &room : view.rooms) {
        room = {in.u8(), in.flag(), in.flag(), in.f32()};
        if (room.chestPhase < 0.F || room.chestPhase > 1.F) return {};
    }
    view.keys = in.u8();
    view.spillwayOpen = in.flag();
    view.spillwayReceiverWet = in.flag();
    view.sealOpen = in.flag();
    view.solarHour = in.f32();
    view.wheelPhase = in.f32();
    view.trolleyPosition = in.vec();
    const auto pickups = in.u8();
    if (pickups > wire::maxPickups) return {};
    for (unsigned i = 0; i < pickups; ++i) {
        PickupView pickup{in.u64(), in.string(), in.vec()};
        if (!pickup.id || pickup.item.empty()) return {};
        view.pickups.push_back(std::move(pickup));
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
    const auto impacts = in.u8();
    if (impacts > wire::maxImpacts) return {};
    for (unsigned i = 0; i < impacts; ++i) {
        ImpactView impact{in.u32(), in.vec(), in.vec(), in.color()};
        if (impact.age > wire::maxImpactAgeTicks) return {};
        view.impacts.push_back(impact);
    }
    if (!in.done() || view.keys > roomCount || view.solarHour < 0.F || view.solarHour > 24.F ||
        view.wheelPhase < 0.F || view.wheelPhase > 1.F) return {};
    return view;
}

inline std::vector<std::byte> encode(const OwnerView &view) {
    wire::Writer out;
    out.u32(wire::ownerViewV5);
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
    out.u8(view.travelPending);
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
    out.u8(view.focusPickup);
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
    return std::move(out.bytes);
}

inline std::optional<OwnerView> decode_owner(std::span<const std::byte> bytes) {
    wire::Reader in(bytes);
    if (in.u32() != wire::ownerViewV5) return {};
    OwnerView view{in.u64(), in.vec(), in.f32(), in.f32(), in.u32(), {}};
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
    view.travelPending = in.flag();
    if (in.flag()) {
        view.heldSpot = birch::SpotLight{{in.vec(), in.f32(), in.vec()}, in.vec(), in.f32(), in.f32()};
        const auto &beam = *view.heldSpot;
        if (beam.light.radius <= 0.F || beam.innerCos <= beam.outerCos) return {};
    }
    view.focusName = in.string();
    view.focusDetail = in.string();
    view.castLabel = in.string();
    view.focusPickup = in.flag();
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
    const auto abilityTicks = [](std::uint32_t ticks) { return ticks <= wire::maxAbilityTicks; };
    if (!std::ranges::all_of(view.ability.active, abilityTicks) || !abilityTicks(view.ability.cooldownRemaining) ||
        (view.ability.wardAge && !abilityTicks(*view.ability.wardAge)))
        return {};
    if (!in.done() || view.discipline > 3 || view.selectedSlot >= 10 || view.maximumHealth < view.health ||
        view.lastHitDamage < 0.F || view.lastHurtDamage < 0.F || view.resourceCurrent > view.resourceMaximum ||
        (view.held.kind >= wire::heldKindCount && view.held.kind != wire::noHeldKind) ||
        view.castDuration > wire::maxCastTicks ||
        (view.castDuration == 0 && (view.castElapsed != 0 || view.held.castOnHeld)) ||
        (view.castElapsed > view.castDuration && !view.castAwaitingRelease)) return {};
    return view;
}

} // namespace dangerous_cavern::campaign
