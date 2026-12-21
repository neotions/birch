#pragma once

#include "game.hpp"

namespace bittitan {
class Arena;
Input combat_replay_input(const Game &game, const Arena &arena);
void load_materials(birch::Renderer &renderer, const std::filesystem::path &assets);
void sweep_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out);
void upload_arena(birch::Renderer &renderer, const Arena &arena);
void capture_downtown(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_city(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_streets(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_basin(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out);
void record_basin(birch::Renderer &renderer, const std::filesystem::path &out,
                  const std::filesystem::path &assets);
void record_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out,
                const std::filesystem::path &assets);
} // namespace bittitan
