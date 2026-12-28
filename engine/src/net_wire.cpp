#include "birch/net_wire.hpp"

#include <algorithm>
#include <bit>
#include <cstring>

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

void put_f32(std::vector<std::byte> &out, float v) { put_u32(out, std::bit_cast<std::uint32_t>(v)); }

void put_string(std::vector<std::byte> &out, std::string_view s) {
    const auto len = static_cast<std::uint16_t>(std::min(s.size(), kMaxWireStringBytes));
    put_u16(out, len);
    for (std::size_t i = 0; i < len; ++i)
        out.push_back(static_cast<std::byte>(static_cast<unsigned char>(s[i])));
}

struct Cursor {
    std::span<const std::byte> data;
    std::size_t offset{0};

    [[nodiscard]] bool has(std::size_t n) const noexcept { return offset <= data.size() && n <= data.size() - offset; }

    [[nodiscard]] std::optional<std::uint8_t> get_u8() noexcept {
        if (!has(1))
            return std::nullopt;
        return std::to_integer<std::uint8_t>(data[offset++]);
    }

    [[nodiscard]] std::optional<std::uint16_t> get_u16() noexcept {
        if (!has(2))
            return std::nullopt;
        const std::uint16_t v =
            static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[offset])) |
            static_cast<std::uint16_t>(std::to_integer<std::uint8_t>(data[offset + 1]) << 8);
        offset += 2;
        return v;
    }

    [[nodiscard]] std::optional<std::uint32_t> get_u32() noexcept {
        if (!has(4))
            return std::nullopt;
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[offset + i])) << (i * 8);
        offset += 4;
        return v;
    }

    [[nodiscard]] std::optional<std::uint64_t> get_u64() noexcept {
        if (!has(8))
            return std::nullopt;
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i)
            v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(data[offset + i])) << (i * 8);
        offset += 8;
        return v;
    }

    [[nodiscard]] std::optional<float> get_f32() noexcept {
        const auto bits = get_u32();
        if (!bits)
            return std::nullopt;
        return std::bit_cast<float>(*bits);
    }

    [[nodiscard]] std::optional<std::string> get_string() {
        const auto len = get_u16();
        if (!len || *len > kMaxWireStringBytes || !has(*len))
            return std::nullopt;
        std::string out(*len, '\0');
        for (std::size_t i = 0; i < *len; ++i)
            out[i] = static_cast<char>(std::to_integer<unsigned char>(data[offset + i]));
        offset += *len;
        return out;
    }

    [[nodiscard]] bool at_end() const noexcept { return offset == data.size(); }
};

} // namespace

std::vector<std::byte> encode_wire_frame(WireMessageType type, std::span<const std::byte> body) {
    if (body.size() > kMaxWireFrameBytes - kWireHeaderBytes)
        return {};
    std::vector<std::byte> frame;
    frame.reserve(kWireHeaderBytes + body.size());
    put_u16(frame, kWireMagic);
    put_u16(frame, kNetProtocolVersion);
    put_u16(frame, static_cast<std::uint16_t>(type));
    put_u16(frame, static_cast<std::uint16_t>(body.size()));
    frame.insert(frame.end(), body.begin(), body.end());
    return frame;
}

std::vector<std::byte> encode_client_hello(std::uint32_t clientNonce) {
    std::vector<std::byte> out;
    out.reserve(4);
    put_u32(out, clientNonce);
    return out;
}

std::optional<std::uint32_t> decode_client_hello(std::span<const std::byte> body) {
    Cursor c{body};
    const auto nonce = c.get_u32();
    return (nonce && c.at_end()) ? nonce : std::nullopt;
}

std::vector<std::byte> encode_server_welcome(const ServerWelcome &welcome) {
    std::vector<std::byte> out;
    out.reserve(32);
    put_u64(out, welcome.session.value);
    put_u64(out, welcome.actorNetId.value);
    put_u64(out, welcome.visit.instance);
    put_u64(out, welcome.visit.incarnation);
    return out;
}

std::optional<ServerWelcome> decode_server_welcome(std::span<const std::byte> body) {
    Cursor c{body};
    const auto sid = c.get_u64();
    const auto aid = c.get_u64();
    const auto inst = c.get_u64();
    const auto inc = c.get_u64();
    if (!sid || !aid || !inst || !inc || !c.at_end())
        return std::nullopt;
    return ServerWelcome{SessionId{*sid}, NetEntityId{*aid}, VisitId{*inst, *inc}};
}

std::vector<std::byte> encode_client_command(const ClientCommandEnvelope &env) {
    std::vector<std::byte> out;
    const auto payloadLen = static_cast<std::uint16_t>(std::min(env.payload.size(), kMaxCommandPayloadBytes));
    out.reserve(28 + payloadLen);
    put_u16(out, static_cast<std::uint16_t>(env.kind));
    put_u64(out, env.requestId.value);
    put_u64(out, env.visit.instance);
    put_u64(out, env.visit.incarnation);
    put_u16(out, payloadLen);
    out.insert(out.end(), env.payload.begin(), env.payload.begin() + payloadLen);
    return out;
}

std::optional<ClientCommandEnvelope> decode_client_command(std::span<const std::byte> body) {
    Cursor c{body};
    const auto kind = c.get_u16();
    const auto req = c.get_u64();
    const auto inst = c.get_u64();
    const auto inc = c.get_u64();
    const auto len = c.get_u16();
    if (!kind || !req || !inst || !inc || !len || *len > kMaxCommandPayloadBytes || !c.has(*len))
        return std::nullopt;
    ClientCommandEnvelope env;
    env.kind = static_cast<CommandKind>(*kind);
    env.requestId = CommandRequestId{*req};
    env.visit = VisitId{*inst, *inc};
    env.payload.assign(c.data.begin() + static_cast<std::ptrdiff_t>(c.offset),
                       c.data.begin() + static_cast<std::ptrdiff_t>(c.offset + *len));
    c.offset += *len;
    return c.at_end() ? std::optional{std::move(env)} : std::nullopt;
}

std::vector<std::byte> encode_command_receipt(const CommandReceipt &receipt) {
    std::vector<std::byte> out;
    out.reserve(64 + receipt.itemId.size());
    put_u64(out, receipt.session.value);
    put_u64(out, receipt.requestId.value);
    put_u16(out, static_cast<std::uint16_t>(receipt.kind));
    put_u64(out, receipt.visit.instance);
    put_u64(out, receipt.visit.incarnation);
    put_u64(out, receipt.committedTick);
    put_u8(out, static_cast<std::uint8_t>(receipt.status));
    put_u64(out, receipt.target.value);
    put_u8(out, receipt.replayed ? 1U : 0U);
    put_string(out, receipt.itemId);
    return out;
}

std::optional<CommandReceipt> decode_command_receipt(std::span<const std::byte> body) {
    Cursor c{body};
    const auto sid = c.get_u64();
    const auto req = c.get_u64();
    const auto kind = c.get_u16();
    const auto inst = c.get_u64();
    const auto inc = c.get_u64();
    const auto tick = c.get_u64();
    const auto status = c.get_u8();
    const auto target = c.get_u64();
    const auto replayed = c.get_u8();
    const auto itemId = c.get_string();
    if (!sid || !req || !kind || !inst || !inc || !tick || !status || !target || !replayed || !itemId || !c.at_end())
        return std::nullopt;
    return CommandReceipt{
        SessionId{*sid},
        CommandRequestId{*req},
        static_cast<CommandKind>(*kind),
        VisitId{*inst, *inc},
        *tick,
        static_cast<CommandStatus>(*status),
        NetEntityId{*target},
        *itemId,
        *replayed != 0,
    };
}

std::vector<std::byte> encode_join_snapshot(const JoinSnapshot &snapshot) {
    std::vector<std::byte> out;
    out.reserve(256);
    put_u64(out, snapshot.publicState.tick);
    put_u64(out, snapshot.publicState.visit.instance);
    put_u64(out, snapshot.publicState.visit.incarnation);
    const auto pubCount = static_cast<std::uint16_t>(std::min(snapshot.publicState.worldItems.size(), kMaxWireItems));
    put_u16(out, pubCount);
    for (std::size_t i = 0; i < pubCount; ++i) {
        const auto &wi = snapshot.publicState.worldItems[i];
        put_u64(out, wi.netId.value);
        put_string(out, wi.itemId);
        put_f32(out, wi.position.x);
        put_f32(out, wi.position.y);
        put_f32(out, wi.position.z);
    }
    put_u64(out, snapshot.privateState.tick);
    put_u64(out, snapshot.privateState.visit.instance);
    put_u64(out, snapshot.privateState.visit.incarnation);
    put_u64(out, snapshot.privateState.session.value);
    put_u64(out, snapshot.privateState.actorNetId.value);
    const auto privCount = static_cast<std::uint16_t>(std::min(snapshot.privateState.ownedItems.size(), kMaxWireItems));
    put_u16(out, privCount);
    for (std::size_t i = 0; i < privCount; ++i) {
        const auto &oi = snapshot.privateState.ownedItems[i];
        put_u64(out, oi.netId.value);
        put_string(out, oi.itemId);
    }
    return out;
}

std::optional<JoinSnapshot> decode_join_snapshot(std::span<const std::byte> body) {
    Cursor c{body};
    JoinSnapshot snap;
    const auto pubTick = c.get_u64();
    const auto pubInst = c.get_u64();
    const auto pubInc = c.get_u64();
    const auto pubCount = c.get_u16();
    if (!pubTick || !pubInst || !pubInc || !pubCount || *pubCount > kMaxWireItems)
        return std::nullopt;
    snap.publicState.tick = *pubTick;
    snap.publicState.visit = VisitId{*pubInst, *pubInc};
    snap.publicState.worldItems.reserve(*pubCount);
    for (std::size_t i = 0; i < *pubCount; ++i) {
        const auto id = c.get_u64();
        const auto name = c.get_string();
        const auto x = c.get_f32();
        const auto y = c.get_f32();
        const auto z = c.get_f32();
        if (!id || !name || !x || !y || !z)
            return std::nullopt;
        snap.publicState.worldItems.push_back({NetEntityId{*id}, *name, {*x, *y, *z}});
    }
    const auto privTick = c.get_u64();
    const auto privInst = c.get_u64();
    const auto privInc = c.get_u64();
    const auto sid = c.get_u64();
    const auto aid = c.get_u64();
    const auto privCount = c.get_u16();
    if (!privTick || !privInst || !privInc || !sid || !aid || !privCount || *privCount > kMaxWireItems)
        return std::nullopt;
    snap.privateState.tick = *privTick;
    snap.privateState.visit = VisitId{*privInst, *privInc};
    snap.privateState.session = SessionId{*sid};
    snap.privateState.actorNetId = NetEntityId{*aid};
    snap.privateState.ownedItems.reserve(*privCount);
    for (std::size_t i = 0; i < *privCount; ++i) {
        const auto id = c.get_u64();
        const auto name = c.get_string();
        if (!id || !name)
            return std::nullopt;
        snap.privateState.ownedItems.push_back({NetEntityId{*id}, *name});
    }
    return c.at_end() ? std::optional{std::move(snap)} : std::nullopt;
}

bool FrameStreamReader::push_bytes(std::span<const std::byte> chunk) {
    if (chunk.size() > maxBufferBytes_ || buffered_bytes() > maxBufferBytes_ - chunk.size())
        return false;
    if (readOffset_ > 0 && (readOffset_ == buffer_.size() || readOffset_ >= maxBufferBytes_ / 2)) {
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(readOffset_));
        readOffset_ = 0;
    }
    buffer_.insert(buffer_.end(), chunk.begin(), chunk.end());
    return true;
}

FrameDecodeStatus FrameStreamReader::pop_frame(WireFrame &out) {
    if (buffered_bytes() < kWireHeaderBytes)
        return FrameDecodeStatus::need_more_bytes;
    Cursor hdr{std::span<const std::byte>(buffer_.data() + readOffset_, kWireHeaderBytes)};
    const auto magic = hdr.get_u16();
    const auto version = hdr.get_u16();
    const auto type = hdr.get_u16();
    const auto bodyLen = hdr.get_u16();
    if (!magic || *magic != kWireMagic || !version || *version != kNetProtocolVersion || !type || !bodyLen ||
        *bodyLen > kMaxWireFrameBytes - kWireHeaderBytes)
        return FrameDecodeStatus::protocol_error;
    if (buffered_bytes() < kWireHeaderBytes + *bodyLen)
        return FrameDecodeStatus::need_more_bytes;
    out.type = static_cast<WireMessageType>(*type);
    out.body.assign(buffer_.begin() + static_cast<std::ptrdiff_t>(readOffset_ + kWireHeaderBytes),
                    buffer_.begin() + static_cast<std::ptrdiff_t>(readOffset_ + kWireHeaderBytes + *bodyLen));
    readOffset_ += kWireHeaderBytes + *bodyLen;
    if (readOffset_ == buffer_.size()) {
        buffer_.clear();
        readOffset_ = 0;
    }
    return FrameDecodeStatus::complete;
}

bool FrameStreamWriter::enqueue_frame(std::span<const std::byte> encodedFrame) {
    if (encodedFrame.empty() || encodedFrame.size() > maxBufferBytes_ ||
        totalBytes_ > maxBufferBytes_ - encodedFrame.size()) {
        ++drops_;
        return false;
    }
    queue_.emplace_back(encodedFrame.begin(), encodedFrame.end());
    totalBytes_ += encodedFrame.size();
    return true;
}

std::span<const std::byte> FrameStreamWriter::pending_chunk() const noexcept {
    if (queue_.empty())
        return {};
    const auto &front = queue_.front();
    return std::span<const std::byte>(front.data() + headOffset_, front.size() - headOffset_);
}

void FrameStreamWriter::consume(std::size_t bytes) noexcept {
    while (bytes > 0 && !queue_.empty()) {
        const std::size_t avail = queue_.front().size() - headOffset_;
        const std::size_t take = std::min(bytes, avail);
        headOffset_ += take;
        totalBytes_ -= take;
        bytes -= take;
        if (headOffset_ == queue_.front().size()) {
            queue_.pop_front();
            headOffset_ = 0;
        }
    }
}

} // namespace birch::net
