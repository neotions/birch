#pragma once

#include "birch/world_play.hpp"
#include "demo_worlds.hpp"

#include <stdexcept>

namespace birch_demo::lab_burst {

using namespace birch;

inline constexpr std::string_view name = "Explosion Chamber";
inline constexpr std::string_view burstLabel = "Voxel burst";
inline constexpr std::string_view resetLabel = "Reset test wall";
inline constexpr WorldBounds room{{76, 0, 176}, {111, 35, 213}};
inline constexpr int floorY = 12;
inline constexpr int seamZ = 192;
inline constexpr int targetX = 92;
inline constexpr int centerZ = seamZ - 1;
inline constexpr int controlX = 103;
inline constexpr int burstZ = 187;
inline constexpr int resetZ = 196;

constexpr Vec3 pos(float x, float y, float z) noexcept {
    return Vec3{x, y, z} * kWorldVoxelSize;
}
inline constexpr Vec3 entrance = pos(109.5F, floorY, 193.5F);
inline constexpr Vec3 burstPosition = pos(controlX + .5F, 15.F, burstZ + .5F);
inline constexpr Vec3 resetPosition = pos(controlX + .5F, 15.F, resetZ + .5F);
inline constexpr Vec3 viewPosition = pos(106.5F, floorY, centerZ + .5F);

constexpr bool target(CellCoord cell) noexcept {
    return (cell.x == targetX || cell.x == targetX + 1) &&
           cell.y >= floorY && cell.y < 23 && cell.z >= 184 && cell.z < 199;
}

// Integer game cells. The extra vertical row leaves room for the native
// standing capsule, and the floor is outside the edit set by construction.
constexpr bool removes(CellCoord cell) noexcept {
    if (!target(cell)) return false;
    const auto distanceY = cell.y < 14 ? 14 - cell.y : cell.y - 14;
    const auto dy = distanceY > 0 ? distanceY - 1 : 0;
    const auto dz = cell.z - centerZ;
    return dy * dy + dz * dz <= 9;
}

constexpr auto cells() {
    std::array<CellCoord, 74> result{};
    std::size_t i = 0;
    for (int x = targetX; x <= targetX + 1; ++x)
        for (int y = floorY; y < 23; ++y)
            for (int z = 184; z < 199; ++z)
                if (CellCoord cell{x,y,z}; removes(cell)) {
                    if (i == result.size()) throw std::logic_error("Voxel burst stencil overflow");
                    result[i++] = cell;
                }
    if (i != result.size()) throw std::logic_error("Incorrect voxel burst stencil size");
    return result;
}

inline constexpr auto stencil = cells();
static_assert(stencil.size() <= 128);

inline MaterialId find(const WorldDefinition &world, std::string_view key) {
    const auto id = world.materials().find(key);
    if (!id || !world.materials()[*id].solid)
        throw std::logic_error("Unknown material in Laboratory explosion chamber");
    return *id;
}

// The existing Lab is still a legacy world. Supply the wing to its generic
// interior slot; the renderer, terrain worker and physics never name this room.
inline WorldDefinition definition() {
    WorldDefinition world = DemoWorldDefinition{WorldMode::laboratory};
    const auto panel = find(world, "world:lab-panel");
    const auto ground = find(world, "world:lab-floor");
    const auto amber = find(world, "world:lab-mark");
    const auto gray = find(world, "world:lab-tile");
    const auto rock = find(world, "world:stone");
    add_demo_interior(world, {
        room, SceneLandmark{"Laboratory", name, entrance, {}}, floorY,
        [=](CellCoord c) -> MaterialId {
            const auto [x,y,z] = c;
            if (y < floorY - 1) return rock;
            if (y == 34) return x % 8 == 4 ? amber : panel;
            // Only the east doorway joins the existing central hall.
            const bool door = z >= 189 && z < 198 && y < 23;
            if (x == room.min.x || z == room.min.z || z == room.max.z - 1 ||
                (x == room.max.x - 1 && !door))
                return y == 17 ? gray : panel;
            if (y == floorY - 1) {
                if (x == 105 || (x > 105 && (z == 189 || z == 197))) return amber;
                return (x / 4 + z / 4) % 2 == 0 ? ground : panel;
            }
            if (target(c))
                return (y == 22 || z == 184 || z == 198) ? amber : gray;
            if (x >= controlX - 1 && x <= controlX + 1 && y < 15 &&
                (std::abs(z - burstZ) <= 1 || std::abs(z - resetZ) <= 1))
                return y == 14 ? panel : gray;
            return 0;
        }
    });
    return world;
}

struct Session {
    bool pending{};
    bool cleared{};
    std::size_t lastChanged{};
    TerrainEditStatus last = TerrainEditStatus::idle;

    [[nodiscard]] std::string hint(bool reset) const {
        if (pending) return "Updating terrain and collision";
        if (last == TerrainEditStatus::occupied) return "Opening occupied. Leave it clear to reset.";
        if (last == TerrainEditStatus::unavailable || last == TerrainEditStatus::busy)
            return "Terrain not ready. Try again.";
        if (last != TerrainEditStatus::idle && last != TerrainEditStatus::committed)
            return "Edit rejected. Test wall unchanged.";
        if (reset) return cleared ? "F / X to restore the wall" : "Wall intact";
        return cleared ? std::to_string(lastChanged) + " blocks cleared. No drops."
                       : "F / X to clear an opening";
    }
};

inline bool install(WorldPlay &world) {
    if (world.definition().laboratory_room(entrance) != name) return false;
    const auto panel = find(world.definition(), "world:lab-tile");
    auto state = std::make_shared<Session>();
    const auto request = [&world, state, panel](bool reset) {
        if (state->pending || reset != state->cleared) return;
        std::array<VoxelEdit, stencil.size()> edits{};
        const MaterialId desired = reset ? panel : 0;
        for (std::size_t i = 0; i < stencil.size(); ++i) {
            const auto cell = stencil[i];
            const auto old = world.terrain().read_terrain(cell);
            if (old.status != CellStatus::resident) {
                state->last = TerrainEditStatus::unavailable;
                return;
            }
            if (old.material != (reset ? 0 : panel)) {
                state->last = TerrainEditStatus::stale;
                return;
            }
            edits[i] = {cell, desired, old.material};
        }
        const auto status = world.submit_terrain_edit(edits,
            [state, reset](TerrainEditStatus result) {
                state->last = result;
                state->pending = false;
                if (result == TerrainEditStatus::committed) {
                    state->cleared = !reset;
                    state->lastChanged = stencil.size();
                }
            });
        state->last = status;
        state->pending = status == TerrainEditStatus::preparing || status == TerrainEditStatus::ready;
    };
    const auto add = [&](bool reset, Vec3 point, Color color, std::string_view label) {
        return world.add_interaction_prop({
            label, {point - Vec3{.23F, 0, .23F}, point + Vec3{.23F, .30F, .23F}}, color,
            [state, reset] { return state->hint(reset); }
        }, [request, reset](EntityHandle) { request(reset); });
    };
    return add(false, burstPosition, {.96F, .60F, .21F, 1.F}, burstLabel).has_value() &&
           add(true, resetPosition, {.38F, .71F, .78F, 1.F}, resetLabel).has_value();
}

} // namespace birch_demo::lab_burst
