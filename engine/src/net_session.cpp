#include "birch/net_session.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#elif defined(__linux__)
#include <cerrno>
#include <sys/random.h>
#else
#include <random>
#endif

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
    tickMicrosSamples_.reserve(kMetricSampleCapacity);
    confirmMicrosSamples_.reserve(kMetricSampleCapacity);
}

std::uint64_t SessionScheduler::next_token() const {
    // Scheduling stays deterministic. Guest invitations and rotating resume
    // proofs must never be derived from that shared simulation seed.
    // A broken random source must not spin forever on the host tick thread.
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        std::uint64_t token{};
#ifdef _WIN32
        if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&token), sizeof(token),
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            throw std::runtime_error("Could not generate a session proof");
#elif defined(__linux__)
        const auto bytes = ::getrandom(&token, sizeof(token), GRND_NONBLOCK);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes != static_cast<ssize_t>(sizeof(token)))
            throw std::runtime_error("Could not generate a session proof");
#else
        std::random_device source;
        token = std::uniform_int_distribution<std::uint64_t>{}(source);
#endif
        if (token && !invites_.contains(token) &&
            std::ranges::none_of(retiredInvites_, [token](const auto &entry) { return entry.first == token; }) &&
            std::ranges::none_of(sessions_, [token](const auto &entry) {
                return entry.second.activeResumeToken == token;
            }))
            return token;
    }
    throw std::runtime_error("Could not generate a unique session proof");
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

bool SessionScheduler::revoke_invite(std::uint64_t token) {
    return invites_.erase(token) != 0;
}

void SessionScheduler::retire_invite(std::uint64_t token, AdmitStatus reason) {
    if (!invites_.erase(token))
        return;
    if (retiredInvites_.size() == retiredHistoryLimit)
        retiredInvites_.pop_front();
    retiredInvites_.emplace_back(token, reason);
}

AdmitOutcome SessionScheduler::admit_guest(std::uint64_t inviteToken, std::string displayName,
                                           std::uint64_t actorId, std::optional<VisitId> visit) {
    const auto invIt = invites_.find(inviteToken);
    if (invIt == invites_.end()) {
        const auto prior = std::ranges::find_if(retiredInvites_, [inviteToken](const auto &entry) {
            return entry.first == inviteToken;
        });
        return {prior == retiredInvites_.end() ? AdmitStatus::rejected_invalid_invite : prior->second,
                std::nullopt};
    }
    auto &inv = invIt->second;
    if (hostTick_ > inv.expiresAtTick) {
        retire_invite(inviteToken, AdmitStatus::rejected_expired_invite);
        return {AdmitStatus::rejected_expired_invite, std::nullopt};
    }
    if (sessionOrder_.size() >= config_.maxSessions)
        return {AdmitStatus::rejected_session_full, std::nullopt};

    const std::uint64_t resumeToken = next_token();
    if (++inv.uses == inv.maxUses)
        retire_invite(inviteToken, AdmitStatus::rejected_invite_exhausted);
    const SessionId sid{nextSessionId_++};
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
    auto &state = found->second;
    totalQueued_ -= state.inbox.size();
    state.inbox.clear();
    state.lifecycle = SessionLifecycle::detached;
    state.activeResumeToken = 0;
    if (retiredSessions_.size() == retiredHistoryLimit)
        retiredSessions_.pop_front();
    retiredSessions_.push_back(session);
    std::erase(sessionOrder_, session);
    if (groups_enabled())
        for (const auto id : memberships(session))
            remove_member(groups_.at(id), session, GroupChangeKind::detached);
    ++snapshotRevision_;
    return true;
}

ResumeOutcome SessionScheduler::resume_session(SessionId session, std::uint64_t resumeToken) {
    const auto found = sessions_.find(session);
    if (found == sessions_.end()) {
        const auto lifecycle = session_lifecycle(session);
        return {lifecycle == SessionLifecycle::detached ? ResumeStatus::rejected_permanently_detached
                                                        : ResumeStatus::rejected_unknown_session, std::nullopt};
    }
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
    s.activeResumeToken = next_token();
    ++s.controlGeneration;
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
    for (const auto &[sid, s] : sessions_) {
        if (s.lifecycle == SessionLifecycle::disconnected_grace && hostTick_ > s.graceExpiresAtTick) {
            (void)detach_permanent(sid);
            ++expired;
        }
    }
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
    if (found != sessions_.end())
        return found->second.lifecycle;
    if (std::ranges::find(retiredSessions_, session) != retiredSessions_.end())
        return SessionLifecycle::detached;
    return std::nullopt;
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
    for (auto it = invites_.begin(); it != invites_.end();) {
        const auto &invite = (it++)->second;
        if (hostTick_ > invite.expiresAtTick)
            retire_invite(invite.token, AdmitStatus::rejected_expired_invite);
    }
    const auto tickStart = std::chrono::steady_clock::now();
    std::vector<GameCommandReceipt> outReceipts;
    (void)expire_disconnected_sessions();
    // Admission and command callbacks may detach controllers. Retire their
    // entries at the tick boundary, when no callback holds the prior state.
    std::erase_if(sessions_, [](const auto &entry) {
        return entry.second.lifecycle == SessionLifecycle::detached;
    });

    const bool runSimStep = (hostTick_ % config_.tickDivisor) == 0;
    ++hostTick_;
    if (!runSimStep)
        return outReceipts;

    std::size_t processed = 0;
    if (!sessionOrder_.empty() && totalQueued_ > 0) {
        const auto order = sessionOrder_;
        const auto peerCount = order.size();
        const std::size_t startOffset = static_cast<std::size_t>((simTick_ + config_.tieBreakSeed) % peerCount);
        bool progressed = true;
        while (processed < config_.maxCommandsPerTick && progressed) {
            progressed = false;
            for (std::size_t step = 0; step < peerCount && processed < config_.maxCommandsPerTick; ++step) {
                const SessionId sid = order[(startOffset + step) % peerCount];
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
