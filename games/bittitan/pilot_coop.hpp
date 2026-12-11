#pragma once

#include "birch/net_session.hpp"
#include "birch/world.hpp"
#include "../shared/identity/identity_provider.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace bittitan {

inline constexpr std::uint32_t kPilotArMagSize = 28;
inline constexpr std::uint32_t kPilotArCooldownTicks = 7; // 60 Hz
inline constexpr std::uint32_t kPilotArReloadTicks = 78;  // 60 Hz
inline constexpr float kPilotArDamage = 14.F;
inline constexpr float kPilotArRecoilPitch = 0.018F;
inline constexpr float kPilotMoveSpeed = 6.4F;
inline constexpr float kPilotFixedStep = 1.F / 60.F;

enum class PilotCommand : std::uint16_t {
    move_input = 201,
    fire_ar = 202,
    reload_ar = 203,
};

struct PilotMovePayload {
    float forward{};
    float right{};
    float yaw{};
    float pitch{};
    bool menuOpen{};
};

struct PilotFirePayload {
    birch::Vec3 aimDir{};
};

struct PilotReloadPayload {
    std::uint8_t slot{};
};

namespace wire_detail {

inline void put_f32(std::vector<std::byte> &out, float v) {
    const auto bits = std::bit_cast<std::uint32_t>(v);
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((bits >> (i * 8)) & 0xFFU));
}

inline std::optional<float> get_f32(std::span<const std::byte> b, std::size_t off) noexcept {
    if (off + 4 > b.size())
        return std::nullopt;
    std::uint32_t bits = 0;
    for (int i = 0; i < 4; ++i)
        bits |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(b[off + i])) << (i * 8);
    const float v = std::bit_cast<float>(bits);
    return std::isfinite(v) ? std::optional{v} : std::nullopt;
}

inline std::optional<float> ray_aabb_distance(birch::Vec3 origin, birch::Vec3 dir, const birch::Aabb &box,
                                              float maxDist = 200.F) noexcept {
    float tmin = 0.F;
    float tmax = maxDist;
    const float o[3] = {origin.x, origin.y, origin.z};
    const float d[3] = {dir.x, dir.y, dir.z};
    const float mn[3] = {box.min.x, box.min.y, box.min.z};
    const float mx[3] = {box.max.x, box.max.y, box.max.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(d[axis]) < 1.e-6F) {
            if (o[axis] < mn[axis] || o[axis] > mx[axis])
                return std::nullopt;
            continue;
        }
        float t1 = (mn[axis] - o[axis]) / d[axis];
        float t2 = (mx[axis] - o[axis]) / d[axis];
        if (t1 > t2)
            std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax)
            return std::nullopt;
    }
    return tmin;
}

} // namespace wire_detail

[[nodiscard]] inline std::vector<std::byte> encode_pilot_move(const PilotMovePayload &p) {
    std::vector<std::byte> out;
    out.reserve(17);
    wire_detail::put_f32(out, std::clamp(p.forward, -1.F, 1.F));
    wire_detail::put_f32(out, std::clamp(p.right, -1.F, 1.F));
    wire_detail::put_f32(out, p.yaw);
    wire_detail::put_f32(out, p.pitch);
    out.push_back(static_cast<std::byte>(p.menuOpen ? 1U : 0U));
    return out;
}

[[nodiscard]] inline std::optional<PilotMovePayload> decode_pilot_move(std::span<const std::byte> b) {
    if (b.size() != 17)
        return std::nullopt;
    const auto fwd = wire_detail::get_f32(b, 0);
    const auto rgt = wire_detail::get_f32(b, 4);
    const auto yaw = wire_detail::get_f32(b, 8);
    const auto pitch = wire_detail::get_f32(b, 12);
    if (!fwd || !rgt || !yaw || !pitch)
        return std::nullopt;
    return PilotMovePayload{std::clamp(*fwd, -1.F, 1.F), std::clamp(*rgt, -1.F, 1.F), *yaw, *pitch,
                            std::to_integer<std::uint8_t>(b[16]) != 0};
}

[[nodiscard]] inline std::vector<std::byte> encode_pilot_fire(birch::Vec3 aimDir) {
    std::vector<std::byte> out;
    out.reserve(12);
    wire_detail::put_f32(out, aimDir.x);
    wire_detail::put_f32(out, aimDir.y);
    wire_detail::put_f32(out, aimDir.z);
    return out;
}

[[nodiscard]] inline std::optional<PilotFirePayload> decode_pilot_fire(std::span<const std::byte> b) {
    if (b.size() != 12)
        return std::nullopt;
    const auto x = wire_detail::get_f32(b, 0);
    const auto y = wire_detail::get_f32(b, 4);
    const auto z = wire_detail::get_f32(b, 8);
    if (!x || !y || !z)
        return std::nullopt;
    const birch::Vec3 v{*x, *y, *z};
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lenSq < 1.e-6F)
        return std::nullopt;
    const float invLen = 1.F / std::sqrt(lenSq);
    return PilotFirePayload{{v.x * invLen, v.y * invLen, v.z * invLen}};
}

[[nodiscard]] inline std::vector<std::byte> encode_pilot_reload(std::uint8_t slot = 0) {
    return {static_cast<std::byte>(slot)};
}

[[nodiscard]] inline std::optional<PilotReloadPayload> decode_pilot_reload(std::span<const std::byte> b) {
    if (b.size() != 1)
        return std::nullopt;
    return PilotReloadPayload{std::to_integer<std::uint8_t>(b[0])};
}

// Public pilot pose (NO private ammo, reload, or recoil correction fields).
struct PublicPilotPose {
    std::uint64_t actorId{};
    std::string displayName{};
    birch::Vec3 position{};
    float yaw{};
    float pitch{};
    bool alive{true};
    bool menuOpen{false};
};

struct BitTitanPublicProjection {
    std::uint64_t snapshotRevision{};
    birch::GrowthTick simulationTick{};
    birch::net::VisitId visit{};
    float defenderHp{};
    float defenderMaxHp{};
    bool defenderAlive{};
    birch::Aabb coverBounds{};
    std::vector<PublicPilotPose> pilots{};
};

// Strictly owner-only private pilot weapon & correction state.
struct BitTitanPrivateProjection {
    std::uint64_t snapshotRevision{};
    birch::GrowthTick simulationTick{};
    birch::net::VisitId visit{};
    birch::net::SessionId session{};
    std::uint64_t actorId{};
    std::uint32_t ammo{};
    std::uint32_t magCapacity{kPilotArMagSize};
    std::uint32_t fireCooldownTicks{};
    std::uint32_t reloadTicks{};
    float recoilPitch{};
};

// BitTitan 0.5.0 authoritative 60 Hz pilot co-op match (Package D).
// Driven via birch::net::SessionScheduler with tickDivisor = 2 (60 Hz from 120 Hz host).
// Never adapts BitTitan gameplay to WorldPlay.
class BitTitanPilotCoopMatch {
  public:
    explicit BitTitanPilotCoopMatch(float defenderMaxHp = 56.F, birch::net::SchedulerConfig cfg = {})
        : scheduler_(birch::net::VisitId{10, 1}, with_60hz_divisor(cfg)),
          defenderHp_(defenderMaxHp),
          defenderMaxHp_(defenderMaxHp) {
        register_rules();
    }

    [[nodiscard]] birch::net::SessionScheduler &scheduler() noexcept { return scheduler_; }
    [[nodiscard]] const birch::net::SessionScheduler &scheduler() const noexcept { return scheduler_; }

    [[nodiscard]] birch::net::GuestInvite issue_match_invite(std::uint32_t maxUses = 2,
                                                             birch::GrowthTick ttl = 3600) {
        return scheduler_.issue_invite(maxUses, ttl);
    }

    [[nodiscard]] birch::net::AdmitOutcome join_pilot(std::uint64_t inviteToken,
                                                      const birch::identity::AuthenticatedIdentity &id,
                                                      birch::Vec3 spawnPos) {
        const std::uint64_t actorId = nextActorId_++;
        const auto adm = scheduler_.admit_guest(inviteToken, id.displayName, actorId);
        if (adm.status == birch::net::AdmitStatus::admitted && adm.grant) {
            // Joining/deploying a pilot NEVER resets the shared match or defender HP!
            pilots_.emplace(actorId, PilotState{actorId, adm.grant->session, id.displayName, spawnPos});
        }
        return adm;
    }

    // Drive one 120 Hz host tick; BitTitan advances its 60 Hz simulation once every 2 host ticks.
    [[nodiscard]] std::vector<birch::net::GameCommandReceipt> step_host_tick() {
        return scheduler_.step_host_tick([this](birch::GrowthTick) { step_60hz_match(); });
    }

    [[nodiscard]] BitTitanPublicProjection project_public() const {
        BitTitanPublicProjection out;
        out.snapshotRevision = scheduler_.snapshot_revision();
        out.simulationTick = scheduler_.simulation_tick();
        out.visit = scheduler_.visit();
        out.defenderHp = defenderHp_;
        out.defenderMaxHp = defenderMaxHp_;
        out.defenderAlive = defenderHp_ > 0.F;
        out.coverBounds = coverBounds_;
        for (const auto &[aid, p] : pilots_) {
            const auto lc = scheduler_.session_lifecycle(p.session);
            if (!lc || *lc == birch::net::SessionLifecycle::detached)
                continue;
            out.pilots.push_back({aid, p.displayName, p.position, p.yaw, p.pitch, p.alive, p.menuOpen});
        }
        return out;
    }

    [[nodiscard]] std::optional<BitTitanPrivateProjection> project_private(birch::net::SessionId session) const {
        const auto aid = scheduler_.session_actor(session);
        if (!aid)
            return std::nullopt;
        const auto it = pilots_.find(*aid);
        if (it == pilots_.end())
            return std::nullopt;
        const auto &p = it->second;
        return BitTitanPrivateProjection{
            scheduler_.snapshot_revision(),
            scheduler_.simulation_tick(),
            scheduler_.session_visit(session).value_or(scheduler_.visit()),
            session,
            p.actorId,
            p.ammo,
            kPilotArMagSize,
            p.fireCooldownTicks,
            p.reloadTicks,
            p.recoilPitch,
        };
    }

  private:
    struct PilotState {
        std::uint64_t actorId{};
        birch::net::SessionId session{};
        std::string displayName{};
        birch::Vec3 position{};
        float yaw{0.F};
        float pitch{0.F};
        float inputForward{0.F};
        float inputRight{0.F};
        bool alive{true};
        bool menuOpen{false};
        std::uint32_t ammo{kPilotArMagSize};
        std::uint32_t fireCooldownTicks{0};
        std::uint32_t reloadTicks{0};
        float recoilPitch{0.F};
    };

    static birch::net::SchedulerConfig with_60hz_divisor(birch::net::SchedulerConfig cfg) noexcept {
        cfg.tickDivisor = 2; // 60 Hz BitTitan simulation driven from 120 Hz host scheduler.
        return cfg;
    }

    void step_60hz_match() {
        for (auto &[_, p] : pilots_) {
            const auto lc = scheduler_.session_lifecycle(p.session);
            const bool active = lc && *lc == birch::net::SessionLifecycle::connected && p.alive;
            if (!active || p.menuOpen) {
                p.inputForward = 0.F;
                p.inputRight = 0.F;
            }
            // Apply sequenced movement on the 60 Hz match tick.
            const float sinY = std::sin(p.yaw);
            const float cosY = std::cos(p.yaw);
            const birch::Vec3 fwd{sinY, 0.F, -cosY};
            const birch::Vec3 right{cosY, 0.F, sinY};
            const birch::Vec3 move{fwd.x * p.inputForward + right.x * p.inputRight, 0.F,
                                   fwd.z * p.inputForward + right.z * p.inputRight};
            p.position.x += move.x * kPilotMoveSpeed * kPilotFixedStep;
            p.position.z += move.z * kPilotMoveSpeed * kPilotFixedStep;

            if (p.fireCooldownTicks > 0)
                --p.fireCooldownTicks;
            if (p.reloadTicks > 0) {
                --p.reloadTicks;
                if (p.reloadTicks == 0)
                    p.ammo = kPilotArMagSize;
            }
        }
    }

    void register_rules() {
        using namespace birch::net;

        scheduler_.register_command<PilotMovePayload>(
            static_cast<std::uint16_t>(PilotCommand::move_input), ProjectionAudience::public_world,
            decode_pilot_move,
            [this](const GameCommandContext &ctx, const PilotMovePayload &m) -> GameCommandOutcome {
                auto it = pilots_.find(ctx.actorId);
                if (it == pilots_.end() || !it->second.alive)
                    return {CommandStatus::rejected_actor_ineligible, 0, "pilot_ineligible",
                            ProjectionAudience::omitted};
                auto &p = it->second;
                p.menuOpen = m.menuOpen;
                p.yaw = m.yaw;
                p.pitch = m.pitch;
                p.inputForward = m.menuOpen ? 0.F : m.forward;
                p.inputRight = m.menuOpen ? 0.F : m.right;
                return {CommandStatus::committed, ctx.actorId, "move_applied", ProjectionAudience::public_world};
            });

        scheduler_.register_command<PilotFirePayload>(
            static_cast<std::uint16_t>(PilotCommand::fire_ar), ProjectionAudience::public_world,
            decode_pilot_fire,
            [this](const GameCommandContext &ctx, const PilotFirePayload &f) -> GameCommandOutcome {
                auto it = pilots_.find(ctx.actorId);
                if (it == pilots_.end() || !it->second.alive || it->second.menuOpen)
                    return {CommandStatus::rejected_actor_ineligible, 0, "cannot_fire", ProjectionAudience::omitted};
                auto &p = it->second;
                // Rejected shot consumes NOTHING (0 rounds, 0 recoil, 0 cooldown).
                if (p.ammo == 0 || p.fireCooldownTicks > 0 || p.reloadTicks > 0)
                    return {CommandStatus::rejected_actor_ineligible, 0, "weapon_not_ready",
                            ProjectionAudience::omitted};

                // Authoritative AR shot commit: consume 1 round, set cooldown, advance recoil ONCE.
                --p.ammo;
                p.fireCooldownTicks = kPilotArCooldownTicks;
                p.recoilPitch += kPilotArRecoilPitch;

                const birch::Vec3 eye{p.position.x, p.position.y + 1.55F, p.position.z};
                const auto coverHit = wire_detail::ray_aabb_distance(eye, f.aimDir, coverBounds_);
                const auto defHit =
                    defenderHp_ > 0.F ? wire_detail::ray_aabb_distance(eye, f.aimDir, defenderBounds_) : std::nullopt;

                if (coverHit && (!defHit || *coverHit < *defHit))
                    return {CommandStatus::committed, 0, "hit_cover", ProjectionAudience::public_world};

                if (defHit && defenderHp_ > 0.F) {
                    defenderHp_ = std::max(0.F, defenderHp_ - kPilotArDamage);
                    return {CommandStatus::committed, 1,
                            defenderHp_ <= 0.F ? "defender_defeated" : "hit_defender",
                            ProjectionAudience::public_world};
                }
                return {CommandStatus::committed, 0, "miss", ProjectionAudience::public_world};
            });

        scheduler_.register_command<PilotReloadPayload>(
            static_cast<std::uint16_t>(PilotCommand::reload_ar), ProjectionAudience::owner_private,
            decode_pilot_reload,
            [this](const GameCommandContext &ctx, const PilotReloadPayload &) -> GameCommandOutcome {
                auto it = pilots_.find(ctx.actorId);
                if (it == pilots_.end() || !it->second.alive || it->second.menuOpen)
                    return {CommandStatus::rejected_actor_ineligible, 0, "cannot_reload",
                            ProjectionAudience::omitted};
                auto &p = it->second;
                if (p.reloadTicks > 0 || p.ammo >= kPilotArMagSize)
                    return {CommandStatus::rejected_actor_ineligible, 0, "reload_unnecessary",
                            ProjectionAudience::omitted};
                p.reloadTicks = kPilotArReloadTicks;
                return {CommandStatus::committed, ctx.actorId, "reloading", ProjectionAudience::owner_private};
            });
    }

    birch::net::SessionScheduler scheduler_;
    // Sunspire apron bulkhead cover (x in [-2, 2], z in [-9, -7]) and defender behind/beside it (z in [-16, -14]).
    birch::Aabb coverBounds_{{-2.0F, 0.0F, -9.0F}, {2.0F, 3.0F, -7.0F}};
    birch::Aabb defenderBounds_{{-1.0F, 0.0F, -16.0F}, {1.0F, 2.5F, -14.0F}};
    float defenderHp_{56.F};
    float defenderMaxHp_{56.F};
    std::uint64_t nextActorId_{1};
    std::map<std::uint64_t, PilotState> pilots_{};
};

} // namespace bittitan
