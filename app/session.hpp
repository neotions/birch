#pragma once
#include "birch/content.hpp"
#include "birch/physics.hpp"
#include "birch/script.hpp"
#include <memory>
#include <unordered_map>

namespace birch::app {
// Application composition. Renderer and device input remain outside authoritative state.
inline World makeWorld(const GameConfig &cfg) {
    MaterialRegistry registry;
    for (const auto &m : cfg.materials) {
        auto id = registry.add({m.name, {m.color.x, m.color.y, m.color.z, 1}, true, true});
        if (id != m.id)
            throw std::runtime_error(
                "BIRCH_CONTENT: materials must have contiguous IDs starting at1");
    }
    World world(std::move(registry), cfg.voxel_size);
    std::unordered_map<CellCoord, MaterialId, CellHash> cells;
    for (const auto &box : cfg.terrain)
        for (auto z = box.min.z; z <= box.max.z; ++z)
            for (auto y = box.min.y; y <= box.max.y; ++y)
                for (auto x = box.min.x; x <= box.max.x; ++x)
                    cells[{x, y, z}] = box.material;
    std::vector<VoxelEdit> edits;
    edits.reserve(cells.size());
    for (const auto &[p, m] : cells)
        edits.push_back({p, m, {}});
    auto result = world.edit(edits);
    if (!result)
        throw std::runtime_error("BIRCH_WORLD: " + result.error);
    return world;
}
struct Session {
    GameConfig config;
    World world;
    PhysicsWorld physics;
    std::unique_ptr<CharacterMotor> motor;
    ScriptRuntime script;
    explicit Session(const std::filesystem::path &p)
        : config(load_game(p)), world(makeWorld(config)), script(config) {
        for (const auto &[key, mesh] : world.meshes()) {
            (void)key;
            physics.set_section_mesh(mesh);
        }
        motor = std::make_unique<CharacterMotor>(physics, config.motor, config.spawn);
    }
    void invalidate_active(const std::string &reason) {
        const auto &state = script.snapshot();
        if (state.started && !state.finished)
            script.invalidate(reason);
    }
    void reset(bool all) {
        Vec3 pos;
        if (all) {
            script.restart();
            pos = config.spawn;
        } else
            pos = script.respawn();
        if (!motor->teleport(pos))
            throw std::runtime_error("BIRCH_SPAWN: respawn marker blocked");
    }
    void tick(MotorInput input, float dt) {
        motor->fixed_step(input, dt);
        const auto pos = motor->position();
        if (pos.y < config.kill_y) {
            reset(false);
            return;
        }
        const auto &state = script.snapshot();
        std::size_t checkpoint = 0, pickup = 0;
        if (state.checkpoint < config.checkpoints.size()) {
            const auto &c = config.checkpoints[state.checkpoint];
            if (length(pos - c.position) <= c.radius)
                checkpoint = state.checkpoint + 1;
        }
        for (std::size_t n = 0; n < config.pickups.size(); ++n) {
            const auto &p = config.pickups[n];
            if (n < state.collected.size() && !state.collected[n] &&
                length(pos + Vec3{0, .9F, 0} - p.position) <
                    p.radius + config.motor.radius + .45F) {
                pickup = n + 1;
                break;
            }
        }
        script.tick(dt, length(input.direction) > .01F || input.jump_pressed, checkpoint, pickup);
    }
};

} // namespace birch::app
