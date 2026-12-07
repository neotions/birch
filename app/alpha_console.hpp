#pragma once

#include <optional>

namespace birch::app {

// Explorer's desktop shortcut gives the console-subsystem executable its own
// console. In that case the parent supervises a child in the same console.
std::optional<int> alpha_console(int argc, char *argv[]);

} // namespace birch::app
