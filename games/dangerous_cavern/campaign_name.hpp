#pragma once

#include <cstddef>
#include <string_view>

namespace dangerous_cavern::campaign {

// The game uses a single line from the printable ASCII atlas. A label has
// no authority: controller identity still comes from the host's actor ID.
inline constexpr std::size_t maxPlayerNameLength = 16;

[[nodiscard]] constexpr bool player_name_alphanumeric(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

[[nodiscard]] constexpr bool player_name_char(char c) noexcept {
    return player_name_alphanumeric(c) || c == ' ' || c == '-' || c == '_';
}

[[nodiscard]] constexpr bool valid_player_name(std::string_view name) noexcept {
    if (name.empty() || name.size() > maxPlayerNameLength || name.front() == ' ' ||
        name.back() == ' ' || name.find("  ") != std::string_view::npos)
        return false;
    bool alphanumeric = false;
    for (char c : name) {
        if (!player_name_char(c)) return false;
        alphanumeric |= player_name_alphanumeric(c);
    }
    return alphanumeric;
}

} // namespace dangerous_cavern::campaign
