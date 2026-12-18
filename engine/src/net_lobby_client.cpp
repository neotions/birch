#include "birch/net_lobby.hpp"
#include "net_lobby_protocol.hpp"

#include <algorithm>
#include <utility>

#if defined(_WIN32) || defined(__linux__)
namespace birch::net {
namespace {
using namespace lobby_detail;
using State = LobbyClientState;
constexpr auto responseTimeout = std::chrono::seconds(8);

LobbyError rejection(const WireFrame &frame, bool resume) {
    if (frame.body.size() != 1)
        return LobbyError::protocol;
    const auto code = std::to_integer<std::uint8_t>(frame.body.front());
    if (resume)
        return code >= 1 && code <= static_cast<std::uint8_t>(
                                        ResumeStatus::rejected_permanently_detached)
                   ? LobbyError::resume_rejected
                   : LobbyError::protocol;
    switch (static_cast<AdmitStatus>(code)) {
    case AdmitStatus::rejected_invalid_invite:
        return LobbyError::invalid_invite;
    case AdmitStatus::rejected_expired_invite:
        return LobbyError::expired_invite;
    case AdmitStatus::rejected_invite_exhausted:
        return LobbyError::exhausted_invite;
    case AdmitStatus::rejected_session_full:
        return LobbyError::full;
    case AdmitStatus::admitted:
        break;
    }
    return LobbyError::protocol;
}
} // namespace

struct LobbyClient::Impl {
    SessionLoopbackClient socket;
    State state{State::idle};
    std::string address, name;
    std::uint16_t port{};
    std::optional<ControlGrant> grant;
    bool awaitingGrant{};
    LobbySnapshot view;
    std::uint64_t nextRequest{1};
    CommandRequestId pending{};
    Clock::time_point responseBy{}, snapshotBy{};

    void reset(State next) noexcept {
        socket.disconnect();
        state = next;
        pending = {};
        awaitingGrant = false;
        view = {};
        if (next != State::disconnected) {
            grant.reset();
            nextRequest = 1;
        }
    }

    LobbyError fail(LobbyError error) {
        const bool retry =
            grant && (error == LobbyError::connection || error == LobbyError::timeout);
        reset(retry ? State::disconnected : State::failed);
        return error;
    }

    LobbyError connect(std::uint64_t inviteToken) {
        state = grant ? State::reconnecting : State::joining;
        awaitingGrant = true;
        responseBy = Clock::now() + responseTimeout;
        if (!socket.connect_nonblocking(address, port))
            return fail(LobbyError::connection);
        const bool sent = grant ? socket.enqueue_resume(grant->session, grant->resumeProof.token)
                                : socket.enqueue_join(inviteToken, name);
        return sent ? LobbyError::none : fail(LobbyError::connection);
    }

    LobbyError submit(Action action) {
        if (state != State::joined)
            return LobbyError::invalid_state;
        if (pending)
            return LobbyError::busy;
        if (action != Action::leave && view.start)
            return LobbyError::already_started;
        const CommandRequestId id{nextRequest};
        if (!socket.enqueue_command({commandType,
                                     id,
                                     grant->controlGeneration,
                                     grant->visit,
                                     {static_cast<std::byte>(action)}}))
            return LobbyError::busy;
        ++nextRequest;
        pending = id;
        responseBy = Clock::now() + responseTimeout;
        if (action == Action::leave)
            state = State::leaving;
        return LobbyError::none;
    }

    LobbyError receive(const WireFrame &frame, Clock::time_point now) {
        if (awaitingGrant) {
            if (frame.type == kMsgSessionReject)
                return fail(rejection(frame, state == State::reconnecting));
            if (frame.type != kMsgControlGrant)
                return fail(LobbyError::protocol);
            auto next = decode_control_grant(frame.body);
            if (!next || !next->session || !next->actorId || !next->controlGeneration ||
                !next->visit || next->visit.instance != roomInstance || !next->resumeProof.token ||
                next->displayName != name ||
                (grant && (next->session != grant->session || next->visit != grant->visit ||
                           next->actorId != grant->actorId ||
                           next->controlGeneration <= grant->controlGeneration ||
                           next->resumeProof.token == grant->resumeProof.token)))
                return fail(LobbyError::protocol);
            grant = std::move(next);
            awaitingGrant = false;
            return LobbyError::none;
        }
        if (frame.type == kMsgGameReceipt) {
            const auto receipt = decode_game_receipt(frame.body);
            if (!pending || !receipt || receipt->session != grant->session ||
                receipt->requestId != pending || receipt->commandType != commandType ||
                receipt->controlGeneration != grant->controlGeneration ||
                receipt->visit != grant->visit)
                return fail(LobbyError::protocol);
            pending = {};
            if (receipt->status != CommandStatus::committed) {
                state = State::joined;
                return LobbyError::command_rejected;
            }
            if (state == State::leaving)
                reset(State::idle);
            return LobbyError::none;
        }
        if (frame.type != kMsgGameSnapshot)
            return fail(LobbyError::protocol);
        const auto wire = decode_game_snapshot(frame.body);
        if (!wire || wire->visit != grant->visit || wire->revision < grant->snapshotRevision)
            return fail(LobbyError::protocol);
        if (wire->revision < view.revision)
            return LobbyError::none;
        auto next = decode(*wire);
        if (!next || (view.start && next->start != view.start) ||
            (view.revision &&
             (next->capacity != view.capacity || next->minPlayers != view.minPlayers)) ||
            (wire->revision == view.revision && *next != view))
            return fail(LobbyError::protocol);
        const auto self = std::ranges::find(next->members, grant->actorId, &LobbyMember::id);
        if (self == next->members.end() || !self->connected || self->name != name)
            return fail(LobbyError::protocol);
        view = std::move(*next);
        snapshotBy = now + responseTimeout;
        if (state != State::leaving)
            state = State::joined;
        return LobbyError::none;
    }
};

LobbyClient::LobbyClient() : impl_(std::make_unique<Impl>()) {}
LobbyClient::~LobbyClient() = default;

LobbyError LobbyClient::join(const LobbyInvite &invite, std::string_view name) {
    auto &c = *impl_;
    if (c.state != State::idle && c.state != State::failed && c.state != State::disconnected)
        return LobbyError::invalid_state;
    if (!invite || !valid_ipv4_endpoint(invite.address))
        return LobbyError::invalid_invite;
    if (!valid_name(name))
        return LobbyError::invalid_name;
    c.reset(State::idle);
    c.name = name;
    c.address = invite.address;
    c.port = invite.port;
    return c.connect(invite.token);
}

LobbyError LobbyClient::poll(Clock::time_point now) {
    auto &c = *impl_;
    if (c.state == State::idle || c.state == State::failed || c.state == State::disconnected)
        return LobbyError::none;
    c.socket.pump_io();
    while (auto frame = c.socket.poll_frame()) {
        const auto result = c.receive(*frame, now);
        if (result != LobbyError::none || c.state == State::idle)
            return result;
    }
    if (!c.socket.is_connected() && !c.socket.is_connecting())
        return c.fail(c.socket.close_reason() == ConnectionClose::protocol
                          ? LobbyError::protocol
                          : LobbyError::connection);
    if (((c.pending || c.state == State::joining || c.state == State::reconnecting) &&
         now >= c.responseBy) ||
        (c.state == State::joined && now >= c.snapshotBy))
        return c.fail(LobbyError::timeout);
    return LobbyError::none;
}

LobbyError LobbyClient::set_ready(bool ready) {
    return impl_->submit(ready ? Action::ready : Action::unready);
}

void LobbyClient::disconnect() noexcept {
    impl_->reset(impl_->grant ? State::disconnected : State::idle);
}

LobbyError LobbyClient::reconnect() {
    if (impl_->state != State::disconnected)
        return LobbyError::invalid_state;
    return impl_->connect(0);
}

LobbyError LobbyClient::leave() {
    if (impl_->state == State::joined || impl_->state == State::leaving)
        return impl_->submit(Action::leave);
    impl_->reset(State::idle);
    return LobbyError::none;
}

LobbyClientState LobbyClient::state() const noexcept {
    return impl_->state;
}

std::uint64_t LobbyClient::member_id() const noexcept {
    return impl_->grant ? impl_->grant->actorId : 0;
}

const LobbySnapshot &LobbyClient::snapshot() const noexcept {
    return impl_->view;
}
} // namespace birch::net
#endif
