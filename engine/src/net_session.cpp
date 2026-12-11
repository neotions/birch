#include "birch/net_session.hpp"

#include <algorithm>
#include <cmath>

namespace birch::net {
namespace {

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

} // namespace

SessionScheduler::SessionScheduler(VisitId initialVisit, SchedulerConfig config)
    : visit_(initialVisit), config_(config) {
    if (config_.tickDivisor == 0)
        config_.tickDivisor = 1;
    tokenPrng_ ^= (config_.tieBreakSeed * 0xBF58476D1CE4E5B9ULL) ^ 0x94D049BB133111EBULL;
    tickMicrosSamples_.reserve(kMetricSampleCapacity);
    confirmMicrosSamples_.reserve(kMetricSampleCapacity);
}

std::uint64_t SessionScheduler::next_token() noexcept {
    // SplitMix64 deterministic token generator for session-local guest/resume proofs.
    tokenPrng_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = tokenPrng_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    return z != 0 ? z : 1ULL;
}

bool SessionScheduler::register_raw_command(std::uint16_t commandType, ProjectionAudience audience,
                                            RawHandler handler) {
    if (commandType == 0 || !handler)
        return false;
    return commands_.try_emplace(commandType, RegisteredCommand{audience, std::move(handler)}).second;
}

GuestInvite SessionScheduler::issue_invite(std::uint32_t maxUses, GrowthTick ttlTicks) {
    const std::uint64_t token = next_token();
    const GuestInvite inv{token, hostTick_ + ttlTicks, std::max(1U, maxUses), 0U};
    invites_.emplace(token, inv);
    return inv;
}

AdmitOutcome SessionScheduler::admit_guest(std::uint64_t inviteToken, std::string displayName,
                                           std::uint64_t actorId, std::optional<VisitId> visit) {
    const auto invIt = invites_.find(inviteToken);
    if (invIt == invites_.end())
        return {AdmitStatus::rejected_invalid_invite, std::nullopt};
    auto &inv = invIt->second;
    if (hostTick_ > inv.expiresAtTick)
        return {AdmitStatus::rejected_expired_invite, std::nullopt};
    if (inv.uses >= inv.maxUses)
        return {AdmitStatus::rejected_invite_exhausted, std::nullopt};

    std::size_t activeSessions = 0;
    for (const auto &[_, s] : sessions_)
        if (s.lifecycle != SessionLifecycle::detached)
            ++activeSessions;
    if (activeSessions >= config_.maxSessions)
        return {AdmitStatus::rejected_session_full, std::nullopt};

    ++inv.uses;
    const SessionId sid{nextSessionId_++};
    const std::uint64_t resumeToken = next_token();
    const VisitId boundVisit = visit.value_or(visit_);
    SessionEntry entry;
    entry.id = sid;
    entry.actorId = actorId;
    entry.controlGeneration = 1;
    entry.visit = boundVisit;
    entry.displayName = std::move(displayName);
    entry.lifecycle = SessionLifecycle::connected;
    entry.activeResumeToken = resumeToken;
    entry.graceExpiresAtTick = hostTick_ + config_.defaultGraceTicks;
    sessions_.emplace(sid, std::move(entry));
    sessionOrder_.push_back(sid);
    ++snapshotRevision_;

    const ControlGrant grant{
        sid,
        actorId,
        1,
        boundVisit,
        snapshotRevision_,
        sessions_.at(sid).displayName,
        ResumeProof{sid, resumeToken, 1, hostTick_ + config_.defaultGraceTicks},
    };
    return {AdmitStatus::admitted, grant};
}

bool SessionScheduler::mark_disconnected(SessionId session, std::optional<GrowthTick> graceTicks) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || found->second.lifecycle == SessionLifecycle::detached)
        return false;
    auto &s = found->second;
    s.lifecycle = SessionLifecycle::disconnected_grace;
    s.graceExpiresAtTick = hostTick_ + graceTicks.value_or(config_.defaultGraceTicks);
    // Neutralize any queued inputs from the disconnected controller without losing receipts.
    totalQueued_ -= s.inbox.size();
    s.inbox.clear();
    return true;
}

bool SessionScheduler::detach_permanent(SessionId session) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || found->second.lifecycle == SessionLifecycle::detached)
        return false;
    auto &s = found->second;
    totalQueued_ -= s.inbox.size();
    s.inbox.clear();
    s.lifecycle = SessionLifecycle::detached;
    s.activeResumeToken = 0;
    std::erase(sessionOrder_, session);
    ++snapshotRevision_;
    return true;
}

ResumeOutcome SessionScheduler::resume_session(SessionId session, std::uint64_t resumeToken) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end())
        return {ResumeStatus::rejected_unknown_session, std::nullopt};
    auto &s = found->second;
    if (s.lifecycle == SessionLifecycle::detached)
        return {ResumeStatus::rejected_permanently_detached, std::nullopt};
    if (resumeToken == 0 || resumeToken != s.activeResumeToken)
        return {ResumeStatus::rejected_unauthorized, std::nullopt};
    if (s.lifecycle == SessionLifecycle::disconnected_grace && hostTick_ > s.graceExpiresAtTick) {
        (void)detach_permanent(session);
        return {ResumeStatus::rejected_expired_grace, std::nullopt};
    }

    // Rebinding replaces any prior controller, advances control generation,
    // rotates the resume proof, and preserves the receipt window.
    ++s.controlGeneration;
    s.activeResumeToken = next_token();
    s.lifecycle = SessionLifecycle::connected;
    s.graceExpiresAtTick = hostTick_ + config_.defaultGraceTicks;
    totalQueued_ -= s.inbox.size();
    s.inbox.clear();
    ++snapshotRevision_;

    const ControlGrant grant{
        s.id,
        s.actorId,
        s.controlGeneration,
        s.visit,
        snapshotRevision_,
        s.displayName,
        ResumeProof{s.id, s.activeResumeToken, s.controlGeneration, s.graceExpiresAtTick},
    };
    return {ResumeStatus::resumed, grant};
}

std::size_t SessionScheduler::expire_disconnected_sessions() {
    std::size_t expired = 0;
    for (auto &[sid, s] : sessions_) {
        if (s.lifecycle == SessionLifecycle::disconnected_grace && hostTick_ > s.graceExpiresAtTick) {
            totalQueued_ -= s.inbox.size();
            s.inbox.clear();
            s.lifecycle = SessionLifecycle::detached;
            s.activeResumeToken = 0;
            std::erase(sessionOrder_, sid);
            ++expired;
        }
    }
    if (expired > 0)
        ++snapshotRevision_;
    return expired;
}

bool SessionScheduler::set_session_visit(SessionId session, VisitId visit) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || found->second.lifecycle == SessionLifecycle::detached)
        return false;
    found->second.visit = visit;
    ++snapshotRevision_;
    return true;
}

std::optional<SessionLifecycle> SessionScheduler::session_lifecycle(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.lifecycle} : std::nullopt;
}

std::optional<std::uint64_t> SessionScheduler::session_actor(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.actorId} : std::nullopt;
}

std::optional<std::uint64_t> SessionScheduler::session_control_generation(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.controlGeneration} : std::nullopt;
}

std::optional<VisitId> SessionScheduler::session_visit(SessionId session) const noexcept {
    const auto found = sessions_.find(session);
    return found != sessions_.end() ? std::optional{found->second.visit} : std::nullopt;
}

GameAdmissionResult SessionScheduler::submit(SessionId session, GameCommandEnvelope envelope) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end() || !envelope.requestId || envelope.commandType == 0 ||
        envelope.payload.size() > kMaxCommandPayloadBytes) {
        ++commandsRejected_;
        return {AdmissionStatus::rejected_invalid, std::nullopt};
    }
    auto &state = found->second;
    if (state.lifecycle != SessionLifecycle::connected) {
        ++commandsRejected_;
        return {AdmissionStatus::rejected_invalid, std::nullopt};
    }

    // 1. Receipt cache hit ALWAYS wins before control-generation/visit checks so
    //    reconnect retries of already-committed commands return the original receipt!
    if (const auto cached = state.receipts.find(envelope.requestId.value); cached != state.receipts.end()) {
        if (cached->second.commandType != envelope.commandType || cached->second.payload != envelope.payload) {
            ++commandsRejected_;
            GameCommandReceipt mismatch{session, envelope.requestId, envelope.commandType,
                                        envelope.controlGeneration, envelope.visit, simTick_, snapshotRevision_,
                                        CommandStatus::rejected_payload_mismatch, 0, {}, false};
            return {AdmissionStatus::rejected_payload_mismatch, mismatch};
        }
        auto replay = cached->second.receipt;
        replay.replayed = true;
        ++receiptsReplayed_;
        return {AdmissionStatus::replayed_receipt, replay};
    }

    // 2. Monotonic retirement watermark prevents evicted IDs from executing again.
    if (envelope.requestId.value <= state.retiredThrough) {
        ++commandsRejected_;
        ++expiredRejections_;
        GameCommandReceipt expired{session, envelope.requestId, envelope.commandType,
                                   envelope.controlGeneration, envelope.visit, simTick_, snapshotRevision_,
                                   CommandStatus::expired_resync_required, 0, {}, false};
        return {AdmissionStatus::expired_resync_required, expired};
    }

    // 3. Reject stale controller generation (e.g. old socket after reconnect).
    if (envelope.controlGeneration != state.controlGeneration) {
        ++commandsRejected_;
        GameCommandReceipt stale{session, envelope.requestId, envelope.commandType,
                                 envelope.controlGeneration, envelope.visit, simTick_, snapshotRevision_,
                                 CommandStatus::rejected_actor_ineligible, 0, "stale_control_generation", false};
        return {AdmissionStatus::rejected_invalid, stale};
    }

    // 4. Deduplicate in-flight queued command.
    for (const auto &pending : state.inbox) {
        if (pending.envelope.requestId == envelope.requestId) {
            if (pending.envelope.commandType != envelope.commandType ||
                pending.envelope.payload != envelope.payload) {
                ++commandsRejected_;
                GameCommandReceipt mismatch{session, envelope.requestId, envelope.commandType,
                                            envelope.controlGeneration, envelope.visit, simTick_, snapshotRevision_,
                                            CommandStatus::rejected_payload_mismatch, 0, {}, false};
                return {AdmissionStatus::rejected_payload_mismatch, mismatch};
            }
            return {AdmissionStatus::admitted, std::nullopt};
        }
    }

    // 5. Enforce bounded per-peer and global queues.
    if (state.inbox.size() >= config_.maxQueuedPerPeer || totalQueued_ >= config_.maxQueuedTotal) {
        ++commandsRejected_;
        ++overloadRejections_;
        return {AdmissionStatus::rejected_overload, std::nullopt};
    }

    const bool exceedsTickCutoff = totalQueued_ >= config_.maxCommandsPerTick;
    state.inbox.push_back(QueuedCommand{std::move(envelope), simTick_, std::chrono::steady_clock::now()});
    ++totalQueued_;
    ++commandsAdmitted_;
    return {exceedsTickCutoff ? AdmissionStatus::queued_next_tick : AdmissionStatus::admitted, std::nullopt};
}

void SessionScheduler::cache_receipt(SessionEntry &state, const GameCommandEnvelope &env,
                                     const GameCommandReceipt &receipt) {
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
    state.receipts.insert_or_assign(env.requestId.value, CachedReceipt{env.commandType, env.payload, receipt});
}

void SessionScheduler::record_sample(std::vector<double> &ring, std::size_t &cursor, double value) {
    if (ring.size() < kMetricSampleCapacity) {
        ring.push_back(value);
    } else {
        ring[cursor] = value;
        cursor = (cursor + 1) % kMetricSampleCapacity;
    }
}

std::vector<GameCommandReceipt> SessionScheduler::step_host_tick(const StepCallback &stepSim) {
    const auto tickStart = std::chrono::steady_clock::now();
    std::vector<GameCommandReceipt> outReceipts;
    (void)expire_disconnected_sessions();

    const bool runSimStep = (hostTick_ % config_.tickDivisor) == 0;
    ++hostTick_;
    if (!runSimStep)
        return outReceipts;

    const std::size_t peerCount = sessionOrder_.size();
    std::size_t processed = 0;
    if (peerCount > 0 && totalQueued_ > 0) {
        const std::size_t startOffset = static_cast<std::size_t>((simTick_ + config_.tieBreakSeed) % peerCount);
        bool progressed = true;
        while (processed < config_.maxCommandsPerTick && progressed) {
            progressed = false;
            for (std::size_t step = 0; step < peerCount && processed < config_.maxCommandsPerTick; ++step) {
                const SessionId sid = sessionOrder_[(startOffset + step) % peerCount];
                auto &state = sessions_.at(sid);
                if (state.lifecycle != SessionLifecycle::connected || state.inbox.empty())
                    continue;
                auto queued = std::move(state.inbox.front());
                state.inbox.pop_front();
                --totalQueued_;
                progressed = true;
                ++processed;

                const auto age = simTick_ >= queued.arrivalTick ? (simTick_ - queued.arrivalTick) : 0U;
                oldestQueueAgeTicks_ = std::max(oldestQueueAgeTicks_, age);

                GameCommandReceipt receipt{
                    sid,
                    queued.envelope.requestId,
                    queued.envelope.commandType,
                    queued.envelope.controlGeneration,
                    queued.envelope.visit,
                    simTick_,
                    snapshotRevision_,
                    CommandStatus::rejected_unknown_command,
                    0,
                    {},
                    false,
                };

                if (queued.envelope.controlGeneration != state.controlGeneration) {
                    receipt.status = CommandStatus::rejected_actor_ineligible;
                    receipt.detail = "stale_control_generation";
                    ++commandsRejected_;
                    outReceipts.push_back(std::move(receipt));
                    continue;
                }
                if (queued.envelope.visit != state.visit || (!config_.independentVisits && state.visit != visit_)) {
                    receipt.status = CommandStatus::rejected_wrong_visit;
                    ++commandsRejected_;
                    cache_receipt(state, queued.envelope, receipt);
                    outReceipts.push_back(std::move(receipt));
                    continue;
                }

                const auto cmdIt = commands_.find(queued.envelope.commandType);
                if (cmdIt == commands_.end()) {
                    receipt.status = CommandStatus::rejected_unknown_command;
                    ++commandsRejected_;
                    cache_receipt(state, queued.envelope, receipt);
                    outReceipts.push_back(std::move(receipt));
                    continue;
                }

                const GameCommandContext ctx{sid, state.actorId, state.controlGeneration, state.visit, simTick_};
                const auto outcome = cmdIt->second.handler(ctx, queued.envelope.payload);
                receipt.status = outcome.status;
                receipt.targetId = outcome.targetId;
                receipt.detail = outcome.detail;
                if (receipt.status == CommandStatus::committed) {
                    ++commandsCommitted_;
                    ++snapshotRevision_;
                    receipt.snapshotRevision = snapshotRevision_;
                } else {
                    ++commandsRejected_;
                }
                cache_receipt(state, queued.envelope, receipt);

                const auto confirmUs = static_cast<double>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - queued.arrivalTime)
                        .count());
                record_sample(confirmMicrosSamples_, confirmSampleCursor_, confirmUs);
                outReceipts.push_back(std::move(receipt));
            }
        }
    }

    if (stepSim)
        stepSim(simTick_);
    ++simTick_;
    ++ticksProcessed_;

    const auto tickUs = static_cast<double>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tickStart).count());
    record_sample(tickMicrosSamples_, tickSampleCursor_, tickUs);
    return outReceipts;
}

AuthorityMetricsSnapshot SessionScheduler::metrics() const {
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

} // namespace birch::net
