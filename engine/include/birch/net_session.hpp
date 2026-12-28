#pragma once

#include "birch/net_authority.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace birch::net {

enum class AdmitStatus : std::uint8_t {
    admitted = 0,
    rejected_invalid_invite = 1,
    rejected_expired_invite = 2,
    rejected_invite_exhausted = 3,
    rejected_session_full = 4,
};

enum class ResumeStatus : std::uint8_t {
    resumed = 0,
    rejected_unknown_session = 1,
    rejected_unauthorized = 2,
    rejected_expired_grace = 3,
    rejected_permanently_detached = 4,
};

enum class SessionLifecycle : std::uint8_t {
    connected = 0,
    disconnected_grace = 1,
    detached = 2,
};

struct GuestInvite {
    std::uint64_t token{};
    GrowthTick expiresAtTick{};
    std::uint32_t maxUses{1};
    std::uint32_t uses{0};
};

struct ResumeProof {
    SessionId session{};
    std::uint64_t token{};
    std::uint64_t controlGeneration{};
    GrowthTick expiresAtTick{};
};

struct ControlGrant {
    SessionId session{};
    std::uint64_t actorId{};
    std::uint64_t controlGeneration{};
    VisitId visit{};
    std::uint64_t snapshotRevision{};
    std::string displayName{}; // Cosmetic only; never grants authority.
    ResumeProof resumeProof{};
};

struct AdmitOutcome {
    AdmitStatus status{AdmitStatus::rejected_invalid_invite};
    std::optional<ControlGrant> grant{};
};

struct ResumeOutcome {
    ResumeStatus status{ResumeStatus::rejected_unknown_session};
    std::optional<ControlGrant> grant{};
};

struct GameCommandEnvelope {
    std::uint16_t commandType{};
    CommandRequestId requestId{};
    std::uint64_t controlGeneration{};
    VisitId visit{};
    std::vector<std::byte> payload{};
};

struct GameCommandContext {
    SessionId session{};
    std::uint64_t actorId{};
    std::uint64_t controlGeneration{};
    VisitId visit{};
    GrowthTick simulationTick{};
};

struct GameCommandOutcome {
    CommandStatus status{CommandStatus::rejected_unknown_command};
    std::uint64_t targetId{};
    std::string detail{};
    ProjectionAudience audience{ProjectionAudience::omitted};
};

struct GameCommandReceipt {
    SessionId session{};
    CommandRequestId requestId{};
    std::uint16_t commandType{};
    std::uint64_t controlGeneration{};
    VisitId visit{};
    GrowthTick committedTick{};
    std::uint64_t snapshotRevision{};
    CommandStatus status{CommandStatus::rejected_unknown_command};
    std::uint64_t targetId{};
    std::string detail{};
    bool replayed{};
};

struct GameAdmissionResult {
    AdmissionStatus status{AdmissionStatus::rejected_invalid};
    std::optional<GameCommandReceipt> immediateReceipt{};
};

// Group IDs and SessionIds belong to one live scheduler. Neither identifies an
// account or authorizes a request. Only the game decides which actions to allow.
struct GroupId {
    std::uint64_t value{};
    constexpr auto operator<=>(const GroupId &) const = default;
    constexpr explicit operator bool() const noexcept { return value != 0; }
};

inline constexpr std::size_t kMaxGroups = 32;
inline constexpr std::size_t kMaxGroupMembers = 32;
enum class GroupVisibility : std::uint8_t { server_only, members, room };
enum class GroupResult { changed, unchanged, disabled, unknown_group, unknown_session, full, invalid_visibility };
enum class GroupChangeKind { added, removed, disbanded, detached };

struct GroupChange {
    GroupId group{};
    SessionId session{};
    GroupChangeKind kind{};
    bool operator==(const GroupChange &) const = default;
};

struct GroupRoster {
    GroupId id{};
    GroupVisibility visibility{};
    std::vector<SessionId> members{}; // Sorted, unique, includes reconnect grace.
    bool operator==(const GroupRoster &) const = default;
};

struct GroupSnapshot {
    SessionId viewer{};
    std::uint64_t controlGeneration{};
    std::uint64_t revision{}; // Independent per viewer, zero until first publication.
    std::vector<GroupRoster> rosters{}; // Full replacement, including an empty list.
    bool operator==(const GroupSnapshot &) const = default;
};

struct SchedulerConfig {
    std::uint64_t tieBreakSeed{0};
    std::uint32_t tickDivisor{1}; // 1 = 120 Hz (WorldPlay), 2 = 60 Hz (BitTitan) when driven at 120 Hz.
    std::size_t maxSessions{8};
    std::size_t maxQueuedPerPeer{kDefaultMaxQueuedPerPeer};
    std::size_t maxQueuedTotal{kDefaultMaxQueuedTotal};
    std::size_t maxCommandsPerTick{kDefaultMaxCommandsPerTick};
    std::size_t receiptCachePerPeer{kDefaultReceiptCachePerPeer};
    GrowthTick defaultGraceTicks{600}; // 5s at 120 Hz / 10s at 60 Hz.
    // Multi-instance games keep each session's visit authoritative. By default
    // the host's global visit also invalidates commands during world changes.
    bool independentVisits{};
    bool enableGroups{};
    // Synchronous, owner-thread notification after commit. Observers may read
    // state and queue future game intent, but must not mutate or throw.
    std::function<void(GroupChange)> onGroupChange{};
};

// Shared single-writer session admission, rotating-resume reconnect, bounded
// command/receipt scheduler, and revisioned baseline tracker. Works with both
// 120 Hz WorldPlay games (Dangerous Cavern) and 60 Hz game-owned simulations
// (BitTitan) without adapting game loops to WorldPlay.
class SessionScheduler {
  public:
    using RawHandler = std::function<GameCommandOutcome(const GameCommandContext &, std::span<const std::byte>)>;
    using StepCallback = std::function<void(GrowthTick simulationTick)>;

    explicit SessionScheduler(VisitId initialVisit, SchedulerConfig config = {});

    [[nodiscard]] VisitId visit() const noexcept { return visit_; }
    void set_visit(VisitId nextVisit) noexcept { visit_ = nextVisit; ++snapshotRevision_; }
    [[nodiscard]] GrowthTick host_tick() const noexcept { return hostTick_; }
    [[nodiscard]] GrowthTick simulation_tick() const noexcept { return simTick_; }
    [[nodiscard]] std::uint64_t snapshot_revision() const noexcept { return snapshotRevision_; }
    // Owner-side changes outside a committed command also need publication.
    void mark_snapshot_dirty() noexcept { ++snapshotRevision_; }

    // Typed command registration seam (same contract as AuthoritativeHost::host_command).
    template <typename Payload, typename Decoder, typename Handler>
    bool register_command(std::uint16_t commandType, ProjectionAudience defaultAudience,
                          Decoder decoder, Handler handler) {
        if (commandType == 0)
            return false;
        return register_raw_command(
            commandType, defaultAudience,
            [dec = std::move(decoder), fn = std::move(handler), defaultAudience](
                const GameCommandContext &ctx, std::span<const std::byte> bytes) -> GameCommandOutcome {
                const auto parsed = dec(bytes);
                if (!parsed)
                    return {CommandStatus::rejected_invalid_payload, 0, {}, ProjectionAudience::omitted};
                auto out = fn(ctx, *parsed);
                if (out.audience == ProjectionAudience::omitted)
                    out.audience = defaultAudience;
                return out;
            });
    }

    // Package B: private guest invite proof & separate rotating resume proof.
    [[nodiscard]] GuestInvite issue_invite(std::uint32_t maxUses = 1, GrowthTick ttlTicks = 3600);
    // Admission owns use counts and expiry. A host can bound outstanding
    // invitations and seal its room without keeping another copy of the proofs.
    [[nodiscard]] std::size_t outstanding_invites() const noexcept { return invites_.size(); }
    void revoke_all_invites() noexcept { invites_.clear(); }
    // Explicit withdrawal when an external authority retires the proof.
    [[nodiscard]] bool revoke_invite(std::uint64_t token);
    [[nodiscard]] AdmitOutcome admit_guest(std::uint64_t inviteToken, std::string displayName,
                                           std::uint64_t actorId, std::optional<VisitId> visit = {});
    bool mark_disconnected(SessionId session, std::optional<GrowthTick> graceTicks = {});
    bool detach_permanent(SessionId session);
    [[nodiscard]] ResumeOutcome resume_session(SessionId session, std::uint64_t resumeToken);
    std::size_t expire_disconnected_sessions();

    bool set_session_visit(SessionId session, VisitId visit);
    [[nodiscard]] std::optional<SessionLifecycle> session_lifecycle(SessionId session) const noexcept;
    [[nodiscard]] std::optional<std::uint64_t> session_actor(SessionId session) const noexcept;
    [[nodiscard]] std::optional<std::uint64_t> session_control_generation(SessionId session) const noexcept;
    [[nodiscard]] std::optional<VisitId> session_visit(SessionId session) const noexcept;

    // Call these owner-side operations from validated game command handlers or
    // a simulation step. Empty groups live until explicitly disbanded.
    [[nodiscard]] bool groups_enabled() const noexcept { return config_.enableGroups; }
    // Returns an empty ID if disabled, full, or given an invalid audience.
    [[nodiscard]] GroupId create_group(GroupVisibility visibility = GroupVisibility::server_only);
    [[nodiscard]] GroupResult disband_group(GroupId id);
    [[nodiscard]] GroupResult set_group_visibility(GroupId id, GroupVisibility visibility);
    [[nodiscard]] GroupResult add_group_member(GroupId id, SessionId member);
    [[nodiscard]] GroupResult remove_group_member(GroupId id, SessionId member);
    [[nodiscard]] std::optional<GroupRoster> group_roster(GroupId id) const;
    [[nodiscard]] std::vector<GroupId> memberships(SessionId member) const;
    [[nodiscard]] std::uint64_t group_revision(SessionId viewer) const noexcept;
    [[nodiscard]] std::optional<GroupSnapshot> group_snapshot(SessionId viewer) const;

    // Submit a command from an active controller.
    [[nodiscard]] GameAdmissionResult submit(SessionId session, GameCommandEnvelope envelope);

    // Advance one host tick. When (hostTick % tickDivisor == 0), drains bounded
    // commands in fair rotating order + per-peer FIFO and invokes stepSim(simTick) ONCE.
    [[nodiscard]] std::vector<GameCommandReceipt> step_host_tick(const StepCallback &stepSim = {});

    [[nodiscard]] AuthorityMetricsSnapshot metrics() const;

  private:
    struct RegisteredCommand {
        ProjectionAudience audience{ProjectionAudience::omitted};
        RawHandler handler;
    };

    struct QueuedCommand {
        GameCommandEnvelope envelope;
        GrowthTick arrivalTick{};
        std::chrono::steady_clock::time_point arrivalTime{};
    };

    struct CachedReceipt {
        std::uint16_t commandType{};
        std::vector<std::byte> payload;
        GameCommandReceipt receipt;
    };

    struct SessionEntry {
        SessionId id{};
        std::uint64_t actorId{};
        std::uint64_t controlGeneration{1};
        VisitId visit{};
        std::string displayName{};
        SessionLifecycle lifecycle{SessionLifecycle::connected};
        std::uint64_t activeResumeToken{};
        GrowthTick graceExpiresAtTick{};
        std::deque<QueuedCommand> inbox{};
        std::deque<CommandRequestId> receiptOrder{};
        std::unordered_map<std::uint64_t, CachedReceipt> receipts{};
        std::uint64_t retiredThrough{0};
        std::uint64_t groupRevision{1};
    };

    bool register_raw_command(std::uint16_t commandType, ProjectionAudience audience, RawHandler handler);
    [[nodiscard]] std::uint64_t next_token() const;
    void dirty_group(const GroupRoster &roster, SessionId removed = {});
    void remove_member(GroupRoster &roster, SessionId member, GroupChangeKind kind);
    void retire_invite(std::uint64_t token, AdmitStatus reason);
    static constexpr std::size_t retiredHistoryLimit = 128;
    void cache_receipt(SessionEntry &state, const GameCommandEnvelope &env, const GameCommandReceipt &receipt);
    void record_sample(std::vector<double> &ring, std::size_t &cursor, double value);

    VisitId visit_{};
    SchedulerConfig config_{};
    GrowthTick hostTick_{0};
    GrowthTick simTick_{0};
    std::uint64_t snapshotRevision_{1};
    std::uint64_t nextSessionId_{1};
    std::map<std::uint64_t, GuestInvite> invites_{};
    std::deque<std::pair<std::uint64_t, AdmitStatus>> retiredInvites_{};
    std::map<std::uint16_t, RegisteredCommand> commands_{};
    std::map<SessionId, SessionEntry> sessions_{};
    std::map<GroupId, GroupRoster> groups_{};
    std::deque<SessionId> retiredSessions_{};
    std::vector<SessionId> sessionOrder_{};
    std::size_t totalQueued_{0};

    std::uint64_t ticksProcessed_{0};
    std::uint64_t commandsAdmitted_{0};
    std::uint64_t commandsCommitted_{0};
    std::uint64_t commandsRejected_{0};
    std::uint64_t receiptsReplayed_{0};
    std::uint64_t overloadRejections_{0};
    std::uint64_t expiredRejections_{0};
    std::uint64_t oldestQueueAgeTicks_{0};
    std::vector<double> tickMicrosSamples_{};
    std::size_t tickSampleCursor_{0};
    std::vector<double> confirmMicrosSamples_{};
    std::size_t confirmSampleCursor_{0};
};

} // namespace birch::net
