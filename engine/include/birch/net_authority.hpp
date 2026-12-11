#pragma once

#include "birch/world_play.hpp"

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

inline constexpr std::uint16_t kNetProtocolVersion = 1;
inline constexpr std::size_t kMaxCommandPayloadBytes = 256;
inline constexpr std::size_t kDefaultMaxQueuedPerPeer = 32;
inline constexpr std::size_t kDefaultMaxQueuedTotal = 128;
inline constexpr std::size_t kDefaultMaxCommandsPerTick = 64;
inline constexpr std::size_t kDefaultReceiptCachePerPeer = 64;
inline constexpr std::size_t kMetricSampleCapacity = 1024;

struct SessionId {
    std::uint64_t value{};
    constexpr auto operator<=>(const SessionId &) const = default;
    constexpr explicit operator bool() const noexcept { return value != 0; }
};

struct NetEntityId {
    std::uint64_t value{};
    constexpr auto operator<=>(const NetEntityId &) const = default;
    constexpr explicit operator bool() const noexcept { return value != 0; }
};

struct CommandRequestId {
    std::uint64_t value{};
    constexpr auto operator<=>(const CommandRequestId &) const = default;
    constexpr explicit operator bool() const noexcept { return value != 0; }
};

struct VisitId {
    std::uint64_t instance{};
    std::uint64_t incarnation{};
    constexpr auto operator<=>(const VisitId &) const = default;
    constexpr explicit operator bool() const noexcept { return instance != 0 && incarnation != 0; }
};

enum class CommandKind : std::uint16_t {
    none = 0,
    pickup = 1,
};

enum class ProjectionAudience : std::uint8_t {
    omitted = 0, // Default: never replicated unless explicitly declared.
    public_world = 1,
    owner_private = 2,
};

enum class AdmissionStatus : std::uint8_t {
    admitted = 0,
    queued_next_tick = 1,
    replayed_receipt = 2,
    rejected_invalid = 3,
    rejected_overload = 4,
    rejected_payload_mismatch = 5,
    expired_resync_required = 6,
};

enum class CommandStatus : std::uint8_t {
    committed = 0,
    rejected_world_not_ready = 1,
    rejected_wrong_visit = 2,
    rejected_actor_ineligible = 3,
    rejected_target_missing = 4,
    rejected_already_owned = 5,
    rejected_out_of_range = 6,
    rejected_unloaded_target = 7,
    rejected_invalid_payload = 8,
    rejected_unknown_command = 9,
    rejected_payload_mismatch = 10,
    expired_resync_required = 11,
};

struct CommandReceipt {
    SessionId session{};
    CommandRequestId requestId{};
    CommandKind kind{CommandKind::none};
    VisitId visit{};
    GrowthTick committedTick{};
    CommandStatus status{CommandStatus::rejected_unknown_command};
    NetEntityId target{};
    std::string itemId{};
    bool replayed{};
};

struct AdmissionResult {
    AdmissionStatus status{AdmissionStatus::rejected_invalid};
    std::optional<CommandReceipt> immediateReceipt{};
};

struct ClientCommandEnvelope {
    CommandKind kind{CommandKind::none};
    CommandRequestId requestId{};
    VisitId visit{};
    std::vector<std::byte> payload{};
};

// Explicit server-bound execution context. Clients never supply actor handles.
struct HostCommandContext {
    SessionId session{};
    EntityHandle actor{};
    NetEntityId actorNetId{};
    VisitId visit{};
    GrowthTick tick{};
    WorldPlay &world;
    std::function<std::optional<EntityHandle>(NetEntityId)> resolve_entity;
};

struct CommandHandlerResult {
    CommandStatus status{CommandStatus::rejected_unknown_command};
    NetEntityId target{};
    std::string itemId{};
    ProjectionAudience mutationAudience{ProjectionAudience::omitted};
};

struct PickupPayload {
    NetEntityId target{};
};

[[nodiscard]] std::vector<std::byte> encode_pickup_payload(const PickupPayload &payload);
[[nodiscard]] std::optional<PickupPayload> decode_pickup_payload(std::span<const std::byte> bytes);

struct PublicWorldItemState {
    NetEntityId netId{};
    std::string itemId{};
    Vec3 position{};
};

struct PrivateOwnedItemState {
    NetEntityId netId{};
    std::string itemId{};
};

struct PublicWorldProjection {
    GrowthTick tick{};
    VisitId visit{};
    std::vector<PublicWorldItemState> worldItems{};
};

struct PrivateActorProjection {
    GrowthTick tick{};
    VisitId visit{};
    SessionId session{};
    NetEntityId actorNetId{};
    std::vector<PrivateOwnedItemState> ownedItems{};
};

struct JoinSnapshot {
    PublicWorldProjection publicState{};
    PrivateActorProjection privateState{};
};

struct AuthorityConfig {
    std::uint64_t tieBreakSeed{0};
    std::size_t maxQueuedPerPeer{kDefaultMaxQueuedPerPeer};
    std::size_t maxQueuedTotal{kDefaultMaxQueuedTotal};
    std::size_t maxCommandsPerTick{kDefaultMaxCommandsPerTick};
    std::size_t receiptCachePerPeer{kDefaultReceiptCachePerPeer};
};

struct AuthorityMetricsSnapshot {
    std::uint64_t ticksProcessed{};
    std::uint64_t commandsAdmitted{};
    std::uint64_t commandsCommitted{};
    std::uint64_t commandsRejected{};
    std::uint64_t receiptsReplayed{};
    std::uint64_t overloadRejections{};
    std::uint64_t expiredRejections{};
    std::uint64_t oldestQueueAgeTicks{};
    double p95TickMicros{};
    double p99TickMicros{};
    double p95ConfirmMicros{};
    double p99ConfirmMicros{};
};

class AuthoritativeHost {
  public:
    using RawCommandHandler =
        std::function<CommandHandlerResult(const HostCommandContext &, std::span<const std::byte>)>;

    explicit AuthoritativeHost(WorldPlay &world, VisitId initialVisit, AuthorityConfig config = {});

    [[nodiscard]] WorldPlay &world() noexcept { return world_; }
    [[nodiscard]] const WorldPlay &world() const noexcept { return world_; }
    [[nodiscard]] VisitId visit() const noexcept { return visit_; }
    void set_visit(VisitId nextVisit) noexcept { visit_ = nextVisit; }

    // Typed command registration seam. Decodes explicit bounded bytes and invokes
    // the authoritative handler with server-bound context separate from payload.
    template <typename Payload, typename Decoder, typename Handler>
    bool host_command(CommandKind kind, ProjectionAudience defaultAudience, Decoder decoder, Handler handler) {
        if (kind == CommandKind::none)
            return false;
        return register_raw_command(
            kind, defaultAudience,
            [dec = std::move(decoder), fn = std::move(handler), defaultAudience](
                const HostCommandContext &ctx, std::span<const std::byte> bytes) -> CommandHandlerResult {
                const auto parsed = dec(bytes);
                if (!parsed)
                    return {CommandStatus::rejected_invalid_payload, {}, {}, ProjectionAudience::omitted};
                auto out = fn(ctx, *parsed);
                if (out.mutationAudience == ProjectionAudience::omitted)
                    out.mutationAudience = defaultAudience;
                return out;
            });
    }

    // Bind a local EntityHandle to a stable NetEntityId (idempotent per live handle).
    [[nodiscard]] NetEntityId track_entity(EntityHandle handle);
    [[nodiscard]] std::optional<EntityHandle> resolve_entity(NetEntityId netId) const noexcept;
    [[nodiscard]] std::optional<NetEntityId> net_id_of(EntityHandle handle) const noexcept;

    // Bind a client session to an authoritative actor and visit on the host.
    [[nodiscard]] std::optional<SessionId> attach_session(EntityHandle actor, std::optional<VisitId> visit = {});
    bool detach_session(SessionId session);
    bool set_session_visit(SessionId session, VisitId visit);
    [[nodiscard]] std::optional<EntityHandle> session_actor(SessionId session) const noexcept;
    [[nodiscard]] std::optional<VisitId> session_visit(SessionId session) const noexcept;

    // Submit a complete client command envelope for a server-bound session.
    [[nodiscard]] AdmissionResult submit(SessionId session, ClientCommandEnvelope envelope);

    // Advance one authoritative host tick: drain bounded eligible commands using
    // per-peer FIFO and rotating cross-peer fairness, commit against WorldPlay,
    // record receipts, and advance WorldPlay::tick().
    [[nodiscard]] std::vector<CommandReceipt> step_tick(
        MotorInput playerInput = {}, std::optional<Vec3> playerUse = {});

    // Explicit audience projections (default omitted unless declared here).
    [[nodiscard]] PublicWorldProjection project_public() const;
    [[nodiscard]] std::optional<PrivateActorProjection> project_private(SessionId session) const;
    [[nodiscard]] std::optional<JoinSnapshot> build_join_snapshot(SessionId session) const;

    [[nodiscard]] AuthorityMetricsSnapshot metrics() const;
    [[nodiscard]] std::size_t queued_command_count() const noexcept { return totalQueued_; }

  private:
    struct RegisteredCommand {
        ProjectionAudience audience{ProjectionAudience::omitted};
        RawCommandHandler handler;
    };

    struct QueuedCommand {
        ClientCommandEnvelope envelope;
        GrowthTick arrivalTick{};
        std::chrono::steady_clock::time_point arrivalTime{};
    };

    struct CachedReceipt {
        CommandKind kind{CommandKind::none};
        std::vector<std::byte> payload;
        CommandReceipt receipt;
    };

    struct SessionState {
        SessionId id{};
        EntityHandle actor{};
        NetEntityId actorNetId{};
        VisitId visit{};
        std::deque<QueuedCommand> inbox{};
        std::deque<CommandRequestId> receiptOrder{};
        std::unordered_map<std::uint64_t, CachedReceipt> receipts{};
        std::uint64_t retiredThrough{0};
    };

    bool register_raw_command(CommandKind kind, ProjectionAudience audience, RawCommandHandler handler);
    void cache_receipt(SessionState &state, const ClientCommandEnvelope &env, const CommandReceipt &receipt);
    void record_sample(std::vector<double> &ring, std::size_t &cursor, double value);

    WorldPlay &world_;
    VisitId visit_{};
    AuthorityConfig config_{};
    std::uint64_t nextNetId_{1};
    std::uint64_t nextSessionId_{1};
    std::map<NetEntityId, EntityHandle> netToLocal_{};
    std::map<EntityHandle, NetEntityId> localToNet_{};
    std::map<CommandKind, RegisteredCommand> commands_{};
    std::map<SessionId, SessionState> sessions_{};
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

// Registers the real Birch WorldPlay::take_world_item pickup rule onto an AuthoritativeHost.
bool register_birch_pickup_command(AuthoritativeHost &host);

} // namespace birch::net
