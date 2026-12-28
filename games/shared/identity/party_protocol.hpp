#pragma once

#include "player_name.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace birch::identity {

enum class PartyLogin { none, discord, guest };
inline constexpr std::string_view partyPrefix = "dc-party://v1/";
inline constexpr std::string_view configuredServer = "server";

struct ServerStatus {
    enum class State { checking, offline, online, mismatch, helperMismatch };
    State state{State::checking};
    std::string endpoint{};
    std::size_t players{}, capacity{};
    std::string version{}, map{};

    [[nodiscard]] bool version_mismatch() const noexcept {
        return state == State::mismatch || state == State::helperMismatch;
    }
};

namespace party_protocol {

inline constexpr std::size_t maxLine = 4096;

// Headless checks still exercise direct party addresses. The host decides
// which requests it accepts independently of the optional suffix.
[[nodiscard]] inline PartyLogin login_hint(std::string_view uri) noexcept {
    if (!uri.starts_with(partyPrefix))
        return PartyLogin::none;
    if (uri.ends_with("/guest"))
        return PartyLogin::guest;
    if (uri.ends_with("/discord"))
        return PartyLogin::discord;
    return PartyLogin::none;
}

template <typename T>
[[nodiscard]] inline bool positive_number(std::string_view text, int base = 10) noexcept {
    if (text.empty())
        return false;
    T value{};
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value, base);
    return parsed.ec == std::errc{} && parsed.ptr == end && value != 0;
}

// A local profile belongs to a server fingerprint and a positive account ID.
// This value selects the expected owner. The helper still has to verify the
// current credential before it can request a room ticket.
[[nodiscard]] inline bool valid_owner(std::string_view owner) noexcept {
    if (owner.size() <= 44 || owner.size() > 64 || owner[43] != '.' || owner[44] == '0')
        return false;
    return positive_number<std::uint64_t>(owner.substr(44)) &&
           std::ranges::all_of(owner.substr(0, 43), [](char c) {
               return player_name_alphanumeric(c) || c == '-' || c == '_';
           });
}

// Only a public DNS name or numeric IPv4 endpoint may reach the menu. Do
// not display an unexpected helper line, URI, query parameter or diagnostic.
[[nodiscard]] inline bool status_endpoint(std::string_view endpoint) noexcept {
    const auto colon = endpoint.find(':');
    if (!colon || colon > 253)
        return false;
    auto host = endpoint.substr(0, colon);
    const auto port = endpoint.substr(colon + 1);
    if (port.starts_with('0') || !positive_number<std::uint16_t>(port))
        return false;
    const bool numeric = host.find_first_not_of("0123456789.") == host.npos;
    unsigned labels{};
    for (;;) {
        const auto dot = host.find('.');
        const auto label = host.substr(0, dot);
        if (label.empty() || label.size() > 63 || label.front() == '-' || label.back() == '-' ||
            !std::ranges::all_of(label, [](char c) { return player_name_alphanumeric(c) || c == '-'; }))
            return false;
        if (numeric && label != "0" && (label.starts_with('0') || !positive_number<std::uint8_t>(label)))
            return false;
        ++labels;
        if (dot == host.npos)
            return !numeric || labels == 4;
        host.remove_prefix(dot + 1);
    }
}

[[nodiscard]] inline bool status_version(std::string_view version) noexcept {
    if (version == "development" || version == "legacy")
        return true;
    for (unsigned count = 1; count <= 4; ++count) {
        const auto dot = version.find('.');
        const auto part = version.substr(0, dot);
        if (part.empty() || part.size() > 4 || part.find_first_not_of("0123456789") != part.npos)
            return false;
        if (dot == version.npos)
            return count >= 3;
        version.remove_prefix(dot + 1);
    }
    return false;
}

[[nodiscard]] inline std::optional<ServerStatus> parse_status(std::string_view line, std::size_t maxPlayers) {
    using State = ServerStatus::State;
    if (line == "OFFLINE")
        return ServerStatus{State::offline};
    if (line.starts_with("OFFLINE ") && status_endpoint(line.substr(8)))
        return ServerStatus{State::offline, std::string(line.substr(8))};
    if (line.starts_with("HELPER ") && status_version(line.substr(7)))
        return ServerStatus{State::helperMismatch, {}, 0, 0, std::string(line.substr(7))};
    const bool mismatch = line.starts_with("MISMATCH ");
    if (!mismatch && !line.starts_with("ONLINE "))
        return {};
    line.remove_prefix(mismatch ? 9 : 7);
    const auto split = line.find(' ');
    const auto endpoint = line.substr(0, split);
    if (split == line.npos || !status_endpoint(endpoint))
        return {};
    line.remove_prefix(split + 1);
    if (mismatch) {
        if (!status_version(line))
            return {};
        return ServerStatus{State::mismatch, std::string(endpoint), 0, 0, std::string(line)};
    }
    const auto sep = line.find(' ');
    if (sep == line.npos)
        return {};
    const auto count = [](std::string_view text, std::size_t &value) {
        if (text.empty() || (text.size() > 1 && text.front() == '0'))
            return false;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        return parsed.ec == std::errc{} && parsed.ptr == end;
    };
    ServerStatus status{State::online, std::string(endpoint)};
    if (!count(line.substr(0, sep), status.players) || !count(line.substr(sep + 1), status.capacity) ||
        !status.capacity || status.capacity > maxPlayers || status.players > status.capacity)
        return {};
    return status;
}

// Validate the envelope before putting anything on the line-oriented helper
// pipe. The client applies Birch's numeric IPv4 policy to the returned host.
[[nodiscard]] inline std::string_view invite_host(std::string_view uri) noexcept {
    if (uri.size() > 128 || !uri.starts_with(partyPrefix))
        return {};
    const auto hint = login_hint(uri);
    uri.remove_prefix(partyPrefix.size());
    if (hint != PartyLogin::none)
        uri = uri.substr(0, uri.rfind('/'));
    const auto colon = uri.find(':');
    const auto slash = uri.find('/');
    if (colon == 0 || colon > 15 || slash == uri.npos || slash <= colon ||
        !positive_number<std::uint16_t>(uri.substr(colon + 1, slash - colon - 1)))
        return {};
    const auto fields = uri.substr(slash + 1);
    const auto base64url = [](char c) { return player_name_alphanumeric(c) || c == '-' || c == '_'; };
    if (fields.size() != 43 + 1 + 22 || fields[43] != '/' ||
        !std::ranges::all_of(fields.substr(0, 43), base64url) ||
        !std::ranges::all_of(fields.substr(44), base64url))
        return {};
    return uri.substr(0, colon);
}

[[nodiscard]] inline bool local_ticket(std::string_view uri) noexcept {
    constexpr std::string_view prefix = "birch-invite://v1/127.0.0.1:";
    if (!uri.starts_with(prefix) || uri.size() > 128)
        return false;
    uri.remove_prefix(prefix.size());
    const auto slash = uri.find('/');
    return slash != uri.npos && positive_number<std::uint16_t>(uri.substr(0, slash)) &&
           positive_number<std::uint64_t>(uri.substr(slash + 1), 16);
}

[[nodiscard]] inline bool discord_url(std::string_view url) noexcept {
    constexpr std::string_view prefix = "https://discord.com/oauth2/authorize?";
    if (!url.starts_with(prefix) || url.size() > maxLine)
        return false;
    url.remove_prefix(prefix.size());
    if (url.empty() || url.find('=') == url.npos)
        return false;
    constexpr std::string_view hex = "0123456789ABCDEFabcdef";
    while (!url.empty()) {
        const auto c = url.front();
        if (c == '%') {
            if (url.size() < 3 || hex.find(url[1]) == hex.npos || hex.find(url[2]) == hex.npos)
                return false;
            url.remove_prefix(3);
        } else if (player_name_alphanumeric(c) || std::string_view{"-._~&=+"}.find(c) != url.npos) {
            url.remove_prefix(1);
        } else {
            return false;
        }
    }
    return true;
}

enum class Reply { invalid, open, ready, error };

// Allow one browser request on an explicit Discord join. An error from a
// helper must be a short player-facing message, never a URI or a debug dump.
[[nodiscard]] inline Reply reply(std::string_view line, PartyLogin login, bool opened) noexcept {
    if (line.starts_with("OPEN ") && login == PartyLogin::discord && !opened && discord_url(line.substr(5)))
        return Reply::open;
    if (line.starts_with("READY ") && local_ticket(line.substr(6)))
        return Reply::ready;
    if (line.starts_with("ERROR ") && line.size() > 6 && line.size() <= 166 &&
        std::ranges::all_of(line.substr(6), [](char c) { return c >= ' ' && c <= '~' && c != '/' && c != '='; }))
        return Reply::error;
    return Reply::invalid;
}
} // namespace party_protocol
} // namespace birch::identity
