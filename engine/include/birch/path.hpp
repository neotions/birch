#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace birch {
// SDL arguments, YAML paths, and diagnostics use UTF-8 on every platform.
// Constructing a Windows filesystem::path directly from char uses the current
// code page; u8path is deprecated in C++20. Explicit char8_t strings avoid both.
inline std::filesystem::path path_from_utf8(std::string_view text) {
    return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
inline std::string path_to_utf8(const std::filesystem::path &path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}
} // namespace birch
