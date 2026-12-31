#pragma once

#include "game.hpp"
#include <functional>

namespace bittitan {
class Arena;
Input combat_replay_input(const Game &game, const Arena &arena);
void load_materials(birch::Renderer &renderer, const std::filesystem::path &assets);
void sweep_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out);
void upload_arena(birch::Renderer &renderer, const Arena &arena,
                  const std::function<void(size_t)> &progress = {});
void capture_downtown(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_viper(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_range(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_map_backdrops(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_city(birch::Renderer &renderer, const std::filesystem::path &out);
void profile_map(birch::Renderer &renderer, std::string_view name);
void capture_lighting(birch::Renderer &renderer, const std::filesystem::path &out);
void check_first_light();
void capture_first_light(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_heavenfall(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_uplink(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_breakers(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_fissure(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_assault(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_olympus(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_eden(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_streets(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_basin(birch::Renderer &renderer, const std::filesystem::path &out);
void capture_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out);
void record_basin(birch::Renderer &renderer, const std::filesystem::path &out,
                  const std::filesystem::path &assets);
} // namespace bittitan
