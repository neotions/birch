#include "campaign_client.hpp"
#include "../shared/identity/identity_provider.hpp"

#include "birch/weather.hpp"

#include <algorithm>
#include <deque>
#include <span>
#include <vector>
#include <limits>
#include <stdexcept>

namespace dangerous_cavern::campaign {
namespace {
using namespace birch::net;
using namespace std::chrono_literals;

constexpr auto joinTimeout = 4s;
constexpr auto snapshotTimeout = 3s;
constexpr auto reconnectTimeout = 4500ms;
constexpr auto reconnectDelay = 150ms;
// After a stall, generate at most 100 ms of catch-up input.
constexpr double maxInputCatchUpTicks = 12.0;
// Generated frames retained for a local predictor that hasn't drained them.
constexpr std::size_t maxProducedInputs = 240;
constexpr auto maxRetained = kDefaultReceiptCachePerPeer / 2;
constexpr std::size_t maxPending = 8;

bool valid_visit(VisitId visit) {
    return visit.incarnation != 0 &&
           (visit.instance == static_cast<std::uint64_t>(Area::brook) ||
            visit.instance == static_cast<std::uint64_t>(Area::descent));
}

Aim bounded_aim(Aim aim) {
    if (!std::isfinite(aim.yaw) || !std::isfinite(aim.pitch)) return {};
    constexpr auto pi = std::numbers::pi_v<float>;
    return {std::remainder(aim.yaw, 2.F * pi), std::clamp(aim.pitch, -.5F * pi, .5F * pi)};
}
} // namespace

struct Client::Impl {
    struct Snapshot {
        VisitId visit{};
        std::uint64_t revision{};
        PublicView shared;
        OwnerView owned;
    };
    struct Request {
        GameCommandEnvelope envelope;
        std::optional<GameCommandReceipt> receipt;
        bool resend{};
    };

    SessionLoopbackClient socket;
    std::optional<birch::identity::OpaqueInviteRef> address;
    std::optional<ControlGrant> grant;
    std::optional<Snapshot> snapshot;
    std::deque<Request> requests;
    std::optional<GameCommandReceipt> latest;
    ClientPhase phase{ClientPhase::idle};
    std::string error;
    Clock::time_point now{}, deadline{}, lastSnapshot{}, nextAttempt{}, lastInput{};
    Motion motion{};
    std::uint32_t inputSequence{};
    double inputCarry{};
    std::deque<InputFrame> produced;
    std::uint64_t snapshotsReceived{};
    std::uint64_t nextRequest{1};
    bool controls{}, cancelPending{}, awaitingBaseline{}, jumpEdge{}, slideEdge{};

    void restart_inputs() {
        // A new controller grant numbers its input from one again.
        inputSequence = 0;
        inputCarry = 0.0;
        lastInput = {};
        produced.clear();
        jumpEdge = slideEdge = false;
    }

    void reset() {
        socket.disconnect();
        address.reset();
        phase = ClientPhase::idle;
        error.clear();
        grant.reset();
        snapshot.reset();
        latest.reset();
        requests.clear();
        nextRequest = 1;
        motion = {};
        restart_inputs();
        snapshotsReceived = 0;
        lastSnapshot = {};
        controls = cancelPending = awaitingBaseline = false;
        now = Clock::now();
    }

    void fail(std::string_view message) {
        socket.disconnect();
        phase = ClientPhase::failed;
        error = message;
        controls = cancelPending = awaitingBaseline = false;
    }

    bool connect(std::string_view uri, std::string_view name) {
        reset();
        address = birch::identity::decode_opaque_invite(uri);
        if (!address || address->host != "127.0.0.1") {
            fail("Enter a valid Dangerous Cavern loopback invite.");
            return false;
        }
        if (!open() || !socket.enqueue_join(address->inviteToken,
                name.empty() ? "Adventurer" : name.substr(0, kMaxWireStringBytes))) {
            fail("No local Dangerous Cavern host is listening for this invite.");
            return false;
        }
        phase = ClientPhase::connecting;
        deadline = now + joinTimeout;
        return true;
    }

    bool open() {
        return address && socket.connect_nonblocking(address->host, address->port);
    }

    bool reconnect() {
        if (!grant || (phase != ClientPhase::playing && phase != ClientPhase::lobby)) return false;
        socket.disconnect();
        phase = ClientPhase::reconnecting;
        controls = cancelPending = awaitingBaseline = false;
        motion = Motion{motion.aim};
        jumpEdge = slideEdge = false;
        nextAttempt = now + reconnectDelay;
        deadline = now + reconnectTimeout;
        latest.reset();
        for (auto &request : requests) request.resend = !request.receipt;
        return true;
    }

    void pump_reconnect() {
        if (now >= deadline) {
            fail("The local host could not resume this session.");
            return;
        }
        if (socket.is_connected() || socket.is_connecting() || now < nextAttempt) return;
        nextAttempt = now + reconnectDelay;
        if (!open()) return;
        awaitingBaseline = false;
        if (!socket.enqueue_resume(grant->session, grant->resumeProof.token))
            socket.disconnect();
    }

    void receive_grant(const WireFrame &frame) {
        const auto fresh = decode_control_grant(frame.body);
        const bool pending = phase == ClientPhase::connecting || phase == ClientPhase::reconnecting;
        if (!pending || awaitingBaseline || !fresh || !fresh->session || !fresh->actorId ||
            !fresh->controlGeneration || !valid_visit(fresh->visit) || !fresh->resumeProof.token ||
            fresh->resumeProof.session != fresh->session ||
            fresh->resumeProof.controlGeneration != fresh->controlGeneration ||
            (grant && (fresh->session != grant->session || fresh->actorId != grant->actorId ||
                       fresh->controlGeneration <= grant->controlGeneration))) {
            fail("The local host sent an invalid campaign control grant.");
            return;
        }
        grant = fresh;
        awaitingBaseline = true;
        restart_inputs();
    }

    void receive_snapshot(const WireFrame &frame) {
        const auto packet = decode_game_snapshot(frame.body);
        if (!packet || !grant || !valid_visit(packet->visit)) {
            fail("The local host sent an invalid campaign snapshot.");
            return;
        }
        auto shared = decode_public(packet->publicPayload);
        auto owned = decode_owner(packet->privatePayload);
        if (!shared || !owned || owned->actor != grant->actorId ||
            packet->visit.instance != static_cast<std::uint64_t>(shared->area) ||
            (awaitingBaseline && (packet->visit != grant->visit || packet->revision < grant->snapshotRevision))) {
            fail("The local host did not provide compatible Dangerous Cavern campaign data.");
            return;
        }
        const auto hasBody = std::ranges::count(shared->players, owned->actor, &PlayerView::actor);
        if (hasBody != (owned->discipline != 0 ? 1 : 0)) {
            fail("The local host did not match the campaign player to its control grant.");
            return;
        }
        if (snapshot && !awaitingBaseline &&
            (packet->revision < snapshot->revision || shared->tick < snapshot->shared.tick ||
             (packet->visit != snapshot->visit && packet->visit.incarnation <= snapshot->visit.incarnation)))
            return;
        if (!awaitingBaseline && snapshot && packet->visit != snapshot->visit) {
            controls = cancelPending = false;
            motion = Motion{motion.aim};
            jumpEdge = slideEdge = false;
        }
        snapshot = Snapshot{packet->visit, packet->revision, std::move(*shared), std::move(*owned)};
        awaitingBaseline = false;
        lastSnapshot = now;
        ++snapshotsReceived;
        phase = snapshot->owned.discipline == 0 ? ClientPhase::lobby : ClientPhase::playing;
    }

    void receive_receipt(const WireFrame &frame) {
        const auto receipt = decode_game_receipt(frame.body);
        if (!receipt || !grant || receipt->session != grant->session) return;
        const auto request = std::ranges::find_if(requests, [&](const Request &req) {
            return req.envelope.requestId == receipt->requestId;
        });
        if (request == requests.end() || request->envelope.commandType != receipt->commandType ||
            request->envelope.visit != receipt->visit ||
            request->envelope.controlGeneration != receipt->controlGeneration)
            return;
        request->receipt = receipt;
        request->resend = false;
        // A replay is a valid completion for a known request, but is not a
        // fresh gameplay event for HUD sounds and feedback.
        if (!receipt->replayed) latest = receipt;
    }

    [[nodiscard]] bool playing_or_lobby() const noexcept {
        return phase == ClientPhase::playing || phase == ClientPhase::lobby;
    }

    void poll(Clock::time_point time) {
        now = time;
        if (phase == ClientPhase::idle || phase == ClientPhase::failed) return;
        if (phase == ClientPhase::reconnecting) pump_reconnect();
        socket.pump_io();
        while (const auto frame = socket.poll_frame()) {
            if (frame->type == kMsgControlGrant) receive_grant(*frame);
            else if (frame->type == kMsgGameSnapshot) receive_snapshot(*frame);
            else if (frame->type == kMsgGameReceipt) receive_receipt(*frame);
            else if (frame->type == kMsgSessionReject)
                fail(phase == ClientPhase::reconnecting
                    ? "The local host refused to resume this session."
                    : "The local host refused the invite or the party is full.");
            if (phase == ClientPhase::failed) return;
        }
        if (phase == ClientPhase::connecting &&
            (now >= deadline || (!socket.is_connected() && !socket.is_connecting()))) {
            fail("Could not join a Dangerous Cavern host at this loopback address.");
            return;
        }
        if (playing_or_lobby() && (!socket.is_connected() || now - lastSnapshot > snapshotTimeout)) {
            (void)reconnect();
            return;
        }
        if (!playing_or_lobby()) return;
        for (auto &request : requests)
            if (request.resend && socket.enqueue_command(request.envelope)) request.resend = false;
        if (cancelPending && send({Action::cancel, motion.aim}, true)) cancelPending = false;
        pump_inputs(now);
        socket.pump_io();
    }

    // One InputFrame per elapsed fixed tick while playing, neutral while
    // controls are off, so the host steps gravity and water exactly as a
    // local predictor does. Sent in order; also retained for that predictor.
    void pump_inputs(Clock::time_point time) {
        if (phase != ClientPhase::playing || !grant || !snapshot || !socket.is_connected()) {
            lastInput = {};
            inputCarry = 0.0;
            return;
        }
        if (lastInput == Clock::time_point{}) lastInput = time;
        if (time > lastInput) {
            inputCarry += std::chrono::duration<double>(time - lastInput).count() *
                          static_cast<double>(birch::kWorldTicksPerSecond);
            lastInput = time;
        }
        inputCarry = std::min(inputCarry, maxInputCatchUpTicks);
        std::vector<InputFrame> batch;
        while (inputCarry >= 1.0) {
            inputCarry -= 1.0;
            if (inputSequence == std::numeric_limits<std::uint32_t>::max()) {
                (void)reconnect();
                return;
            }
            const auto held = controls ? motion : Motion{motion.aim};
            batch.push_back(InputFrame::from(++inputSequence, held, std::exchange(jumpEdge, false),
                                             std::exchange(slideEdge, false)));
        }
        if (batch.empty()) return;
        for (std::size_t first = 0; first < batch.size(); first += wire::maxInputBatch) {
            const auto chunk = std::span{batch}.subspan(first, std::min(wire::maxInputBatch, batch.size() - first));
            // A chunk the socket refuses is never applied; the host's ack then
            // moves past it and the predictor corrects to the host pose.
            (void)socket.enqueue_actor_input({grant->controlGeneration, snapshot->visit, chunk.back().sequence,
                                              encode_inputs(chunk)});
        }
        produced.insert(produced.end(), batch.begin(), batch.end());
        while (produced.size() > maxProducedInputs) produced.pop_front();
        socket.pump_io();
    }

    void set_controls(bool enabled) {
        enabled = enabled && phase == ClientPhase::playing;
        if (controls == enabled) return;
        controls = enabled;
        if (!controls) {
            motion = Motion{motion.aim};
            jumpEdge = slideEdge = false;
            cancelPending = true;
        }
    }

    std::optional<CommandRequestId> send(Intent intent, bool allowWithoutMovement = false) {
        if (!snapshot || !grant || !socket.is_connected() ||
            (phase == ClientPhase::lobby ? intent.action != Action::choose_discipline
                : phase != ClientPhase::playing || (!controls && !allowWithoutMovement) ||
                    intent.action == Action::choose_discipline))
            return {};
        if (static_cast<std::size_t>(std::ranges::count_if(requests, [](const Request &r) { return !r.receipt; }))
                >= maxPending && intent.action != Action::cancel)
            return {};
        while (requests.size() >= maxRetained) {
            const auto completed = std::ranges::find_if(requests, [](const Request &r) { return r.receipt.has_value(); });
            if (completed == requests.end()) return {};
            requests.erase(completed);
        }
        intent.aim = bounded_aim(intent.aim);
        auto payload = encode(intent);
        if (!decode_intent(payload) || nextRequest == std::numeric_limits<std::uint64_t>::max()) return {};
        GameCommandEnvelope envelope{actionCommand, CommandRequestId{nextRequest}, grant->controlGeneration,
                                     snapshot->visit, std::move(payload)};
        if (!socket.enqueue_command(envelope)) return {};
        ++nextRequest;
        const auto id = envelope.requestId;
        requests.push_back({std::move(envelope), {}, false});
        return id;
    }
};

Client::Client() : impl_(std::make_unique<Impl>()) {}
Client::~Client() = default;
bool Client::connect(std::string_view invite, std::string_view name) { return impl_->connect(invite, name); }
void Client::disconnect() { impl_->reset(); }
bool Client::reconnect() { return impl_->reconnect(); }
void Client::poll(Clock::time_point now) { impl_->poll(now); }
ClientPhase Client::phase() const noexcept { return impl_->phase; }
std::string_view Client::error() const noexcept { return impl_->error; }
const PublicView *Client::public_view() const noexcept {
    return impl_->snapshot ? &impl_->snapshot->shared : nullptr;
}
const OwnerView *Client::owner_view() const noexcept {
    return impl_->snapshot ? &impl_->snapshot->owned : nullptr;
}
Client::Clock::time_point Client::last_snapshot_poll() const noexcept { return impl_->lastSnapshot; }
std::uint64_t Client::snapshots_received() const noexcept { return impl_->snapshotsReceived; }
VisitId Client::visit() const noexcept { return impl_->snapshot ? impl_->snapshot->visit : VisitId{}; }
std::uint64_t Client::control_generation() const noexcept { return impl_->grant ? impl_->grant->controlGeneration : 0U; }
void Client::set_controls(bool enabled) { impl_->set_controls(enabled); }
void Client::set_motion(Motion motion) {
    if (!impl_->controls) return;
    motion.aim = bounded_aim(motion.aim);
    if (std::isfinite(motion.forward) && std::abs(motion.forward) <= 1.F &&
        std::isfinite(motion.right) && std::abs(motion.right) <= 1.F &&
        std::isfinite(motion.vertical) && std::abs(motion.vertical) <= 1.F)
        impl_->motion = motion;
}
void Client::request_jump() { if (impl_->controls) impl_->jumpEdge = true; }
void Client::request_slide() { if (impl_->controls) impl_->slideEdge = true; }
void Client::pump_inputs(Clock::time_point now) {
    impl_->now = std::max(impl_->now, now);
    impl_->pump_inputs(now);
}
double Client::input_phase() const noexcept { return std::clamp(impl_->inputCarry, 0.0, 1.0); }
std::vector<InputFrame> Client::take_inputs() {
    std::vector<InputFrame> frames(impl_->produced.begin(), impl_->produced.end());
    impl_->produced.clear();
    return frames;
}
std::optional<CommandRequestId> Client::send(Intent intent) { return impl_->send(intent); }
std::optional<CommandRequestId> Client::send_ui(Intent intent) {
    if (intent.action != Action::select_slot && intent.action != Action::toggle_shield) return {};
    return impl_->send(intent, true);
}
const GameCommandReceipt *Client::receipt(CommandRequestId id) const noexcept {
    const auto found = std::ranges::find_if(impl_->requests, [&](const Impl::Request &r) { return r.envelope.requestId == id; });
    return found != impl_->requests.end() && found->receipt ? &*found->receipt : nullptr;
}
const GameCommandReceipt *Client::latest_receipt() const noexcept { return impl_->latest ? &*impl_->latest : nullptr; }
bool Client::replay(CommandRequestId id) {
    auto &client = *impl_;
    if (!client.playing_or_lobby() || !client.socket.is_connected()) return false;
    const auto found = std::ranges::find_if(client.requests, [&](const Impl::Request &r) { return r.envelope.requestId == id; });
    if (found == client.requests.end() || !client.socket.enqueue_command(found->envelope)) return false;
    found->receipt.reset();
    return true;
}

} // namespace dangerous_cavern::campaign
