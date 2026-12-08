#pragma once

#include "birch/player_content.hpp"
#include "birch/behavior.hpp"
#include "birch/content.hpp"
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace birch {

PlayerContent load_player_content(const std::filesystem::path &source);
GazeBehaviorDefinition load_gaze_behavior(const std::filesystem::path &source);

struct RunState {
    bool started = false, finished = false, valid = true;
    double elapsed = 0.0;
    std::size_t checkpoint = 0; // Number reached; 0 means initial spawn.
    int score = 0, respawns = 0;
    std::vector<bool> collected;
    std::string hud_title, hud_status, invalid_reason;
};
class ScriptError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};
// Main-thread only. Value-only API, no world pointers or native engine lifetime exposure.
// Package code is trusted local code, not an isolation boundary for hostile mods.
class ScriptRuntime {
  public:
    explicit ScriptRuntime(const GameConfig &config);
    ~ScriptRuntime();
    ScriptRuntime(ScriptRuntime &&) noexcept;
    ScriptRuntime &operator=(ScriptRuntime &&) noexcept;
    ScriptRuntime(const ScriptRuntime &) = delete;
    ScriptRuntime &operator=(const ScriptRuntime &) = delete;
    // Trigger indices are one-based; zero means no trigger. Out-of-order hits are ignored by Lua.
    void tick(double dt, bool moving, std::size_t checkpoint_hit = 0, std::size_t pickup_hit = 0);
    void restart();
    [[nodiscard]] Vec3 respawn();
    void invalidate(const std::string &reason);
    [[nodiscard]] const RunState &snapshot() const noexcept;
    [[nodiscard]] std::size_t memory_bytes() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace birch
