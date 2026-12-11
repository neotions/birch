#include "birch/net_authority.hpp"

#include <algorithm>
#include <cmath>

namespace birch::net {
namespace {

void append_u64_le(std::vector<std::byte> &out, std::uint64_t value) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((value >> (i * 8)) & 0xFFU));
}

std::optional<std::uint64_t> read_u64_le(std::span<const std::byte> bytes, std::size_t offset) noexcept {
    if (offset + 8 > bytes.size())
        return std::nullopt;
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
        value |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(bytes[offset + i])) << (i * 8);
    return value;
}

double percentile(const std::vector<double> &samples, double p) {
    if (samples.empty())
        return 0.0;
    auto sorted = samples;
    std::ranges::sort(sorted);
    const auto idx = static_cast<std::size_t>(
        std::clamp(std::ceil(p * static_cast<double>(sorted.size())) - 1.0, 0.0,
                   static_cast<double>(sorted.size() - 1)));
    return sorted[idx];
}

CommandStatus map_pickup_status(WorldItemPickupStatus status) noexcept {
    switch (status) {
    case WorldItemPickupStatus::committed: return CommandStatus::committed;
    case WorldItemPickupStatus::world_not_ready: return CommandStatus::rejected_world_not_ready;
    case WorldItemPickupStatus::actor_invalid:
    case WorldItemPickupStatus::actor_dead: return CommandStatus::rejected_actor_ineligible;
    case WorldItemPickupStatus::target_missing: return CommandStatus::rejected_target_missing;
    case WorldItemPickupStatus::already_owned: return CommandStatus::rejected_already_owned;
    case WorldItemPickupStatus::out_of_range: return CommandStatus::rejected_out_of_range;
    case WorldItemPickupStatus::unloaded_target: return CommandStatus::rejected_unloaded_target;
    }
    return CommandStatus::rejected_unknown_command;
}

} // namespace

std::vector<std::byte> encode_pickup_payload(const PickupPayload &payload) {
    std::vector<std::byte> out;
    out.reserve(8);
    append_u64_le(out, payload.target.value);
    return out;
}

std::optional<PickupPayload> decode_pickup_payload(std::span<const std::byte> bytes) {
    if (bytes.size() != 8)
        return std::nullopt;
    const auto id = read_u64_le(bytes, 0);
    if (!id || *id == 0)
        return std::nullopt;
    return PickupPayload{NetEntityId{*id}};
}

AuthoritativeHost::AuthoritativeHost(WorldPlay &world, VisitId initialVisit, AuthorityConfig config)
    : world_(world), visit_(initialVisit), config_(config) {
    tickMicrosSamples_.reserve(kMetricSampleCapacity);
    confirmMicrosSamples_.reserve(kMetricSampleCapacity);
}

bool AuthoritativeHost::register_raw_command(CommandKind kind, ProjectionAudience audience,
                                             RawCommandHandler handler) {
    if (kind == CommandKind::none || !handler)
        return false;
    return commands_.try_emplace(kind, RegisteredCommand{audience, std::move(handler)}).second;
}

NetEntityId AuthoritativeHost::track_entity(EntityHandle handle) {
    if (const auto found = localToNet_.find(handle); found != localToNet_.end())
        return found->second;
    const NetEntityId netId{nextNetId_++};
    localToNet_.emplace(handle, netId);
    netToLocal_.emplace(netId, handle);
    return netId;
}

std::optional<EntityHandle> AuthoritativeHost::resolve_entity(NetEntityId netId) const noexcept {
    if (!netId)
        return std::nullopt;
    const auto found = netToLocal_.find(netId);
    if (found == netToLocal_.end())
        return std::nullopt;
    // EntityHandle carries index + generation, so a despawned/recycled local slot
    // will fail entity_position() / alive checks cleanly inside WorldPlay.
    return found->second;
}

std::optional<NetEntityId> AuthoritativeHost::net_id_of(EntityHandle handle) const noexcept {
    const auto found = localToNet_.find(handle);
    return found != localToNet_.end() ? std::optional{found->second} : std::nullopt;
}

std::optional<SessionId> AuthoritativeHost::attach_session(EntityHandle actor, std::optional<VisitId> visit) {
    if (!world_.entity_alive(actor))
        return std::nullopt;
    const SessionId id{nextSessionId_++};
    const NetEntityId actorNetId = track_entity(actor);
    sessions_.emplace(id, SessionState{id, actor, actorNetId, visit.value_or(visit_)});
    sessionOrder_.push_back(id);
    return id;
}

bool AuthoritativeHost::detach_session(SessionId session) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end())
        return false;
    totalQueued_ -= found->second.inbox.size();
    sessions_.erase(found);
    std::erase(sessionOrder_, session);
    return true;
}

bool AuthoritativeHost::set_session_visit(SessionId session, VisitId visit) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end())
        return false;
    found->second.visit = visit;
    return true;
}

std::optional<EntityHandle> AuthoritativeHost::session_actor(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.actor} : std::nullopt;
}

std::optional<VisitId> AuthoritativeHost::session_visit(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.visit} : std::nullopt;
}

AdmissionResult AuthoritativeHost::submit(SessionId session, ClientCommandEnvelope envelope) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || !envelope.requestId || envelope.kind == CommandKind::none ||
        envelope.payload.size() > kMaxCommandPayloadBytes) {
        ++commandsRejected_;
        return {AdmissionStatus::rejected_invalid, std::nullopt};
    }
    auto &state = found->second;

    // 1. Check bounded receipt cache first (even across visit changes, an already-
    //    committed retry replays its original outcome without re-executing).
    if (const auto cached = state.receipts.find(envelope.requestId.value); cached != state.receipts.end()) {
        if (cached->second.kind != envelope.kind || cached->second.payload != envelope.payload) {
            ++commandsRejected_;
            CommandReceipt mismatch{session, envelope.requestId, envelope.kind, envelope.visit,
                                    world_.time(), CommandStatus::rejected_payload_mismatch, {}, {}, false};
            return {AdmissionStatus::rejected_payload_mismatch, mismatch};
        }
        auto replay = cached->second.receipt;
        replay.replayed = true;
        ++receiptsReplayed_;
        return {AdmissionStatus::replayed_receipt, replay};
    }

    // 2. Monotonic retirement watermark: evicted IDs never execute as new actions.
    if (envelope.requestId.value <= state.retiredThrough) {
        ++commandsRejected_;
        ++expiredRejections_;
        CommandReceipt expired{session, envelope.requestId, envelope.kind, envelope.visit,
                               world_.time(), CommandStatus::expired_resync_required, {}, {}, false};
        return {AdmissionStatus::expired_resync_required, expired};
    }

    // 3. Deduplicate in-flight queued request with the same ID.
    for (const auto &pending : state.inbox) {
        if (pending.envelope.requestId == envelope.requestId) {
            if (pending.envelope.kind != envelope.kind || pending.envelope.payload != envelope.payload) {
                ++commandsRejected_;
                CommandReceipt mismatch{session, envelope.requestId, envelope.kind, envelope.visit,
                                        world_.time(), CommandStatus::rejected_payload_mismatch, {}, {}, false};
                return {AdmissionStatus::rejected_payload_mismatch, mismatch};
            }
            return {AdmissionStatus::admitted, std::nullopt};
        }
    }

    // 4. Enforce per-peer and global bounded queues.
    if (state.inbox.size() >= config_.maxQueuedPerPeer || totalQueued_ >= config_.maxQueuedTotal) {
        ++commandsRejected_;
        ++overloadRejections_;
        return {AdmissionStatus::rejected_overload, std::nullopt};
    }

    const bool exceedsTickCutoff = totalQueued_ >= config_.maxCommandsPerTick;
    state.inbox.push_back(QueuedCommand{std::move(envelope), world_.time(), std::chrono::steady_clock::now()});
    ++totalQueued_;
    ++commandsAdmitted_;
    return {exceedsTickCutoff ? AdmissionStatus::queued_next_tick : AdmissionStatus::admitted, std::nullopt};
}

void AuthoritativeHost::cache_receipt(SessionState &state, const ClientCommandEnvelope &env,
                                      const CommandReceipt &receipt) {
    if (config_.receiptCachePerPeer == 0) {
        state.retiredThrough = std::max(state.retiredThrough, env.requestId.value);
        return;
    }
    while (state.receiptOrder.size() >= config_.receiptCachePerPeer) {
        const auto oldest = state.receiptOrder.front();
        state.receiptOrder.pop_front();
        state.receipts.erase(oldest.value);
        state.retiredThrough = std::max(state.retiredThrough, oldest.value);
    }
    state.receiptOrder.push_back(env.requestId);
    state.receipts.insert_or_assign(env.requestId.value, CachedReceipt{env.kind, env.payload, receipt});
}

void AuthoritativeHost::record_sample(std::vector<double> &ring, std::size_t &cursor, double value) {
    if (ring.size() < kMetricSampleCapacity) {
        ring.push_back(value);
    } else {
        ring[cursor] = value;
        cursor = (cursor + 1) % kMetricSampleCapacity;
    }
}

std::vector<CommandReceipt> AuthoritativeHost::step_tick(MotorInput playerInput, std::optional<Vec3> playerUse) {
    const auto tickStart = std::chrono::steady_clock::now();
    const GrowthTick currentTick = world_.time();
    std::vector<CommandReceipt> outReceipts;

    // Deterministic rotating round-robin across sessions for same-tick fairness,
    // preserving strict per-peer FIFO within each session's inbox.
    const std::size_t peerCount = sessionOrder_.size();
    std::size_t processedThisTick = 0;
    if (peerCount > 0 && totalQueued_ > 0) {
        const std::size_t startOffset =
            static_cast<std::size_t>((currentTick + config_.tieBreakSeed) % peerCount);
        bool progressed = true;
        while (processedThisTick < config_.maxCommandsPerTick && progressed) {
            progressed = false;
            for (std::size_t step = 0; step < peerCount && processedThisTick < config_.maxCommandsPerTick; ++step) {
                const SessionId sid = sessionOrder_[(startOffset + step) % peerCount];
                auto &state = sessions_.at(sid);
                if (state.inbox.empty())
                    continue;
                auto queued = std::move(state.inbox.front());
                state.inbox.pop_front();
                --totalQueued_;
                progressed = true;
                ++processedThisTick;

                const auto queueAge = currentTick >= queued.arrivalTick ? (currentTick - queued.arrivalTick) : 0U;
                oldestQueueAgeTicks_ = std::max(oldestQueueAgeTicks_, queueAge);

                CommandReceipt receipt{
                    sid,
                    queued.envelope.requestId,
                    queued.envelope.kind,
                    queued.envelope.visit,
                    currentTick,
                    CommandStatus::rejected_unknown_command,
                    {},
                    {},
                    false,
                };

                // Re-check monotonic retirement/cache in case of unusual ordering.
                if (const auto cached = state.receipts.find(queued.envelope.requestId.value);
                    cached != state.receipts.end()) {
                    receipt = cached->second.receipt;
                    receipt.replayed = true;
                    ++receiptsReplayed_;
                    outReceipts.push_back(receipt);
                    continue;
                }
                if (queued.envelope.requestId.value <= state.retiredThrough) {
                    receipt.status = CommandStatus::expired_resync_required;
                    ++commandsRejected_;
                    ++expiredRejections_;
                    outReceipts.push_back(receipt);
                    continue;
                }

                // Validate instance/visit incarnation against both session and host world.
                if (queued.envelope.visit != state.visit || state.visit != visit_) {
                    receipt.status = CommandStatus::rejected_wrong_visit;
                    ++commandsRejected_;
                    cache_receipt(state, queued.envelope, receipt);
                    outReceipts.push_back(receipt);
                    continue;
                }

                const auto cmdIt = commands_.find(queued.envelope.kind);
                if (cmdIt == commands_.end()) {
                    receipt.status = CommandStatus::rejected_unknown_command;
                    ++commandsRejected_;
                    cache_receipt(state, queued.envelope, receipt);
                    outReceipts.push_back(receipt);
                    continue;
                }

                HostCommandContext ctx{
                    sid,
                    state.actor,
                    state.actorNetId,
                    state.visit,
                    currentTick,
                    world_,
                    [this](NetEntityId id) { return resolve_entity(id); },
                };
                const auto outcome = cmdIt->second.handler(ctx, queued.envelope.payload);
                receipt.status = outcome.status;
                receipt.target = outcome.target;
                receipt.itemId = outcome.itemId;
                if (receipt.status == CommandStatus::committed)
                    ++commandsCommitted_;
                else
                    ++commandsRejected_;

                cache_receipt(state, queued.envelope, receipt);
                const auto confirmMicros = static_cast<double>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - queued.arrivalTime)
                        .count());
                record_sample(confirmMicrosSamples_, confirmSampleCursor_, confirmMicros);
                outReceipts.push_back(std::move(receipt));
            }
        }
    }

    // Advance the real Birch world tick (resolves WorldItemPickedUp and gameplay rules).
    world_.tick(playerInput, playerUse);
    ++ticksProcessed_;

    const auto tickMicros = static_cast<double>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tickStart).count());
    record_sample(tickMicrosSamples_, tickSampleCursor_, tickMicros);
    return outReceipts;
}

PublicWorldProjection AuthoritativeHost::project_public() const {
    PublicWorldProjection out{world_.time(), visit_, {}};
    const auto pickups = world_.world_item_pickups();
    out.worldItems.reserve(pickups.size());
    for (const auto &item : pickups) {
        const auto netId = net_id_of(item.handle);
        if (!netId)
            continue; // Default omitted unless explicitly tracked on the authority.
        out.worldItems.push_back({*netId, std::string(item.id), item.position});
    }
    return out;
}

std::optional<PrivateActorProjection> AuthoritativeHost::project_private(SessionId session) const {
    const auto found = sessions_.find(session);
    if (found == sessions_.end())
        return std::nullopt;
    const auto &state = found->second;
    PrivateActorProjection out{world_.time(), state.visit, session, state.actorNetId, {}};
    for (const auto &owned : world_.owned_world_items(state.actor)) {
        const auto netId = net_id_of(owned.handle);
        if (!netId)
            continue;
        out.ownedItems.push_back({*netId, std::string(owned.id)});
    }
    return out;
}

std::optional<JoinSnapshot> AuthoritativeHost::build_join_snapshot(SessionId session) const {
    const auto priv = project_private(session);
    if (!priv)
        return std::nullopt;
    return JoinSnapshot{project_public(), *priv};
}

AuthorityMetricsSnapshot AuthoritativeHost::metrics() const {
    return {
        ticksProcessed_,
        commandsAdmitted_,
        commandsCommitted_,
        commandsRejected_,
        receiptsReplayed_,
        overloadRejections_,
        expiredRejections_,
        oldestQueueAgeTicks_,
        percentile(tickMicrosSamples_, 0.95),
        percentile(tickMicrosSamples_, 0.99),
        percentile(confirmMicrosSamples_, 0.95),
        percentile(confirmMicrosSamples_, 0.99),
    };
}

bool register_birch_pickup_command(AuthoritativeHost &host) {
    return host.host_command<PickupPayload>(
        CommandKind::pickup, ProjectionAudience::public_world, decode_pickup_payload,
        [](const HostCommandContext &ctx, const PickupPayload &payload) -> CommandHandlerResult {
            const auto targetHandle = ctx.resolve_entity(payload.target);
            if (!targetHandle)
                return {CommandStatus::rejected_target_missing, payload.target, {}, ProjectionAudience::omitted};
            const std::string itemId(ctx.world.world_item_id(*targetHandle));
            const auto status = ctx.world.take_world_item(ctx.actor, *targetHandle);
            return {map_pickup_status(status), payload.target,
                    status == WorldItemPickupStatus::committed ? itemId : std::string{},
                    status == WorldItemPickupStatus::committed ? ProjectionAudience::public_world
                                                               : ProjectionAudience::omitted};
        });
}

} // namespace birch::net
