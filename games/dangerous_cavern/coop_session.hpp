#pragma once

#include "birch/net_session.hpp"
#include "dungeon_rewards.hpp"
#include "../shared/identity/identity_provider.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace dangerous_cavern {

enum class CoopZone : std::uint8_t {
    birch_brook = 1,
    wrens_shelf = 2,
};

enum class CoopCommand : std::uint16_t {
    attack_guardian = 101,
    open_chest = 102,
    claim_chest_bonus = 103,
    opt_in_travel = 104,
};

struct AttackPayload {
    std::uint32_t damageTenths{}; // Fixed-point tenths of damage for deterministic wire encoding.
};

struct ChestPayload {
    std::uint8_t room{};
};

struct TravelPayload {
    CoopZone destination{CoopZone::birch_brook};
};

[[nodiscard]] inline std::vector<std::byte> encode_attack_payload(float damage) {
    const auto tenths = static_cast<std::uint32_t>(std::max(0.F, damage) * 10.F + 0.5F);
    std::vector<std::byte> out(4);
    for (int i = 0; i < 4; ++i)
        out[i] = static_cast<std::byte>((tenths >> (i * 8)) & 0xFFU);
    return out;
}

[[nodiscard]] inline std::optional<AttackPayload> decode_attack_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 4)
        return std::nullopt;
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i)
        v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[i])) << (i * 8);
    if (v == 0 || v > 10000U)
        return std::nullopt;
    return AttackPayload{v};
}

[[nodiscard]] inline std::vector<std::byte> encode_chest_payload(std::uint8_t room) {
    return {static_cast<std::byte>(room)};
}

[[nodiscard]] inline std::optional<ChestPayload> decode_chest_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 1)
        return std::nullopt;
    return ChestPayload{std::to_integer<std::uint8_t>(bytes[0])};
}

[[nodiscard]] inline std::vector<std::byte> encode_travel_payload(CoopZone dest) {
    return {static_cast<std::byte>(static_cast<std::uint8_t>(dest))};
}

[[nodiscard]] inline std::optional<TravelPayload> decode_travel_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 1)
        return std::nullopt;
    const auto raw = std::to_integer<std::uint8_t>(bytes[0]);
    if (raw != static_cast<std::uint8_t>(CoopZone::birch_brook) &&
        raw != static_cast<std::uint8_t>(CoopZone::wrens_shelf))
        return std::nullopt;
    return TravelPayload{static_cast<CoopZone>(raw)};
}

struct CoopPublicMember {
    std::uint64_t actorId{};
    std::string displayName{};
    bool alive{true};
    bool optedInTravel{false};
};

// Instance-public state: room clear, guardian state, chest/key state, visible party status.
// NEVER contains exact inventory, resources, XP, or other peers' private receipts.
struct CavernPublicProjection {
    std::uint64_t snapshotRevision{};
    birch::net::VisitId visit{};
    CoopZone zone{CoopZone::birch_brook};
    float guardianHp{};
    float guardianMaxHp{};
    bool guardianAlive{};
    std::uint64_t guardianTargetActorId{};
    bool roomClear{};
    bool chestOpened{};
    bool chestClaimed{};
    std::size_t partyKeys{};
    std::optional<DungeonWeapon> visibleBonusWeapon{};
    std::vector<CoopPublicMember> party{};
};

// Strictly owner-only private state.
struct CavernPrivateProjection {
    std::uint64_t snapshotRevision{};
    birch::net::VisitId visit{};
    birch::net::SessionId session{};
    std::uint64_t actorId{};
    float hp{};
    float maxHp{};
    float xp{};
    std::size_t bagCapacity{};
    std::vector<std::string> bagItems{};
};

// Authoritative Dangerous Cavern 0.2.0 two-player co-op session backed by
// birch::net::SessionScheduler (120 Hz single-writer) and DungeonRewards.
class CavernCoopSession {
  public:
    explicit CavernCoopSession(std::uint64_t rewardSeed, float guardianMaxHp = 60.F,
                               birch::net::SchedulerConfig cfg = {})
        : scheduler_(birch::net::VisitId{static_cast<std::uint64_t>(CoopZone::birch_brook), 1}, cfg),
          rewards_(rewardSeed),
          guardianHp_(guardianMaxHp),
          guardianMaxHp_(guardianMaxHp) {
        register_rules();
    }

    [[nodiscard]] birch::net::SessionScheduler &scheduler() noexcept { return scheduler_; }
    [[nodiscard]] const birch::net::SessionScheduler &scheduler() const noexcept { return scheduler_; }
    [[nodiscard]] CoopZone zone() const noexcept { return zone_; }

    // Controls simulated destination preparation readiness (e.g. collision/column staging).
    void set_destination_ready(CoopZone z, bool ready) { destinationReady_[z] = ready; }

    [[nodiscard]] birch::net::GuestInvite issue_party_invite(std::uint32_t maxUses = 2,
                                                             birch::GrowthTick ttl = 3600) {
        return scheduler_.issue_invite(maxUses, ttl);
    }

    [[nodiscard]] birch::net::AdmitOutcome join_party(std::uint64_t inviteToken,
                                                      const birch::identity::AuthenticatedIdentity &id,
                                                      std::size_t bagCapacity = 4) {
        const std::uint64_t actorId = nextActorId_++;
        const auto adm = scheduler_.admit_guest(inviteToken, id.displayName, actorId);
        if (adm.status == birch::net::AdmitStatus::admitted && adm.grant) {
            actors_.emplace(actorId, ActorState{actorId, adm.grant->session, id.displayName, 100.F, 100.F, 0.F,
                                                bagCapacity, {}, std::nullopt});
        }
        return adm;
    }

    bool set_actor_bag_capacity(std::uint64_t actorId, std::size_t cap) {
        const auto it = actors_.find(actorId);
        if (it == actors_.end())
            return false;
        it->second.bagCapacity = cap;
        return true;
    }

    [[nodiscard]] std::vector<birch::net::GameCommandReceipt> step_tick() {
        return scheduler_.step_host_tick([this](birch::GrowthTick) { update_guardian_target(); });
    }

    [[nodiscard]] CavernPublicProjection project_public() const {
        const auto *ch = rewards_.chest(0);
        CavernPublicProjection out;
        out.snapshotRevision = scheduler_.snapshot_revision();
        out.visit = scheduler_.visit();
        out.zone = zone_;
        out.guardianHp = guardianHp_;
        out.guardianMaxHp = guardianMaxHp_;
        out.guardianAlive = guardianHp_ > 0.F;
        out.guardianTargetActorId = guardianTargetActorId_;
        out.roomClear = ch && ch->clear;
        out.chestOpened = ch && ch->opened;
        out.chestClaimed = ch && ch->claimed;
        out.partyKeys = rewards_.key_count();
        if (ch && ch->opened && !ch->claimed)
            out.visibleBonusWeapon = ch->weapon;
        for (const auto &[aid, a] : actors_) {
            const auto lc = scheduler_.session_lifecycle(a.session);
            if (!lc || *lc == birch::net::SessionLifecycle::detached)
                continue;
            out.party.push_back({aid, a.displayName, a.hp > 0.F, a.travelVote.has_value()});
        }
        return out;
    }

    [[nodiscard]] std::optional<CavernPrivateProjection> project_private(birch::net::SessionId session) const {
        const auto aid = scheduler_.session_actor(session);
        if (!aid)
            return std::nullopt;
        const auto it = actors_.find(*aid);
        if (it == actors_.end())
            return std::nullopt;
        const auto &a = it->second;
        return CavernPrivateProjection{
            scheduler_.snapshot_revision(),
            scheduler_.session_visit(session).value_or(scheduler_.visit()),
            session,
            a.actorId,
            a.hp,
            a.maxHp,
            a.xp,
            a.bagCapacity,
            a.bagItems,
        };
    }

  private:
    struct ActorState {
        std::uint64_t actorId{};
        birch::net::SessionId session{};
        std::string displayName{};
        float hp{100.F};
        float maxHp{100.F};
        float xp{0.F};
        std::size_t bagCapacity{4};
        std::vector<std::string> bagItems{};
        std::optional<CoopZone> travelVote{};
    };

    void update_guardian_target() {
        if (zone_ != CoopZone::wrens_shelf || guardianHp_ <= 0.F) {
            guardianTargetActorId_ = 0;
            return;
        }
        for (const auto &[aid, a] : actors_) {
            const auto lc = scheduler_.session_lifecycle(a.session);
            if (lc && *lc == birch::net::SessionLifecycle::connected && a.hp > 0.F) {
                guardianTargetActorId_ = aid;
                return;
            }
        }
        guardianTargetActorId_ = 0;
    }

    void register_rules() {
        using namespace birch::net;

        // 1. Authoritative shared-encounter attack with overkill-clamped actor-attributed XP.
        scheduler_.register_command<AttackPayload>(
            static_cast<std::uint16_t>(CoopCommand::attack_guardian), ProjectionAudience::public_world,
            decode_attack_payload,
            [this](const GameCommandContext &ctx, const AttackPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F)
                    return {CommandStatus::rejected_actor_ineligible, 0, "actor_ineligible",
                            ProjectionAudience::omitted};
                if (zone_ != CoopZone::wrens_shelf || guardianHp_ <= 0.F)
                    return {CommandStatus::rejected_target_missing, 0, "no_live_guardian",
                            ProjectionAudience::omitted};
                const float requested = static_cast<float>(p.damageTenths) * 0.1F;
                const float applied = std::min(guardianHp_, requested);
                guardianHp_ -= applied;
                it->second.xp += applied; // Exact confirmed damage, overkill-clamped.
                if (guardianHp_ <= 0.F) {
                    guardianHp_ = 0.F;
                    (void)rewards_.clear(0);
                }
                return {CommandStatus::committed, 1, "damage_applied", ProjectionAudience::public_world};
            });

        // 2. Authoritative chest open (advances party key ONCE; leaves bonus unclaimed if bag full).
        scheduler_.register_command<ChestPayload>(
            static_cast<std::uint16_t>(CoopCommand::open_chest), ProjectionAudience::public_world,
            decode_chest_payload,
            [this](const GameCommandContext &ctx, const ChestPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F || zone_ != CoopZone::wrens_shelf)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "ineligible",
                            ProjectionAudience::omitted};
                if (!rewards_.open(p.room))
                    return {CommandStatus::rejected_already_owned, p.room, "chest_not_openable",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, p.room, "chest_opened_key_granted",
                        ProjectionAudience::public_world};
            });

        // 3. Authoritative bonus claim (does NOT consume bonus on full bag; single winner on contest).
        scheduler_.register_command<ChestPayload>(
            static_cast<std::uint16_t>(CoopCommand::claim_chest_bonus), ProjectionAudience::owner_private,
            decode_chest_payload,
            [this](const GameCommandContext &ctx, const ChestPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F || zone_ != CoopZone::wrens_shelf)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "ineligible",
                            ProjectionAudience::omitted};
                const auto *ch = rewards_.chest(p.room);
                if (!ch || !ch->opened || !ch->weapon)
                    return {CommandStatus::rejected_target_missing, p.room, "no_bonus_available",
                            ProjectionAudience::omitted};
                if (ch->claimed)
                    return {CommandStatus::rejected_already_owned, p.room, "already_claimed",
                            ProjectionAudience::omitted};
                std::string grantedId;
                const bool claimed = rewards_.claim(p.room, [&](DungeonWeapon w) {
                    if (it->second.bagItems.size() >= it->second.bagCapacity)
                        return false;
                    grantedId = std::string(dungeonWeaponIds[static_cast<std::size_t>(w)]);
                    it->second.bagItems.push_back(grantedId);
                    return true;
                });
                if (!claimed)
                    return {CommandStatus::rejected_actor_ineligible, p.room, "bag_full",
                            ProjectionAudience::omitted};
                return {CommandStatus::committed, p.room, grantedId, ProjectionAudience::owner_private};
            });

        // 4. Coordinated opt-in party travel with pre-commit readiness & preserved live run state.
        scheduler_.register_command<TravelPayload>(
            static_cast<std::uint16_t>(CoopCommand::opt_in_travel), ProjectionAudience::public_world,
            decode_travel_payload,
            [this](const GameCommandContext &ctx, const TravelPayload &p) -> GameCommandOutcome {
                auto it = actors_.find(ctx.actorId);
                if (it == actors_.end() || it->second.hp <= 0.F)
                    return {CommandStatus::rejected_actor_ineligible, 0, "ineligible",
                            ProjectionAudience::omitted};
                if (p.destination == zone_)
                    return {CommandStatus::rejected_invalid_payload, 0, "already_in_zone",
                            ProjectionAudience::omitted};
                it->second.travelVote = p.destination;

                // Check whether all connected party members opted into the same destination.
                std::size_t connectedCount = 0;
                std::size_t votedCount = 0;
                for (const auto &[_, a] : actors_) {
                    const auto lc = scheduler_.session_lifecycle(a.session);
                    if (lc && *lc == SessionLifecycle::connected) {
                        ++connectedCount;
                        if (a.travelVote == p.destination)
                            ++votedCount;
                    }
                }
                if (connectedCount == 0 || votedCount < connectedCount)
                    return {CommandStatus::committed, static_cast<std::uint64_t>(p.destination),
                            "travel_vote_recorded", ProjectionAudience::public_world};

                // Pre-commit readiness check: if destination is not ready, clear votes & keep source state!
                const bool ready = destinationReady_.contains(p.destination) ? destinationReady_.at(p.destination) : true;
                for (auto &[_, a] : actors_)
                    a.travelVote.reset();
                if (!ready)
                    return {CommandStatus::rejected_world_not_ready, static_cast<std::uint64_t>(p.destination),
                            "destination_not_ready", ProjectionAudience::omitted};

                // Commit party travel atomically: advance visit incarnation, preserve live run state!
                zone_ = p.destination;
                const VisitId nextVisit{static_cast<std::uint64_t>(zone_), scheduler_.visit().incarnation + 1};
                scheduler_.set_visit(nextVisit);
                for (const auto &[_, a] : actors_) {
                    const auto lc = scheduler_.session_lifecycle(a.session);
                    if (lc && *lc != SessionLifecycle::detached)
                        (void)scheduler_.set_session_visit(a.session, nextVisit);
                }
                return {CommandStatus::committed, static_cast<std::uint64_t>(zone_), "party_traveled",
                        ProjectionAudience::public_world};
            });
    }

    birch::net::SessionScheduler scheduler_;
    DungeonRewards rewards_;
    CoopZone zone_{CoopZone::birch_brook};
    float guardianHp_{60.F};
    float guardianMaxHp_{60.F};
    std::uint64_t guardianTargetActorId_{0};
    std::uint64_t nextActorId_{1};
    std::map<std::uint64_t, ActorState> actors_{};
    std::map<CoopZone, bool> destinationReady_{{CoopZone::birch_brook, true}, {CoopZone::wrens_shelf, true}};
};

} // namespace dangerous_cavern
