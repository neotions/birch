#pragma once

#include "arena.hpp"
#include "game.hpp"
#include "birch/net_loopback.hpp"
#include "birch/net_session.hpp"
#include "../shared/identity/identity_provider.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace bittitan {

inline constexpr std::uint32_t kPilotArMagSize = 28;
inline constexpr std::uint32_t kPilotArCooldownTicks = 7; // 60 Hz
inline constexpr float kPilotArDamage = 14.F;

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

inline void put_u32(std::vector<std::byte> &out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}

inline void put_u64(std::vector<std::byte> &out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}

inline void put_f32(std::vector<std::byte> &out, float v) { put_u32(out, std::bit_cast<std::uint32_t>(v)); }

inline std::optional<std::uint32_t> get_u32(std::span<const std::byte> b, std::size_t off) noexcept {
    if (off + 4 > b.size()) return std::nullopt;
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i)
        v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(b[off + i])) << (i * 8);
    return v;
}

inline std::optional<std::uint64_t> get_u64(std::span<const std::byte> b, std::size_t off) noexcept {
    if (off + 8 > b.size()) return std::nullopt;
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(b[off + i])) << (i * 8);
    return v;
}

inline std::optional<float> get_f32(std::span<const std::byte> b, std::size_t off) noexcept {
    const auto bits = get_u32(b, off);
    if (!bits) return std::nullopt;
    const float v = std::bit_cast<float>(*bits);
    return std::isfinite(v) ? std::optional{v} : std::nullopt;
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
    if (b.size() != 17) return std::nullopt;
    const auto fwd = wire_detail::get_f32(b, 0);
    const auto rgt = wire_detail::get_f32(b, 4);
    const auto yaw = wire_detail::get_f32(b, 8);
    const auto pitch = wire_detail::get_f32(b, 12);
    if (!fwd || !rgt || !yaw || !pitch) return std::nullopt;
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
    if (b.size() != 12) return std::nullopt;
    const auto x = wire_detail::get_f32(b, 0);
    const auto y = wire_detail::get_f32(b, 4);
    const auto z = wire_detail::get_f32(b, 8);
    if (!x || !y || !z) return std::nullopt;
    const birch::Vec3 v{*x, *y, *z};
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lenSq < 1.e-6F) return std::nullopt;
    const float invLen = 1.F / std::sqrt(lenSq);
    return PilotFirePayload{{v.x * invLen, v.y * invLen, v.z * invLen}};
}

[[nodiscard]] inline std::vector<std::byte> encode_pilot_reload(std::uint8_t slot = 0) {
    return {static_cast<std::byte>(slot)};
}

[[nodiscard]] inline std::optional<PilotReloadPayload> decode_pilot_reload(std::span<const std::byte> b) {
    if (b.size() != 1) return std::nullopt;
    return PilotReloadPayload{std::to_integer<std::uint8_t>(b[0])};
}

// Public pilot pose (NO private ammo, reload, or recoil correction fields).
struct PublicPilotPose {
    std::uint64_t actorId{};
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
    birch::Vec3 defenderFeet{};
    bool defenderAlive{};
    std::vector<PublicPilotPose> pilots{};
};

// Strictly owner-only private pilot weapon & correction state.
struct BitTitanPrivateProjection {
    std::uint64_t actorId{};
    std::uint32_t ammo{};
    std::uint32_t magCapacity{kPilotArMagSize};
    std::uint32_t fireCooldownTicks{};
    std::uint32_t reloadTicks{};
    float recoilPitch{};
};

[[nodiscard]] inline std::vector<std::byte> encode_bittitan_public(const BitTitanPublicProjection &pub) {
    std::vector<std::byte> out;
    wire_detail::put_f32(out, pub.defenderHp);
    wire_detail::put_f32(out, pub.defenderFeet.x);
    wire_detail::put_f32(out, pub.defenderFeet.y);
    wire_detail::put_f32(out, pub.defenderFeet.z);
    out.push_back(static_cast<std::byte>(pub.defenderAlive ? 1U : 0U));
    wire_detail::put_u32(out, static_cast<std::uint32_t>(pub.pilots.size()));
    for (const auto &p : pub.pilots) {
        wire_detail::put_u64(out, p.actorId);
        wire_detail::put_f32(out, p.position.x);
        wire_detail::put_f32(out, p.position.y);
        wire_detail::put_f32(out, p.position.z);
        wire_detail::put_f32(out, p.yaw);
        wire_detail::put_f32(out, p.pitch);
        out.push_back(static_cast<std::byte>(p.alive ? 1U : 0U));
        out.push_back(static_cast<std::byte>(p.menuOpen ? 1U : 0U));
    }
    return out;
}

[[nodiscard]] inline std::optional<BitTitanPublicProjection> decode_bittitan_public(std::span<const std::byte> b) {
    if (b.size() < 21) return std::nullopt;
    BitTitanPublicProjection pub;
    const auto hp = wire_detail::get_f32(b, 0);
    const auto dx = wire_detail::get_f32(b, 4);
    const auto dy = wire_detail::get_f32(b, 8);
    const auto dz = wire_detail::get_f32(b, 12);
    const auto count = wire_detail::get_u32(b, 17);
    if (!hp || !dx || !dy || !dz || !count || *count > 16) return std::nullopt;
    pub.defenderHp = *hp;
    pub.defenderFeet = {*dx, *dy, *dz};
    pub.defenderAlive = std::to_integer<std::uint8_t>(b[16]) != 0;
    std::size_t off = 21;
    for (std::uint32_t i = 0; i < *count; ++i) {
        if (off + 30 > b.size()) return std::nullopt;
        const auto aid = wire_detail::get_u64(b, off);
        const auto px = wire_detail::get_f32(b, off + 8);
        const auto py = wire_detail::get_f32(b, off + 12);
        const auto pz = wire_detail::get_f32(b, off + 16);
        const auto yaw = wire_detail::get_f32(b, off + 20);
        const auto pit = wire_detail::get_f32(b, off + 24);
        if (!aid || !px || !py || !pz || !yaw || !pit) return std::nullopt;
        pub.pilots.push_back({*aid, {*px, *py, *pz}, *yaw, *pit,
                              std::to_integer<std::uint8_t>(b[off + 28]) != 0,
                              std::to_integer<std::uint8_t>(b[off + 29]) != 0});
        off += 30;
    }
    return off == b.size() ? std::optional{std::move(pub)} : std::nullopt;
}

[[nodiscard]] inline std::vector<std::byte> encode_bittitan_private(const BitTitanPrivateProjection &priv) {
    std::vector<std::byte> out;
    out.reserve(28);
    wire_detail::put_u64(out, priv.actorId);
    wire_detail::put_u32(out, priv.ammo);
    wire_detail::put_u32(out, priv.magCapacity);
    wire_detail::put_u32(out, priv.fireCooldownTicks);
    wire_detail::put_u32(out, priv.reloadTicks);
    wire_detail::put_f32(out, priv.recoilPitch);
    return out;
}

[[nodiscard]] inline std::optional<BitTitanPrivateProjection> decode_bittitan_private(std::span<const std::byte> b) {
    if (b.size() != 28) return std::nullopt;
    const auto aid = wire_detail::get_u64(b, 0);
    const auto ammo = wire_detail::get_u32(b, 8);
    const auto cap = wire_detail::get_u32(b, 12);
    const auto cd = wire_detail::get_u32(b, 16);
    const auto rel = wire_detail::get_u32(b, 20);
    const auto rec = wire_detail::get_f32(b, 24);
    if (!aid || !ammo || !cap || !cd || !rel || !rec) return std::nullopt;
    return BitTitanPrivateProjection{*aid, *ammo, *cap, *cd, *rel, *rec};
}

// Authoritative BitTitan 0.5.0 60 Hz pilot co-op host backed by the REAL test deck
// Arena, REAL bittitan::Game, REAL per-pilot CharacterMotor, and REAL defenders_.
class BitTitanPilotCoopHost {
  public:
    explicit BitTitanPilotCoopHost(birch::net::SchedulerConfig cfg = {})
        : scheduler_(birch::net::VisitId{10, 1}, with_60hz_divisor(cfg)),
          arena_(),
          game_(arena_, Chassis::pilot) {
        game_.keep_single_defender_for_coop();
        register_rules();
    }

    [[nodiscard]] birch::net::SessionScheduler &scheduler() noexcept { return scheduler_; }
    [[nodiscard]] const Game &game() const noexcept { return game_; }

    [[nodiscard]] birch::net::GuestInvite issue_match_invite(std::uint32_t maxUses = 2,
                                                             birch::GrowthTick ttl = 3600) {
        return scheduler_.issue_invite(maxUses, ttl);
    }

    [[nodiscard]] birch::net::AdmitOutcome join_pilot(std::uint64_t inviteToken, const std::string &displayName,
                                                      std::optional<birch::Vec3> spawnFeet = {}) {
        const std::uint64_t actorId = nextActorId_++;
        const auto adm = scheduler_.admit_guest(inviteToken, displayName, actorId);
        if (adm.status == birch::net::AdmitStatus::admitted && adm.grant) {
            // Default spawn positions on the real test deck loading apron near the defender.
            const auto *def = game_.primary_defender();
            const birch::Vec3 defaultPos =
                actorId == 1 ? birch::Vec3{-14.0F, 0.2F, 14.0F}
                             : (def ? birch::Vec3{def->feet.x, def->feet.y, def->feet.z + 10.0F}
                                    : birch::Vec3{0.0F, 0.2F, 14.0F});
            (void)game_.spawn_coop_pilot(actorId, spawnFeet.value_or(defaultPos));
            actorSessions_.emplace(actorId, adm.grant->session);
        }
        return adm;
    }

    [[nodiscard]] std::vector<birch::net::GameCommandReceipt> step_host_tick() {
        return scheduler_.step_host_tick([this](birch::GrowthTick) { game_.step_coop_60hz(); });
    }

    [[nodiscard]] BitTitanPublicProjection project_public() const {
        BitTitanPublicProjection out;
        out.snapshotRevision = scheduler_.snapshot_revision();
        out.simulationTick = scheduler_.simulation_tick();
        out.visit = scheduler_.visit();
        if (const auto *def = game_.primary_defender()) {
            out.defenderHp = def->health;
            out.defenderFeet = def->feet;
            out.defenderAlive = def->health > 0.F;
        }
        for (const auto &[aid, sid] : actorSessions_) {
            const auto lc = scheduler_.session_lifecycle(sid);
            if (!lc || *lc == birch::net::SessionLifecycle::detached)
                continue;
            if (const auto *p = game_.coop_pilot(aid))
                out.pilots.push_back({aid, p->feet, p->yaw, p->pitch, p->alive, p->menuOpen});
        }
        return out;
    }

    [[nodiscard]] std::optional<BitTitanPrivateProjection> project_private(birch::net::SessionId session) const {
        const auto aid = scheduler_.session_actor(session);
        if (!aid) return std::nullopt;
        const auto *p = game_.coop_pilot(*aid);
        if (!p) return std::nullopt;
        return BitTitanPrivateProjection{*aid,
                                         static_cast<std::uint32_t>(p->ammo),
                                         kPilotArMagSize,
                                         static_cast<std::uint32_t>(p->fireCooldown),
                                         static_cast<std::uint32_t>(p->reloadTicks),
                                         p->recoilPitch};
    }

    [[nodiscard]] birch::net::GameSnapshotWire build_wire_snapshot(birch::net::SessionId session) const {
        const auto pub = project_public();
        const auto priv = project_private(session);
        return {
            scheduler_.snapshot_revision(),
            scheduler_.session_visit(session).value_or(scheduler_.visit()),
            encode_bittitan_public(pub),
            priv ? encode_bittitan_private(*priv) : std::vector<std::byte>{},
        };
    }

  private:
    static birch::net::SchedulerConfig with_60hz_divisor(birch::net::SchedulerConfig cfg) noexcept {
        cfg.tickDivisor = 2; // 60 Hz BitTitan simulation driven from 120 Hz host scheduler.
        return cfg;
    }

    void register_rules() {
        using namespace birch::net;

        scheduler_.register_command<PilotMovePayload>(
            static_cast<std::uint16_t>(PilotCommand::move_input), ProjectionAudience::public_world,
            decode_pilot_move,
            [this](const GameCommandContext &ctx, const PilotMovePayload &m) -> GameCommandOutcome {
                if (!game_.set_coop_pilot_input(ctx.actorId, m.forward, m.right, m.yaw, m.pitch, m.menuOpen))
                    return {CommandStatus::rejected_actor_ineligible, 0, "pilot_ineligible",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, ctx.actorId, "move_applied", ProjectionAudience::public_world};
            });

        scheduler_.register_command<PilotFirePayload>(
            static_cast<std::uint16_t>(PilotCommand::fire_ar), ProjectionAudience::public_world,
            decode_pilot_fire,
            [this](const GameCommandContext &ctx, const PilotFirePayload &f) -> GameCommandOutcome {
                switch (game_.fire_coop_pilot_ar(ctx.actorId, f.aimDir)) {
                case CoopShotOutcome::rejected:
                    return {CommandStatus::rejected_actor_ineligible, 0, "weapon_not_ready",
                            ProjectionAudience::omitted};
                case CoopShotOutcome::hit_cover:
                    return {CommandStatus::committed, 0, "hit_cover", ProjectionAudience::public_world};
                case CoopShotOutcome::hit_defender:
                    return {CommandStatus::committed, 1, "hit_defender", ProjectionAudience::public_world};
                case CoopShotOutcome::defender_defeated:
                    return {CommandStatus::committed, 1, "defender_defeated", ProjectionAudience::public_world};
                case CoopShotOutcome::miss:
                    return {CommandStatus::committed, 0, "miss", ProjectionAudience::public_world};
                }
                return {CommandStatus::rejected_unknown_command, 0, {}, ProjectionAudience::omitted};
            });

        scheduler_.register_command<PilotReloadPayload>(
            static_cast<std::uint16_t>(PilotCommand::reload_ar), ProjectionAudience::owner_private,
            decode_pilot_reload,
            [this](const GameCommandContext &ctx, const PilotReloadPayload &) -> GameCommandOutcome {
                if (!game_.reload_coop_pilot_ar(ctx.actorId))
                    return {CommandStatus::rejected_actor_ineligible, 0, "reload_rejected",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, ctx.actorId, "reloading", ProjectionAudience::owner_private};
            });
    }

    birch::net::SessionScheduler scheduler_;
    Arena arena_;
    Game game_;
    std::uint64_t nextActorId_{1};
    std::map<std::uint64_t, birch::net::SessionId> actorSessions_{};
};

} // namespace bittitan
