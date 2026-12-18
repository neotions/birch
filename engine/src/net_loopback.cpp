#include "birch/net_loopback.hpp"

#include <algorithm>
#include <chrono>
#include <set>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__linux__)
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace birch::net {
namespace {

void put_u8(std::vector<std::byte> &out, std::uint8_t v) { out.push_back(static_cast<std::byte>(v)); }
void put_u16(std::vector<std::byte> &out, std::uint16_t v) {
    out.push_back(static_cast<std::byte>(v & 0xFFU));
    out.push_back(static_cast<std::byte>((v >> 8) & 0xFFU));
}
void put_u32(std::vector<std::byte> &out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}
void put_u64(std::vector<std::byte> &out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i)
        out.push_back(static_cast<std::byte>((v >> (i * 8)) & 0xFFU));
}
void put_str(std::vector<std::byte> &out, std::string_view s) {
    const auto len = static_cast<std::uint16_t>(std::min(s.size(), kMaxWireStringBytes));
    put_u16(out, len);
    for (std::size_t i = 0; i < len; ++i)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(s[i])));
}
void put_bytes(std::vector<std::byte> &out, std::span<const std::byte> b, std::size_t cap) {
    const auto len = static_cast<std::uint16_t>(std::min(b.size(), cap));
    put_u16(out, len);
    out.insert(out.end(), b.begin(), b.begin() + len);
}

struct Reader {
    std::span<const std::byte> data;
    std::size_t off{0};
    [[nodiscard]] bool has(std::size_t n) const noexcept { return off <= data.size() && n <= data.size() - off; }
    [[nodiscard]] std::optional<std::uint8_t> u8() noexcept {
        if (!has(1)) return std::nullopt;
        return std::to_integer<std::uint8_t>(data[off++]);
    }
    [[nodiscard]] std::optional<std::uint16_t> u16() noexcept {
        if (!has(2)) return std::nullopt;
        const std::uint16_t v = static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[off])) |
                                static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[off + 1]) << 8);
        off += 2;
        return v;
    }
    [[nodiscard]] std::optional<std::uint32_t> u32() noexcept {
        if (!has(4)) return std::nullopt;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[off + i])) << (i * 8);
        off += 4;
        return v;
    }
    [[nodiscard]] std::optional<std::uint64_t> u64() noexcept {
        if (!has(8)) return std::nullopt;
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(data[off + i])) << (i * 8);
        off += 8;
        return v;
    }
    [[nodiscard]] std::optional<std::string> str() {
        const auto len = u16();
        if (!len || *len > kMaxWireStringBytes || !has(*len)) return std::nullopt;
        std::string s(*len, '\0');
        for (std::size_t i = 0; i < *len; ++i)
            s[i] = static_cast<char>(std::to_integer<unsigned char>(data[off + i]));
        off += *len;
        return s;
    }
    [[nodiscard]] std::optional<std::vector<std::byte>> bytes(std::size_t cap) {
        const auto len = u16();
        if (!len || *len > cap || !has(*len)) return std::nullopt;
        std::vector<std::byte> out(data.begin() + static_cast<std::ptrdiff_t>(off),
                                   data.begin() + static_cast<std::ptrdiff_t>(off + *len));
        off += *len;
        return out;
    }
    [[nodiscard]] bool end() const noexcept { return off == data.size(); }
};

} // namespace

std::vector<std::byte> encode_guest_join(const GuestJoinWire &msg) {
    std::vector<std::byte> out;
    put_u64(out, msg.inviteToken);
    put_str(out, msg.displayName);
    return out;
}

std::optional<GuestJoinWire> decode_guest_join(std::span<const std::byte> body) {
    Reader r{body};
    const auto tok = r.u64();
    const auto name = r.str();
    if (!tok || !name || !r.end()) return std::nullopt;
    return GuestJoinWire{*tok, *name};
}

std::vector<std::byte> encode_guest_resume(const GuestResumeWire &msg) {
    std::vector<std::byte> out;
    put_u64(out, msg.session.value);
    put_u64(out, msg.resumeToken);
    return out;
}

std::optional<GuestResumeWire> decode_guest_resume(std::span<const std::byte> body) {
    Reader r{body};
    const auto sid = r.u64();
    const auto tok = r.u64();
    if (!sid || !tok || !r.end()) return std::nullopt;
    return GuestResumeWire{SessionId{*sid}, *tok};
}

std::vector<std::byte> encode_control_grant(const ControlGrant &grant) {
    std::vector<std::byte> out;
    put_u64(out, grant.session.value);
    put_u64(out, grant.actorId);
    put_u64(out, grant.controlGeneration);
    put_u64(out, grant.visit.instance);
    put_u64(out, grant.visit.incarnation);
    put_u64(out, grant.snapshotRevision);
    put_str(out, grant.displayName);
    put_u64(out, grant.resumeProof.token);
    put_u64(out, grant.resumeProof.expiresAtTick);
    return out;
}

std::optional<ControlGrant> decode_control_grant(std::span<const std::byte> body) {
    Reader r{body};
    const auto sid = r.u64();
    const auto aid = r.u64();
    const auto gen = r.u64();
    const auto inst = r.u64();
    const auto inc = r.u64();
    const auto rev = r.u64();
    const auto name = r.str();
    const auto rtok = r.u64();
    const auto rexp = r.u64();
    if (!sid || !aid || !gen || !inst || !inc || !rev || !name || !rtok || !rexp || !r.end())
        return std::nullopt;
    return ControlGrant{
        SessionId{*sid}, *aid, *gen, VisitId{*inst, *inc}, *rev, *name,
        ResumeProof{SessionId{*sid}, *rtok, *gen, *rexp},
    };
}

std::vector<std::byte> encode_game_command(const GameCommandEnvelope &env) {
    std::vector<std::byte> out;
    put_u16(out, env.commandType);
    put_u64(out, env.requestId.value);
    put_u64(out, env.controlGeneration);
    put_u64(out, env.visit.instance);
    put_u64(out, env.visit.incarnation);
    put_bytes(out, env.payload, kMaxCommandPayloadBytes);
    return out;
}

std::optional<GameCommandEnvelope> decode_game_command(std::span<const std::byte> body) {
    Reader r{body};
    const auto type = r.u16();
    const auto req = r.u64();
    const auto gen = r.u64();
    const auto inst = r.u64();
    const auto inc = r.u64();
    const auto payload = r.bytes(kMaxCommandPayloadBytes);
    if (!type || !req || !gen || !inst || !inc || !payload || !r.end())
        return std::nullopt;
    return GameCommandEnvelope{*type, CommandRequestId{*req}, *gen, VisitId{*inst, *inc}, *payload};
}

std::vector<std::byte> encode_game_receipt(const GameCommandReceipt &receipt) {
    std::vector<std::byte> out;
    put_u64(out, receipt.session.value);
    put_u64(out, receipt.requestId.value);
    put_u16(out, receipt.commandType);
    put_u64(out, receipt.controlGeneration);
    put_u64(out, receipt.visit.instance);
    put_u64(out, receipt.visit.incarnation);
    put_u64(out, receipt.committedTick);
    put_u64(out, receipt.snapshotRevision);
    put_u8(out, static_cast<std::uint8_t>(receipt.status));
    put_u64(out, receipt.targetId);
    put_u8(out, receipt.replayed ? 1U : 0U);
    put_str(out, receipt.detail);
    return out;
}

std::optional<GameCommandReceipt> decode_game_receipt(std::span<const std::byte> body) {
    Reader r{body};
    const auto sid = r.u64();
    const auto req = r.u64();
    const auto type = r.u16();
    const auto gen = r.u64();
    const auto inst = r.u64();
    const auto inc = r.u64();
    const auto tick = r.u64();
    const auto rev = r.u64();
    const auto st = r.u8();
    const auto target = r.u64();
    const auto rep = r.u8();
    const auto detail = r.str();
    if (!sid || !req || !type || !gen || !inst || !inc || !tick || !rev || !st || !target || !rep || !detail || !r.end())
        return std::nullopt;
    return GameCommandReceipt{
        SessionId{*sid}, CommandRequestId{*req}, *type, *gen, VisitId{*inst, *inc}, *tick, *rev,
        static_cast<CommandStatus>(*st), *target, *detail, *rep != 0,
    };
}

std::vector<std::byte> encode_game_snapshot(const GameSnapshotWire &snap) {
    std::vector<std::byte> out;
    put_u64(out, snap.revision);
    put_u64(out, snap.visit.instance);
    put_u64(out, snap.visit.incarnation);
    put_bytes(out, snap.publicPayload, 4096);
    put_bytes(out, snap.privatePayload, 4096);
    return out;
}

std::optional<GameSnapshotWire> decode_game_snapshot(std::span<const std::byte> body) {
    Reader r{body};
    const auto rev = r.u64();
    const auto inst = r.u64();
    const auto inc = r.u64();
    const auto pub = r.bytes(4096);
    const auto priv = r.bytes(4096);
    if (!rev || !inst || !inc || !pub || !priv || !r.end())
        return std::nullopt;
    return GameSnapshotWire{*rev, VisitId{*inst, *inc}, *pub, *priv};
}

std::vector<std::byte> encode_actor_input(const ActorInputWire &input) {
    std::vector<std::byte> out;
    put_u64(out, input.controlGeneration);
    put_u64(out, input.visit.instance);
    put_u64(out, input.visit.incarnation);
    put_u32(out, input.sequence);
    put_bytes(out, input.payload, kMaxCommandPayloadBytes);
    return out;
}

std::optional<ActorInputWire> decode_actor_input(std::span<const std::byte> body) {
    Reader r{body};
    const auto gen = r.u64();
    const auto inst = r.u64();
    const auto inc = r.u64();
    const auto seq = r.u32();
    const auto payload = r.bytes(kMaxCommandPayloadBytes);
    if (!gen || !inst || !inc || !seq || !payload || !r.end())
        return std::nullopt;
    return ActorInputWire{*gen, VisitId{*inst, *inc}, *seq, *payload};
}

#if defined(_WIN32) || defined(__linux__)

namespace {

#ifdef _WIN32
using Socket = SOCKET;
using SocketLength = int;
constexpr auto invalidSocket = INVALID_SOCKET;

bool initialize_sockets() {
    static bool initialized = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return initialized;
}

void close_socket(Socket sock) { closesocket(sock); }
Socket tcp_socket() { return socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); }
bool secure_socket(Socket) { return true; }
bool set_socket_nonblocking(Socket sock, bool enabled) {
    u_long mode = enabled ? 1UL : 0UL;
    return ioctlsocket(sock, FIONBIO, &mode) == 0;
}
bool socket_retry() {
    const auto error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
}
bool connect_pending() {
    const auto error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
}
constexpr int listenerReuse = SO_EXCLUSIVEADDRUSE;
constexpr int sendFlags = 0;
#else
using Socket = int;
using SocketLength = socklen_t;
constexpr auto invalidSocket = -1;

bool initialize_sockets() { return true; }
void close_socket(Socket sock) { (void)close(sock); }
Socket tcp_socket() { return socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP); }
bool secure_socket(Socket sock) { return fcntl(sock, F_SETFD, FD_CLOEXEC) == 0; }
bool set_socket_nonblocking(Socket sock, bool enabled) {
    const auto flags = fcntl(sock, F_GETFL);
    return flags >= 0 && fcntl(sock, F_SETFL, enabled ? flags | O_NONBLOCK : flags & ~O_NONBLOCK) == 0;
}
bool socket_retry() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
bool connect_pending() { return errno == EINPROGRESS || errno == EINTR; }
constexpr int listenerReuse = SO_REUSEADDR;
// A peer leaving during a send must not terminate the campaign process.
constexpr int sendFlags = MSG_NOSIGNAL;
#endif

int await_socket(Socket sock, bool writable, int timeoutMs) {
#ifdef _WIN32
    fd_set interests, errors;
    FD_ZERO(&interests);
    FD_ZERO(&errors);
    FD_SET(sock, &interests);
    FD_SET(sock, &errors);
    timeval timeout{timeoutMs / 1000, (timeoutMs % 1000) * 1000L};
    const auto ready = select(0, writable ? nullptr : &interests, writable ? &interests : nullptr,
                              &errors, &timeout);
    if (ready < 0 || FD_ISSET(sock, &errors))
        return -1;
    return ready && FD_ISSET(sock, &interests) ? 1 : 0;
#else
    // poll avoids FD_SETSIZE limits and reports EOF and pending connect errors.
    pollfd item{sock, static_cast<short>(writable ? POLLOUT : POLLIN), 0};
    const auto ready = poll(&item, 1, timeoutMs);
    return ready < 0 && errno == EINTR ? 0 : ready;
#endif
}

bool parse_address(std::string_view text, in_addr &address) {
    if (text.empty() || text.size() > 15 || text.find('\0') != std::string_view::npos ||
        inet_pton(AF_INET, std::string(text).c_str(), &address) != 1)
        return false;
    const auto first = ntohl(address.s_addr) >> 24U;
    return first > 0 && first < 224;
}

void disable_nagle(Socket sock) {
    const int nodelay = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&nodelay), sizeof(nodelay));
}

bool configure_nonblocking(Socket s) {
    if (!secure_socket(s) || !set_socket_nonblocking(s, true))
        return false;
    disable_nagle(s);
    return true;
}

bool send_all_blocking(Socket s, std::span<const std::byte> data) {
    std::size_t sent = 0;
    while (sent < data.size()) {
        const auto n = send(s, reinterpret_cast<const char *>(data.data() + sent),
                            static_cast<int>(data.size() - sent), sendFlags);
        if (n <= 0)
            return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

} // namespace

bool valid_ipv4_endpoint(std::string_view host) {
    in_addr address{};
    return parse_address(host, address);
}

struct SessionLoopbackServer::Impl {
    struct Peer {
        Socket sock{invalidSocket};
        std::optional<SessionId> session{};
        FrameStreamReader rx{kMaxPeerRxBytes};
        FrameStreamWriter tx{kMaxPeerTxBytes};
        std::uint64_t bytesIn{0};
        std::uint64_t bytesOut{0};
        std::uint64_t lastSentRevision{0};
        std::uint32_t lastInputSeq{0};
        std::chrono::steady_clock::time_point admittedBy{std::chrono::steady_clock::now() + std::chrono::seconds(6)};
        unsigned handshakeAttempts{};
        std::uint64_t connectionNumber{};
        ConnectionClose closeReason{};
        bool closed{false};

        void close(ConnectionClose reason) noexcept {
            if (!closed) closeReason = reason;
            closed = true;
        }
    };

    SessionScheduler &scheduler;
    AdmitCallback onAdmit;
    SnapshotBuilder onSnapshot;
    InputCallback onInput;
    ConnectionObserver observe;
    Socket listenSock{invalidSocket};
    in_addr bound{};
    std::optional<in_addr> allowed{};
    std::vector<Peer> peers{};
    std::uint64_t retiredIn{}, retiredOut{};
    std::set<std::uint64_t> dropNextReceiptSessions{};

    void report(const Peer &peer, ConnectionEvent event, std::uint8_t rejection = 0) const {
        if (observe && peer.connectionNumber)
            observe({peer.connectionNumber, event, peer.closeReason, rejection,
                     peer.session ? scheduler.session_actor(*peer.session) : std::nullopt,
                     peer.tx.queued_bytes(), peer.tx.backpressure_drops()});
    }
};

SessionLoopbackServer::SessionLoopbackServer(SessionScheduler &scheduler, AdmitCallback onAdmit,
                                             SnapshotBuilder onSnapshot, InputCallback onInput,
                                             ConnectionObserver observe)
    : impl_(new Impl{scheduler, std::move(onAdmit), std::move(onSnapshot), std::move(onInput), std::move(observe)}) {

}

SessionLoopbackServer::~SessionLoopbackServer() {
    if (impl_) {
        for (auto &p : impl_->peers)
            if (p.sock != invalidSocket)
                close_socket(p.sock);
        if (impl_->listenSock != invalidSocket)
            close_socket(impl_->listenSock);
        delete impl_;
    }
}

bool SessionLoopbackServer::listen(std::uint16_t port, std::string_view bindAddress,
                                   std::optional<std::string_view> allowedPeer) {
    if (!initialize_sockets())
        return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    in_addr allowed{};
    if (impl_->listenSock != invalidSocket || !parse_address(bindAddress, addr.sin_addr) ||
        (allowedPeer && !parse_address(*allowedPeer, allowed)))
        return false;
    const auto listener = tcp_socket();
    if (listener == invalidSocket)
        return false;
    const int exclusive = 1;
    SocketLength len = sizeof(addr);
    if (setsockopt(listener, SOL_SOCKET, listenerReuse,
                   reinterpret_cast<const char *>(&exclusive), sizeof(exclusive)) != 0 ||
        bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0 ||
        ::listen(listener, 8) != 0 || !configure_nonblocking(listener) ||
        getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len) != 0) {
        close_socket(listener);
        return false;
    }
    impl_->listenSock = listener;
    impl_->bound = addr.sin_addr;
    if (allowedPeer) impl_->allowed = allowed;
    port_ = ntohs(addr.sin_port);
    return true;
}

void SessionLoopbackServer::drop_next_receipt_for(SessionId session) {
    impl_->dropNextReceiptSessions.insert(session.value);
}

void SessionLoopbackServer::pump_and_step(const SessionScheduler::StepCallback &stepSim, bool pushSnapshots,
                                          bool forceSnapshot) {
    // Bound both pending handshakes and time spent accepting clients. Reject
    // unlisted sources before allocating receive queues or examining frames.
    auto pending = std::ranges::count_if(impl_->peers, [](const auto &peer) { return !peer.session; });
    for (unsigned n = 0; n < 8 && impl_->listenSock != invalidSocket; ++n) {
        sockaddr_in source{};
        SocketLength len = sizeof(source);
        const Socket c = accept(impl_->listenSock, reinterpret_cast<sockaddr *>(&source), &len);
        if (c == invalidSocket)
            break;
        if (pending >= 8 ||
            (impl_->allowed && source.sin_addr.s_addr != impl_->allowed->s_addr &&
             source.sin_addr.s_addr != impl_->bound.s_addr) || !configure_nonblocking(c)) {
            close_socket(c);
            continue;
        }
        impl_->peers.emplace_back().sock = c;
        ++pending;
    }

    // 2. Non-blocking per-peer reads + framing.
    const auto now = std::chrono::steady_clock::now();
    for (auto &p : impl_->peers) {
        if (!p.session && now >= p.admittedBy) p.close(ConnectionClose::timeout);
        if (p.closed)
            continue;
        std::byte buf[4096];
        while (true) {
            const auto n = recv(p.sock, reinterpret_cast<char *>(buf), sizeof(buf), 0);
            if (n > 0) {
                p.bytesIn += static_cast<std::uint64_t>(n);
                if (!p.rx.push_bytes(std::span<const std::byte>(buf, static_cast<std::size_t>(n)))) {
                    p.close(ConnectionClose::protocol);
                    break;
                }
            } else if (n == 0) {
                p.close(ConnectionClose::eof);
                break;
            } else {
                if (!socket_retry()) {
                    p.close(ConnectionClose::read);
                }
                break;
            }
        }

        WireFrame frame;
        while (!p.closed) {
            const auto st = p.rx.pop_frame(frame);
            if (st == FrameDecodeStatus::need_more_bytes)
                break;
            if (st == FrameDecodeStatus::protocol_error) {
                p.close(ConnectionClose::protocol);
                break;
            }
            if (frame.type == kMsgConnectionNumber && !p.session && !p.handshakeAttempts && !p.connectionNumber) {
                Reader reader{frame.body};
                const auto number = reader.u64();
                if (number && *number && reader.end()) {
                    p.connectionNumber = *number;
                    continue;
                }
            }
            if (!p.session && (++p.handshakeAttempts > 3 ||
                    (frame.type != kMsgGuestJoin && frame.type != kMsgGuestResume))) {
                p.close(ConnectionClose::protocol);
                break;
            }
            if (frame.type == kMsgGuestJoin && !p.session) {
                const auto req = decode_guest_join(frame.body);
                const auto adm = req && impl_->onAdmit ? impl_->onAdmit(req->inviteToken, req->displayName)
                                                       : AdmitOutcome{};
                if (adm.status == AdmitStatus::admitted && adm.grant) {
                    p.session = adm.grant->session;
                    impl_->report(p, ConnectionEvent::admitted);
                    (void)p.tx.enqueue_frame(encode_wire_frame(kMsgControlGrant, encode_control_grant(*adm.grant)));
                    if (impl_->onSnapshot) {
                        const auto snap = impl_->onSnapshot(*p.session);
                        p.lastSentRevision = snap.revision;
                        (void)p.tx.enqueue_frame(encode_wire_frame(kMsgGameSnapshot, encode_game_snapshot(snap)));
                    }
                } else {
                    impl_->report(p, ConnectionEvent::join_rejected, static_cast<std::uint8_t>(adm.status));
                    const std::byte code{static_cast<std::uint8_t>(adm.status)};
                    (void)p.tx.enqueue_frame(encode_wire_frame(kMsgSessionReject, std::span<const std::byte>(&code, 1)));
                }
            } else if (frame.type == kMsgGuestResume && !p.session) {
                const auto req = decode_guest_resume(frame.body);
                const auto res = req ? impl_->scheduler.resume_session(req->session, req->resumeToken)
                                     : ResumeOutcome{};
                if (res.status == ResumeStatus::resumed && res.grant) {
                    // Close any old socket bound to the same session.
                    for (auto &other : impl_->peers) {
                        if (&other != &p && other.session == res.grant->session) {
                            other.session.reset();
                            other.close(ConnectionClose::replaced);
                        }
                    }
                    p.session = res.grant->session;
                    impl_->report(p, ConnectionEvent::resumed);
                    (void)p.tx.enqueue_frame(encode_wire_frame(kMsgControlGrant, encode_control_grant(*res.grant)));
                    if (impl_->onSnapshot) {
                        const auto snap = impl_->onSnapshot(*p.session);
                        p.lastSentRevision = snap.revision;
                        (void)p.tx.enqueue_frame(encode_wire_frame(kMsgGameSnapshot, encode_game_snapshot(snap)));
                    }
                } else {
                    impl_->report(p, ConnectionEvent::resume_rejected, static_cast<std::uint8_t>(res.status));
                    const std::byte code{static_cast<std::uint8_t>(res.status)};
                    (void)p.tx.enqueue_frame(encode_wire_frame(kMsgSessionReject, std::span<const std::byte>(&code, 1)));
                }
            } else if (frame.type == kMsgGameCommand && p.session) {
                if (const auto env = decode_game_command(frame.body)) {
                    const auto adm = impl_->scheduler.submit(*p.session, *env);
                    if (adm.immediateReceipt) {
                        (void)p.tx.enqueue_frame(
                            encode_wire_frame(kMsgGameReceipt, encode_game_receipt(*adm.immediateReceipt)));
                    }
                }
            } else if (frame.type == kMsgActorInput && p.session && impl_->onInput) {
                if (const auto inp = decode_actor_input(frame.body)) {
                    const auto activeGen = impl_->scheduler.session_control_generation(*p.session);
                    const auto activeVisit = impl_->scheduler.session_visit(*p.session);
                    if (activeGen && *activeGen == inp->controlGeneration &&
                        activeVisit && *activeVisit == inp->visit &&
                        inp->sequence > p.lastInputSeq) {
                        p.lastInputSeq = inp->sequence;
                        impl_->onInput(*p.session, inp->sequence, inp->payload);
                    }
                }
            }
        }
    }

    const auto reap = [&] {
        std::erase_if(impl_->peers, [&](const auto &p) {
            if (!p.closed) return false;
            impl_->report(p, ConnectionEvent::closed);
            if (p.session) (void)impl_->scheduler.mark_disconnected(*p.session);
            close_socket(p.sock);
            impl_->retiredIn += p.bytesIn;
            impl_->retiredOut += p.bytesOut;
            return true;
        });
    };
    reap();

    // 3. Step authoritative scheduler + game simulation ONCE.
    const auto receipts = impl_->scheduler.step_host_tick(stepSim);
    for (const auto &r : receipts) {
        for (auto &p : impl_->peers) {
            if (p.session == r.session && !p.closed) {
                if (impl_->dropNextReceiptSessions.erase(r.session.value) > 0)
                    continue; // Modeled lost reply impairment.
                (void)p.tx.enqueue_frame(encode_wire_frame(kMsgGameReceipt, encode_game_receipt(r)));
            }
        }
    }

    // 4. Push revisioned public + owner-private snapshots when revision advances or forced (20 Hz).
    if (pushSnapshots && impl_->onSnapshot) {
        const auto currentRev = impl_->scheduler.snapshot_revision();
        for (auto &p : impl_->peers) {
            if (p.closed || !p.session || (!forceSnapshot && p.lastSentRevision >= currentRev))
                continue;
            if (impl_->scheduler.session_lifecycle(*p.session) == SessionLifecycle::detached)
                continue;
            const auto snap = impl_->onSnapshot(*p.session);
            if (p.tx.enqueue_frame(encode_wire_frame(kMsgGameSnapshot, encode_game_snapshot(snap))))
                p.lastSentRevision = snap.revision;
        }
    }

    // 5. Non-blocking per-peer writes.
    for (auto &p : impl_->peers) {
        if (p.closed)
            continue;
        while (p.tx.queued_bytes() > 0) {
            const auto chunk = p.tx.pending_chunk();
            const auto n = send(p.sock, reinterpret_cast<const char *>(chunk.data()),
                               static_cast<int>(chunk.size()), sendFlags);
            if (n > 0) {
                p.bytesOut += static_cast<std::uint64_t>(n);
                p.tx.consume(static_cast<std::size_t>(n));
            } else {
                if (!socket_retry()) {
                    p.close(ConnectionClose::write);
                }
                break;
            }
        }
        // A permanent leave can commit inside the scheduler. Give the final
        // receipt one nonblocking flush, then retire the socket with its seat.
        if (p.session && impl_->scheduler.session_lifecycle(*p.session) == SessionLifecycle::detached)
            p.close(ConnectionClose::none);
    }
    reap();
}

std::size_t SessionLoopbackServer::connected_peer_count() const noexcept {
    std::size_t count = 0;
    for (const auto &p : impl_->peers)
        if (!p.closed && p.session)
            ++count;
    return count;
}

std::uint64_t SessionLoopbackServer::total_bytes_in() const noexcept {
    std::uint64_t sum = impl_->retiredIn;
    for (const auto &p : impl_->peers) sum += p.bytesIn;
    return sum;
}

std::uint64_t SessionLoopbackServer::total_bytes_out() const noexcept {
    std::uint64_t sum = impl_->retiredOut;
    for (const auto &p : impl_->peers) sum += p.bytesOut;
    return sum;
}

struct SessionLoopbackClient::Impl {
    Socket sock{invalidSocket};
    FrameStreamReader rx{kMaxPeerRxBytes};
    FrameStreamWriter tx{kMaxPeerTxBytes};
    std::deque<WireFrame> rxQueue{};
    bool nonblocking{false};
    bool connecting{false};
    ConnectionClose closeReason{};

    void close(ConnectionClose reason, bool keepFrames = false) {
        if (sock != invalidSocket) close_socket(sock);
        sock = invalidSocket;
        rx = FrameStreamReader{kMaxPeerRxBytes};
        tx = FrameStreamWriter{kMaxPeerTxBytes};
        if (!keepFrames) rxQueue.clear();
        nonblocking = connecting = false;
        closeReason = reason;
    }
};

SessionLoopbackClient::SessionLoopbackClient() : impl_(new Impl{}) {}

SessionLoopbackClient::~SessionLoopbackClient() {
    disconnect();
    delete impl_;
}

bool SessionLoopbackClient::connect_to(std::string_view host, std::uint16_t port) {
    disconnect();
    if (!initialize_sockets())
        return false;
    impl_->sock = tcp_socket();
    if (impl_->sock == invalidSocket)
        return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (port == 0 || !parse_address(host, addr.sin_addr) ||
        connect(impl_->sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
        close_socket(impl_->sock);
        impl_->sock = invalidSocket;
        return false;
    }
    disable_nagle(impl_->sock);
    impl_->nonblocking = false;
    impl_->connecting = false;
    return true;
}

bool SessionLoopbackClient::connect_nonblocking(std::string_view host, std::uint16_t port) {
    disconnect();
    if (!initialize_sockets())
        return false;
    impl_->sock = tcp_socket();
    if (impl_->sock == invalidSocket)
        return false;
    if (!configure_nonblocking(impl_->sock)) {
        disconnect();
        return false;
    }
    impl_->nonblocking = true;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (port == 0 || !parse_address(host, addr.sin_addr)) {
        disconnect();
        return false;
    }
    const int rc = connect(impl_->sock, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
    if (rc == 0) {
        impl_->connecting = false;
        return true;
    }
    if (connect_pending()) {
        impl_->connecting = true;
        return true;
    }
    disconnect();
    return false;
}

void SessionLoopbackClient::disconnect() {
    if (impl_) impl_->close(ConnectionClose::none);
}

bool SessionLoopbackClient::set_nonblocking(bool enabled) {
    if (!impl_ || impl_->sock == invalidSocket)
        return false;
    if (!set_socket_nonblocking(impl_->sock, enabled))
        return false;
    impl_->nonblocking = enabled;
    return true;
}

bool SessionLoopbackClient::enqueue_join(std::uint64_t inviteToken, std::string_view displayName) {
    if (!impl_ || impl_->sock == invalidSocket) return false;
    return impl_->tx.enqueue_frame(
        encode_wire_frame(kMsgGuestJoin, encode_guest_join({inviteToken, std::string(displayName)})));
}

bool SessionLoopbackClient::enqueue_connection_number(std::uint64_t number) {
    if (!impl_ || impl_->sock == invalidSocket || !number) return false;
    std::vector<std::byte> body;
    put_u64(body, number);
    return impl_->tx.enqueue_frame(encode_wire_frame(kMsgConnectionNumber, body));
}

bool SessionLoopbackClient::enqueue_resume(SessionId session, std::uint64_t resumeToken) {
    if (!impl_ || impl_->sock == invalidSocket) return false;
    return impl_->tx.enqueue_frame(
        encode_wire_frame(kMsgGuestResume, encode_guest_resume({session, resumeToken})));
}

bool SessionLoopbackClient::enqueue_command(const GameCommandEnvelope &env) {
    if (!impl_ || impl_->sock == invalidSocket) return false;
    return impl_->tx.enqueue_frame(encode_wire_frame(kMsgGameCommand, encode_game_command(env)));
}

bool SessionLoopbackClient::enqueue_actor_input(const ActorInputWire &input) {
    if (!impl_ || impl_->sock == invalidSocket) return false;
    return impl_->tx.enqueue_frame(encode_wire_frame(kMsgActorInput, encode_actor_input(input)));
}

void SessionLoopbackClient::pump_io() {
    if (!impl_ || impl_->sock == invalidSocket)
        return;
    // Complete in-progress non-blocking TCP connect without blocking the render thread.
    if (impl_->connecting) {
        const int ready = await_socket(impl_->sock, true, 0);
        if (ready < 0) {
            impl_->close(ConnectionClose::connect);
            return;
        }
        if (ready == 0)
            return; // Still connecting; keep UI responsive.
        int soErr = 0;
        SocketLength errLen = sizeof(soErr);
        if (getsockopt(impl_->sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&soErr), &errLen) != 0 ||
            soErr != 0) {
            impl_->close(ConnectionClose::connect);
            return;
        }
        impl_->connecting = false;
    }
    // Flush outgoing non-blocking frames.
    ConnectionClose ended{};
    while (impl_->tx.queued_bytes() > 0) {
        const auto chunk = impl_->tx.pending_chunk();
        const auto n = send(impl_->sock, reinterpret_cast<const char *>(chunk.data()),
                           static_cast<int>(chunk.size()), sendFlags);
        if (n > 0) {
            impl_->tx.consume(static_cast<std::size_t>(n));
        } else {
            if (!socket_retry()) {
                ended = ConnectionClose::write;
            }
            break;
        }
    }
    // A render stall can leave multiple buffers of valid frames waiting in TCP.
    // Decode as we go and leave excess bytes on the socket for the next pump.
    std::byte buf[4096];
    auto remaining = kMaxPeerRxBytes - impl_->rx.buffered_bytes();
    WireFrame frame;
    while (impl_->rxQueue.size() < 64) {
        const auto st = impl_->rx.pop_frame(frame);
        if (st == FrameDecodeStatus::protocol_error) {
            impl_->close(ConnectionClose::protocol);
            return;
        }
        if (st == FrameDecodeStatus::complete) {
            impl_->rxQueue.push_back(std::move(frame));
            continue;
        }
        if (!remaining)
            break;
        const auto capacity = static_cast<int>(std::min(sizeof(buf), remaining));
        const auto n = recv(impl_->sock, reinterpret_cast<char *>(buf), capacity, 0);
        if (n > 0) {
            remaining -= static_cast<std::size_t>(n);
            if (!impl_->rx.push_bytes(std::span<const std::byte>(buf, static_cast<std::size_t>(n)))) {
                impl_->close(ConnectionClose::protocol);
                return;
            }
        } else if (n == 0) {
            if (ended == ConnectionClose::none) ended = ConnectionClose::eof;
            break;
        } else {
            if (!socket_retry() && ended == ConnectionClose::none) ended = ConnectionClose::read;
            break;
        }
    }
    // A complete reply immediately followed by FIN still arrived. In
    // particular, the old resume proof is already spent if this was a grant.
    if (ended != ConnectionClose::none) impl_->close(ended, true);
}

std::optional<WireFrame> SessionLoopbackClient::poll_frame() {
    if (!impl_ || impl_->rxQueue.empty())
        return std::nullopt;
    auto out = std::move(impl_->rxQueue.front());
    impl_->rxQueue.pop_front();
    return out;
}

bool SessionLoopbackClient::is_connected() const noexcept {
    return impl_ && impl_->sock != invalidSocket;
}

bool SessionLoopbackClient::is_connecting() const noexcept {
    return impl_ && impl_->sock != invalidSocket && impl_->connecting;
}

ConnectionClose SessionLoopbackClient::close_reason() const noexcept {
    return impl_ ? impl_->closeReason : ConnectionClose::none;
}

std::size_t SessionLoopbackClient::pending_tx_bytes() const noexcept {
    return impl_ ? impl_->tx.queued_bytes() : 0;
}

std::size_t SessionLoopbackClient::pending_rx_frames() const noexcept {
    return impl_ ? impl_->rxQueue.size() : 0;
}

std::optional<ControlGrant> SessionLoopbackClient::join(std::uint64_t inviteToken, std::string_view displayName,
                                                        int timeoutMs) {
    const auto frame = encode_wire_frame(kMsgGuestJoin, encode_guest_join({inviteToken, std::string(displayName)}));
    if (impl_->sock == invalidSocket || !send_all_blocking(impl_->sock, frame))
        return std::nullopt;
    const auto reply = recv_frame(timeoutMs);
    if (!reply || reply->type != kMsgControlGrant)
        return std::nullopt;
    return decode_control_grant(reply->body);
}

std::optional<ControlGrant> SessionLoopbackClient::resume(SessionId session, std::uint64_t resumeToken,
                                                          int timeoutMs) {
    const auto frame = encode_wire_frame(kMsgGuestResume, encode_guest_resume({session, resumeToken}));
    if (impl_->sock == invalidSocket || !send_all_blocking(impl_->sock, frame))
        return std::nullopt;
    const auto reply = recv_frame(timeoutMs);
    if (!reply || reply->type != kMsgControlGrant)
        return std::nullopt;
    return decode_control_grant(reply->body);
}

bool SessionLoopbackClient::send_command(const GameCommandEnvelope &env) {
    if (impl_->sock == invalidSocket)
        return false;
    const auto frame = encode_wire_frame(kMsgGameCommand, encode_game_command(env));
    return send_all_blocking(impl_->sock, frame);
}

std::optional<WireFrame> SessionLoopbackClient::recv_frame(int timeoutMs) {
    if (impl_->sock == invalidSocket)
        return std::nullopt;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    WireFrame out;
    while (std::chrono::steady_clock::now() < deadline) {
        const auto st = impl_->rx.pop_frame(out);
        if (st == FrameDecodeStatus::complete)
            return out;
        if (st == FrameDecodeStatus::protocol_error)
            return std::nullopt;
        const int ready = await_socket(impl_->sock, false, 10);
        if (ready < 0)
            return std::nullopt;
        if (ready == 0)
            continue;
        std::byte buf[4096];
        const auto n = recv(impl_->sock, reinterpret_cast<char *>(buf), sizeof(buf), 0);
        if (n <= 0 || !impl_->rx.push_bytes(std::span<const std::byte>(buf, static_cast<std::size_t>(n))))
            return std::nullopt;
    }
    return std::nullopt;
}

#endif

} // namespace birch::net
