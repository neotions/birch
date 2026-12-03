#pragma once

#include "birch/math.hpp"
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace birch {

// Positions/lengths are meters, time is seconds, terrain bounds are inclusive cells.
struct Diagnostic {
    std::string code, file, path, message;
    int line = 0;
    [[nodiscard]] std::string text() const;
    [[nodiscard]] std::string json() const;
};
class ContentError : public std::runtime_error {
  public:
    explicit ContentError(Diagnostic diagnostic);
    Diagnostic diagnostic;
};
struct MotorConfig {
    float radius = 0.35F, standing_height = 1.8F;
    float max_speed = 7.0F, ground_acceleration = 38.0F, braking = 46.0F;
    float air_acceleration = 12.0F, gravity = 24.0F, jump_height = 1.3F;
    float coyote_time = 0.10F, jump_buffer = 0.12F;
    float step_height = 0.35F, max_slope_deg = 45.0F;
    float step_forward_min = 0.02F; // Minimum actual forward travel for a Jolt stair step.
    bool flat_foot{};               // World uses a rounded cylinder for stable stair contact.
};
struct CameraConfig {
    float fov_deg = 78.0F, follow_distance = 5.5F, follow_height = 2.0F;
    float mouse_sensitivity = 0.0024F;
};
struct MaterialDef {
    std::uint16_t id = 0;
    std::string name;
    Vec3 color;
};
struct TerrainBox {
    CellCoord min, max;
    std::uint16_t material = 0;
};
struct CheckpointDef {
    std::string id;
    Vec3 position;
    float radius = 1.8F;
};
struct PickupDef {
    std::string id;
    Vec3 position;
    float radius = 0.35F;
    Vec3 color;
    int score = 1;
};
struct GameConfig {
    std::string id, title;
    int fixed_hz = 120;
    float voxel_size = 1.0F;
    Vec3 spawn;
    float spawn_yaw = 0.0F, kill_y = -12.0F;
    MotorConfig motor;
    CameraConfig camera;
    std::vector<MaterialDef> materials;
    std::vector<TerrainBox> terrain;
    std::vector<CheckpointDef> checkpoints;
    std::vector<PickupDef> pickups;
    std::filesystem::path package_root, entry_script;
};
// Atomic publication: returns a fully typed/validated package or throws ContentError.
// The package is trusted local content; paths and resource costs are bounded for accidents.
[[nodiscard]] GameConfig load_game(const std::filesystem::path &package_or_game_yaml);

} // namespace birch
