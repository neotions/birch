#pragma once

#include "birch/net_lobby.hpp"
#include "birch/net_loopback.hpp"

#include <algorithm>
#include <span>

namespace birch::net::lobby_detail {

inline constexpr std::uint64_t roomInstance = 0x4C4F424259ULL; // LOBBY
inline constexpr std::uint16_t commandType = 0x4C01;
inline constexpr std::byte version{1};
enum class Action : std::uint8_t { unready, ready, leave };

inline bool valid_name(std::string_view name) {
    return !name.empty() && name.size() <= kMaxLobbyNameBytes && name.front() != ' ' &&
           name.back() != ' ' &&
           std::ranges::all_of(name, [](char c) { return c >= ' ' && c <= '~'; });
}

inline bool valid_limits(std::size_t minimum, std::size_t capacity) {
    return minimum > 0 && minimum <= capacity && capacity <= kMaxLobbyPlayers;
}

inline std::optional<Action> decode_action(std::span<const std::byte> data) {
    if (data.size() != 1 || data.front() > static_cast<std::byte>(Action::leave))
        return {};
    return static_cast<Action>(data.front());
}

// Both the live roster and the frozen start must fit in one public payload.
static_assert(4 + 8 + 2 * (1 + kMaxLobbyPlayers * (8 + 2 + kMaxLobbyNameBytes)) <= 4096);

inline GameSnapshotWire encode(const LobbySnapshot &view) {
    GameSnapshotWire wire{view.revision, view.room, {}, {}};
    auto &bytes = wire.publicPayload;
    const auto write64 = [&](std::uint64_t value) {
        for (unsigned shift = 0; shift < 64; shift += 8)
            bytes.push_back(static_cast<std::byte>((value >> shift) & 0xffU));
    };
    const auto roster = [&](const std::vector<LobbyMember> &members) {
        bytes.push_back(static_cast<std::byte>(members.size()));
        for (const auto &member : members) {
            write64(member.id);
            const auto flags = (member.connected ? 1U : 0U) | (member.ready ? 2U : 0U);
            bytes.push_back(static_cast<std::byte>(flags));
            bytes.push_back(static_cast<std::byte>(member.name.size()));
            for (const char c : member.name)
                bytes.push_back(static_cast<std::byte>(c));
        }
    };
    bytes = {version, static_cast<std::byte>(view.minPlayers),
             static_cast<std::byte>(view.capacity), static_cast<std::byte>(int(view.start.has_value()) | (view.joinInProgress ? 2 : 0))};
    roster(view.members);
    if (view.start) {
        write64(view.start->hostTick);
        roster(view.start->members);
    }
    return wire;
}

inline std::optional<LobbySnapshot> decode(const GameSnapshotWire &wire) {
    std::span<const std::byte> bytes = wire.publicPayload;
    if (!wire.revision || !wire.visit || wire.visit.instance != roomInstance ||
        !wire.privatePayload.empty() || bytes.size() < 4 || bytes[0] != version ||
        bytes[3] > std::byte{3})
        return {};

    LobbySnapshot view;
    view.room = wire.visit;
    view.revision = wire.revision;
    view.minPlayers = std::to_integer<std::size_t>(bytes[1]);
    view.capacity = std::to_integer<std::size_t>(bytes[2]);
    if (!valid_limits(view.minPlayers, view.capacity))
        return {};
    const bool started = (bytes[3] & std::byte{1}) != std::byte{};
    view.joinInProgress=(bytes[3]&std::byte{2})!=std::byte{};
    bytes = bytes.subspan(4);
    const auto read64 = [&]() {
        std::uint64_t value{};
        for (unsigned i = 0; i < 8; ++i)
            value |= std::to_integer<std::uint64_t>(bytes[i]) << (8 * i);
        bytes = bytes.subspan(8);
        return value;
    };
    const auto roster = [&](std::vector<LobbyMember> &members) {
        if (bytes.empty())
            return false;
        const auto count = std::to_integer<std::size_t>(bytes.front());
        bytes = bytes.subspan(1);
        if (count > view.capacity)
            return false;
        for (std::size_t i = 0; i < count; ++i) {
            if (bytes.size() < 10)
                return false;
            const auto id = read64();
            const auto flags = std::to_integer<unsigned>(bytes[0]);
            const auto length = std::to_integer<std::size_t>(bytes[1]);
            bytes = bytes.subspan(2);
            if (!id || (!members.empty() && id <= members.back().id) ||
                (flags != 0 && flags != 1 && flags != 3) || length > kMaxLobbyNameBytes ||
                length > bytes.size())
                return false;
            std::string_view name{reinterpret_cast<const char *>(bytes.data()), length};
            if (!valid_name(name))
                return false;
            members.push_back({id, std::string(name), flags != 0, flags == 3});
            bytes = bytes.subspan(length);
        }
        return true;
    };
    if (!roster(view.members))
        return {};
    if (started) {
        if (bytes.size() < 8)
            return {};
        auto &start = view.start.emplace();
        start.room = view.room;
        start.hostTick = read64();
        if (!start.hostTick || !roster(start.members) || start.members.size() < view.minPlayers ||
            !std::ranges::all_of(start.members, &LobbyMember::ready))
            return {};
        for (const auto &member : view.members) {
            const auto it = std::ranges::find(start.members, member.id, &LobbyMember::id);
            if (it == start.members.end() && view.joinInProgress) continue;
            if (it == start.members.end() || member.name != it->name)
                return {};
        }
    }
    if (!bytes.empty())
        return {};
    return view;
}

} // namespace birch::net::lobby_detail
