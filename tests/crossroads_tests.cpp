#include "birch/chunk_streamer.hpp"
#include "birch/content.hpp"
#include "birch/garden.hpp"
#include "birch/physics.hpp"

#include <cstdlib>
#include <iostream>

namespace {
using namespace birch;
constexpr WorldBounds bounds{{0, 0, 0}, {1024, 128, 1024}};
constexpr float voxelSize = 1.0F / 3.0F;
constexpr CellCoord crossroads{512, 9, 512};
constexpr ColumnCoord gardenColumn = columnOf(crossroads);
constexpr float step = 1.0F / 120.0F;

void check(bool pass, const char *message) {
    if (!pass) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

// Authored test fixture, not a streaming terrain implementation. Prebuild a
// small strip with the usual Birch mesher, then attach and detach its actual
// Jolt colliders as the stream policy admits and retires columns.
World makeRoad() {
    World world(MaterialRegistry::defaults(), voxelSize, bounds);
    std::vector<VoxelEdit> cells;
    for (std::int64_t z = 496; z < 760; ++z)
        for (std::int64_t x = 506; x < 522; ++x)
            cells.push_back({{x, 8, z}, MaterialId{4}, std::nullopt});
    for (std::int64_t z = 506; z < 522; ++z)
        for (std::int64_t x = 496; x < 528; ++x)
            cells.push_back({{x, 8, z}, MaterialId{4}, std::nullopt});
    check(world.edit(cells).ok, "build native crossroads road");
    return world;
}

ColumnCoord columnOfSection(SectionCoord s) {
    return columnOf({s.x * kSectionSize, 0, s.z * kSectionSize});
}

void reconcile(const World &road, PhysicsWorld &physics, ChunkStreamer &stream,
               CellCoord observer) {
    for (const auto retired : stream.moveObserver(observer))
        for (const auto &[key, mesh] : road.meshes()) {
            (void)mesh;
            if (columnOfSection(key) == retired)
                physics.remove_section(key);
        }
    while (const auto next = stream.takeRequest()) {
        for (const auto &[key, mesh] : road.meshes())
            if (columnOfSection(key) == next->column)
                check(physics.set_section_mesh(mesh), "install resident road collider");
        check(stream.markResident(*next), "mark road column ready");
    }
}
} // namespace

int main() {
    const auto road = makeRoad();
    PhysicsWorld physics;
    // Small radii make unload and reload testable in a short walk. The other
    // suite covers the production-sized 2/4/5 draft window separately.
    ChunkStreamer stream(bounds, {0, 1, 1});
    reconcile(road, physics, stream, crossroads);
    const Vec3 spawn{(static_cast<float>(crossroads.x) + .5F) * voxelSize, 9 * voxelSize,
                     (static_cast<float>(crossroads.z) + .5F) * voxelSize};
    CharacterMotor player(physics, MotorConfig{}, spawn);
    GardenPlot live({1, 3, 120, 100}, 6, 0), streamed({1, 3, 120, 100}, 6, 0);
    live.setWatered(0, true, 0);
    streamed.setWatered(0, true, 0);

    bool evicted = false, returned = false;
    for (GrowthTick tick = 1; tick <= 1680; ++tick) {
        const Vec3 intent{0, 0, tick <= 840 ? 1.0F : -1.0F};
        player.fixed_step({intent, false}, step);
        const auto p = player.position();
        const auto cell = road.cellAt(p);
        check(cell.has_value() && std::abs(p.y - spawn.y) < .08F,
              "cross the streaming seam without falling");
        reconcile(road, physics, stream, *cell);
        live.advanceTo(tick);
        if (stream.resident(gardenColumn)) {
            streamed.advanceTo(tick);
            returned = returned || evicted;
        } else if (!evicted) {
            evicted = true;
            check(!physics.raycast(spawn + Vec3{0, 2, 0}, {0, -4, 0}),
                  "eviction actually removes native collision at crossroads");
        }
    }
    check(evicted && returned, "native walk unloads and revisits the garden");
    check(physics.raycast(spawn + Vec3{0, 2, 0}, {0, -4, 0}).has_value(),
          "return restores native ground collision");
    check(streamed.stage(0, 0) == live.stage(0, 0) && streamed.stage(1, 0) == live.stage(1, 0) &&
              streamed.stage(0, 0) > streamed.stage(1, 0),
          "watered plot catches up exactly after walking out and back");
}
