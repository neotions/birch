#pragma once

#include <optional>
#include <stdexcept>
#include <new>
#include <string>
#include <string_view>

namespace birch::app::diagnostics {
// Only use short developer-authored constants. Never pass through a display
// name, arbitrary exception, path, user command or network payload.
using Sender = std::string (*)(std::string_view);
struct Product {
    const char *name, *version, *packs;
    Sender send = nullptr;
};

#ifdef BIRCH_ALPHA_CONSOLE
std::optional<int> launch(int &argc, char **&argv, Product product);
void event(std::string_view tag) noexcept;
void location(std::string_view mode, std::string_view room, std::string_view target) noexcept;
#else
inline void event(std::string_view) noexcept {}
inline void location(std::string_view, std::string_view, std::string_view) noexcept {}
#endif
inline void exception(const std::exception &error) noexcept {
    const std::string_view message{error.what()};
    if (message == "World collision ring exceeds resident GPU byte budget") event("gpu-budget");
    else if (message == "World collision ring exceeds resident CPU byte budget") event("cpu-budget");
    else if (message.starts_with("BIRCH_BUDGET:")) event("frame-budget");
    else if (message.starts_with("BIRCH_GPU:")) event("gpu-error");
    else if (message.starts_with("BIRCH_ASSET:")) event("asset-error");
    else if (dynamic_cast<const std::bad_alloc *>(&error)) event("out-of-memory");
    else if (dynamic_cast<const std::out_of_range *>(&error)) event("range-error");
    else event("exception");
}
} // namespace birch::app::diagnostics
