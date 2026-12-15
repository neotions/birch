#include "campaign_client.hpp"
#include "../shared/identity/identity_provider.hpp"
#include "diagnostics.hpp"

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

constexpr auto joinTimeout = 10s;
constexpr auto snapshotTimeout = 3s;
constexpr auto reconnectTimeout = 10s;
constexpr auto reconnectDelay = 250ms;
// After a stall, generate at most 100 ms of catch-up input.
constexpr double maxInputCatchUpTicks = 12.0;
// Generated frames retained for a local predictor that hasn't drained them.
constexpr std::size_t maxProducedInputs = 240;
constexpr auto maxRetained = kDefaultReceiptCachePerPeer / 2;
constexpr std::size_t maxPending = 8;

bool valid_visit(VisitId visit) {
    return visit.incarnation != 0 &&
           (visit.instance == static_cast<std::uint64_t>(Area::brook) ||
            visit.instance == static_cast<std::uint64_t>(Area::cave) ||
            visit.instance == static_cast<std::uint64_t>(Area::dimension));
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
    Clock::time_point attemptDeadline{};
    std::uint64_t connectionNumber{}, reconnectFrom{};
    unsigned attempts{};
    bool closeReported{};
    Motion motion{};
    // Each axis has a positive and negative physical key. Latch a press
    // until its first tick so a down/up pair inside that tick is retained.
    struct MovementAxis {
        unsigned held{}, pressed{};
        float other{};

        static float direction(unsigned keys) noexcept {
            return static_cast<float>(keys & 1U) - static_cast<float>((keys >> 1U) & 1U);
        }
        float edge(int key, bool down) noexcept {
            const auto bit = key > 0 ? 1U : 2U;
            if (down) {
                held |= bit;
                pressed |= bit;
            } else {
                held &= ~bit;
            }
            return std::clamp(other + direction(held), -1.F, 1.F);
        }
        float consume(float axis) noexcept {
            const auto edge = direction(std::exchange(pressed, 0U));
            return axis == 0.F && held == 0 ? edge : axis;
        }
    } forwardKeys, rightKeys;
    std::uint32_t inputSequence{};
    double inputCarry{};
    std::deque<InputFrame> produced;
    std::uint64_t snapshotsReceived{};
    std::uint64_t nextRequest{1};
    bool tcpEstablished{};
    bool controls{}, cancelPending{}, awaitingBaseline{}, jumpEdge{}, slideEdge{};

    void clear_edges() {
        forwardKeys = rightKeys = {};
        jumpEdge = slideEdge = false;
    }

    void restart_inputs() {
        // A new controller grant numbers its input from one again.
        inputSequence = 0;
        inputCarry = 0.0;
        lastInput = {};
        produced.clear();
        clear_edges();
    }

    void reset() {
        if (socket.is_connected() || socket.is_connecting())
            report_close("left");
        socket.disconnect();
        address.reset();
        phase = ClientPhase::idle;
        error.clear();
        grant.reset();
        snapshot.reset();
        latest.reset();
        tcpEstablished = false;
        requests.clear();
        nextRequest = 1;
        motion = {};
        restart_inputs();
        snapshotsReceived = 0;
        lastSnapshot = {};
        connectionNumber = reconnectFrom = 0;
        controls = cancelPending = awaitingBaseline = false;
        now = Clock::now();
    }

    void trace(std::string_view event, unsigned code = 0) const {
        if (!connectionNumber)
            return;
        const auto snapshotAge =
            lastSnapshot == Clock::time_point{}
                ? -1LL
                : std::chrono::duration_cast<std::chrono::milliseconds>(now - lastSnapshot).count();
        diagnostic_trace::record("client", connectionNumber, event, code, snapshotAge, attempts,
                                 reconnectFrom);
    }

    void report_close(std::string_view event) {
        if (closeReported)
            return;
        closeReported = true;
        trace(event, static_cast<unsigned>(socket.close_reason()));
    }

    void fail(std::string_view message) {
        socket.disconnect();
        phase = ClientPhase::failed;
        error = message;
        controls = cancelPending = awaitingBaseline = false;
    }

    // Never include a bearer token in a diagnostic. When a socket disappears
    // during its first pump we cannot distinguish refusal from an immediate
    // close, so describe what was observed, not a guessed firewall rule.
    void join_failed() {
        const auto endpoint = address->host + ":" + std::to_string(address->port);
        const bool loopback = address->host.starts_with("127.");
        if (awaitingBaseline) {
            fail(socket.is_connected() ? "Joined " + endpoint + " but timed out waiting for world data."
                                       : "Connection to " + endpoint + " ended before world data arrived.");
        } else if (tcpEstablished) {
            if (socket.is_connected())
                fail("TCP connected to " + endpoint + " but the host did not answer in time.");
            else
                fail("TCP connection to " + endpoint + " closed before admission. Check the host's --allow address.");
        } else if (loopback) {
            fail("Could not reach " + endpoint + ". This invite works only on the host PC.");
        } else if (socket.is_connecting()) {
            fail("TCP timed out at " + endpoint + ". Check the address, port forwarding and firewall.");
        } else {
            fail("Could not establish TCP with " + endpoint + ". Check the listener, port and --allow address.");
        }
    }

    void rejected(const WireFrame &frame) {
        // Resume and initial admission have different reason enums.
        if (phase == ClientPhase::reconnecting) {
            if (frame.body.size() == 1)
                trace("resume-rejected", std::to_integer<unsigned>(frame.body.front()));
            fail("The host refused to resume this session.");
            return;
        }
        if (frame.body.size() == 1) {
            switch (static_cast<AdmitStatus>(std::to_integer<std::uint8_t>(frame.body.front()))) {
            case AdmitStatus::rejected_invalid_invite:
                return fail("The host rejected this invite. Copy the current invite from the running server.");
            case AdmitStatus::rejected_expired_invite:
                return fail("This invite has expired. Ask the host for a new one.");
            case AdmitStatus::rejected_invite_exhausted:
                return fail("This invite has reached its use limit.");
            case AdmitStatus::rejected_session_full:
                return fail("The party is full. Disconnected players keep their place for 15 seconds.");
            case AdmitStatus::admitted: break;
            }
        }
        fail("The host declined this connection.");
    }

    bool connect(std::string_view uri, std::string_view name) {
        reset();
        if (uri.size() <= 128) address = birch::identity::decode_opaque_invite(uri);
        if (!address || !valid_ipv4_endpoint(address->host)) {
            fail("Enter a Dangerous Cavern invite with a numeric IPv4 address.");
            return false;
        }
        attempts = 0;
        if (!open()) {
            join_failed();
            return false;
        }
        tcpEstablished = socket.is_connected() && !socket.is_connecting();
        if (!socket.enqueue_join(address->inviteToken, name.empty() ? "Adventurer" : name.substr(0, kMaxWireStringBytes))) {
            fail("Could not queue the join request. Try connecting again.");
            return false;
        }
        phase = ClientPhase::connecting;
        deadline = now + joinTimeout;
        return true;
    }

    bool open() {
        connectionNumber = diagnostic_trace::enabled() ? diagnostic_trace::number() : 0;
        closeReported = false;
        trace("attempt");
        if (address && socket.connect_nonblocking(address->host, address->port) &&
            (!connectionNumber || socket.enqueue_connection_number(connectionNumber)))
            return true;
        report_close("open-failed");
        socket.disconnect();
        return false;
    }

    bool reconnect(std::string_view cause = "requested") {
        if (!grant || (phase != ClientPhase::playing && phase != ClientPhase::lobby)) return false;
        report_close(cause);
        reconnectFrom = connectionNumber;
        attempts = 0;
        socket.disconnect();
        phase = ClientPhase::reconnecting;
        controls = cancelPending = awaitingBaseline = false;
        motion = Motion{motion.aim};
        produced.clear();
        clear_edges();
        nextAttempt = now + reconnectDelay;
        deadline = now + reconnectTimeout;
        latest.reset();
        for (auto &request : requests) request.resend = !request.receipt;
        return true;
    }

    void pump_reconnect() {
        if (now >= deadline) {
            report_close("resume-deadline");
            trace("resume-timeout");
            fail("The host could not resume this session.");
            return;
        }
        // The host spends the proof on admission. A delayed grant on an
        // established connection can still succeed until the overall deadline.
        if (socket.is_connected() && !socket.is_connecting())
            return;
        if (socket.is_connecting()) {
            if (now < attemptDeadline)
                return;
            report_close("attempt-timeout");
            socket.disconnect();
        } else if (attempts) {
            report_close("transport-closed");
        }
        if (now < nextAttempt)
            return;
        nextAttempt = now + reconnectDelay;
        attemptDeadline = now + snapshotTimeout;
        ++attempts;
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
            fail("The host sent an invalid campaign control grant.");
            return;
        }
        grant = fresh;
        trace("grant");
        awaitingBaseline = true;
        restart_inputs();
    }

    void receive_snapshot(const WireFrame &frame) {
        const auto packet = decode_game_snapshot(frame.body);
        if (!packet || !grant || !valid_visit(packet->visit)) {
            fail("The host sent an invalid campaign snapshot.");
            return;
        }
        auto shared = decode_public(packet->publicPayload);
        auto owned = decode_owner(packet->privatePayload);
        if (!shared || !owned || owned->actor != grant->actorId ||
            packet->visit.instance != static_cast<std::uint64_t>(shared->area) ||
            (awaitingBaseline && (packet->visit != grant->visit || packet->revision < grant->snapshotRevision))) {
            fail("The host did not provide compatible Dangerous Cavern campaign data.");
            return;
        }
        const auto hasBody = std::ranges::count(shared->players, owned->actor, &PlayerView::actor);
        if (hasBody != (owned->discipline != 0 ? 1 : 0)) {
            fail("The host did not match the campaign player to its control grant.");
            return;
        }
        if (snapshot && !awaitingBaseline &&
            (packet->revision < snapshot->revision || shared->tick < snapshot->shared.tick ||
             (packet->visit != snapshot->visit && packet->visit.incarnation <= snapshot->visit.incarnation)))
            return;
        if (!awaitingBaseline && snapshot &&
            (packet->visit != snapshot->visit || owned->life != snapshot->owned.life ||
             (owned->travelPending && !snapshot->owned.travelPending))) {
            produced.clear();
            inputCarry = 0.0;
            lastInput = {};
            controls = cancelPending = false;
            motion = Motion{motion.aim};
            clear_edges();
        }
        // Before the window accepts mouse input, neutral movement packets
        // must carry the authority's saved facing, including after a transfer.
        if (hasBody && (awaitingBaseline || !snapshot || !snapshot->owned.discipline ||
                        packet->visit != snapshot->visit || owned->life != snapshot->owned.life)) {
            const auto self = std::ranges::find(shared->players, owned->actor, &PlayerView::actor);
            motion.aim = self->aim;
        }
        if (awaitingBaseline)
            trace(phase == ClientPhase::reconnecting ? "resume-baseline" : "join-baseline");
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

    void pump_network(Clock::time_point time) {
        now = std::max(now, time);
        if (phase == ClientPhase::idle || phase == ClientPhase::failed) return;
        socket.pump_io();
        if (phase == ClientPhase::connecting && socket.is_connected() && !socket.is_connecting())
            tcpEstablished = true;
        while (const auto frame = socket.poll_frame()) {
            if (frame->type == kMsgControlGrant) receive_grant(*frame);
            else if (frame->type == kMsgGameSnapshot) receive_snapshot(*frame);
            else if (frame->type == kMsgGameReceipt) receive_receipt(*frame);
            else if (frame->type == kMsgSessionReject) rejected(*frame);
            if (phase == ClientPhase::failed) return;
        }
        if (phase == ClientPhase::connecting &&
            (now >= deadline || (!socket.is_connected() && !socket.is_connecting()))) {
            report_close(now >= deadline ? "join-timeout" : "transport-closed");
            join_failed();
            return;
        }
        if (phase == ClientPhase::reconnecting) {
            pump_reconnect();
            socket.pump_io();
            return;
        }
        if (playing_or_lobby() && (!socket.is_connected() || now - lastSnapshot > snapshotTimeout)) {
            (void)reconnect(socket.is_connected() ? "snapshot-timeout" : "transport-closed");
            return;
        }
        if (!playing_or_lobby()) return;
        for (auto &request : requests)
            if (request.resend && socket.enqueue_command(request.envelope)) request.resend = false;
        if (cancelPending && send({Action::cancel, motion.aim}, true)) cancelPending = false;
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
            auto held = controls ? motion : Motion{motion.aim};
            held.forward = forwardKeys.consume(held.forward);
            held.right = rightKeys.consume(held.right);
            batch.push_back(InputFrame::from(++inputSequence, held, std::exchange(jumpEdge, false),
                                             std::exchange(slideEdge, false)));
            batch.back().life = snapshot->owned.life;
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

    void set_motion(Motion sample, DirectionKeys held = {}) {
        if (!controls)
            return;
        sample.aim = bounded_aim(sample.aim);
        const auto axis = [](float value) {
            return std::isfinite(value) && std::abs(value) <= 1.F;
        };
        if (!axis(sample.forward) || !axis(sample.right) || !axis(sample.vertical))
            return;
        const auto combine = [](MovementAxis &state, bool positive, bool negative, float stick) {
            state.held = unsigned(positive) | (unsigned(negative) << 1U);
            state.other = stick;
            return std::clamp(stick + MovementAxis::direction(state.held), -1.F, 1.F);
        };
        sample.forward = combine(forwardKeys, held.forward, held.back, sample.forward);
        sample.right = combine(rightKeys, held.right, held.left, sample.right);
        motion = sample;
    }

    void movement_edge(int forward, int right, bool pressed, Clock::time_point when) {
        if (!controls)
            return;
        pump_inputs(when);
        if (!controls)
            return; // A pump can retire an exhausted controller.
        if (forward == 1 || forward == -1)
            motion.forward = forwardKeys.edge(forward, pressed);
        if (right == 1 || right == -1)
            motion.right = rightKeys.edge(right, pressed);
    }

    void set_controls(bool enabled) {
        enabled = enabled && phase == ClientPhase::playing && snapshot && !snapshot->owned.travelPending;
        if (controls == enabled) return;
        controls = enabled;
        if (!controls) {
            motion = Motion{motion.aim};
            clear_edges();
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
        intent.life = snapshot->owned.life;
        intent.generation = snapshot->shared.expedition.generation;
        intent.attempt = snapshot->shared.expedition.attempt;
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
void Client::poll(Clock::time_point now) {
    pump_network(now);
    pump_inputs(now);
}
void Client::pump_network(Clock::time_point now) {
    impl_->pump_network(now);
}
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
    impl_->set_motion(motion);
}
void Client::sample_motion(Motion motion, DirectionKeys held, Clock::time_point when) {
    pump_inputs(when);
    impl_->set_motion(motion, held);
}
void Client::movement_edge(int forward, int right, bool pressed, Clock::time_point when) {
    impl_->movement_edge(forward, right, pressed, when);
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
    if (intent.action != Action::select_slot && intent.action != Action::toggle_shield &&
        intent.action != Action::reply && intent.action != Action::loot && intent.action != Action::travel_orb && intent.action != Action::skip_scene && intent.action!=Action::arrived &&
        intent.action != Action::discard && intent.action != Action::accept && intent.action != Action::eat && intent.action != Action::share && intent.action != Action::buy && intent.action != Action::assign && intent.action != Action::drink) return {};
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
