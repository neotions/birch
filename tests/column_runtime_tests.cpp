#include "birch/column_runtime.hpp"
#include "birch/content.hpp"

#include <iostream>
#include <map>
#include <stdexcept>
#include <thread>

namespace {
using namespace birch;
using namespace std::chrono_literals;

void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

template <class Condition> void pump_until(ColumnRuntime &runtime, Condition done) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!done()) {
        check(std::chrono::steady_clock::now() < deadline, "World stream did not advance");
        runtime.pump();
        std::this_thread::sleep_for(1ms);
    }
}

struct FakeVisuals : ColumnVisuals {
    struct Column {
        std::size_t expected{}, uploaded{};
        bool published{};
    };
    std::map<ColumnCoord, Column> columns;
    bool fail_upload{};
    std::size_t removals{};

    void begin_terrain_column(ColumnCoord key, std::size_t count) override {
        check(columns.try_emplace(key, Column{count}).second, "duplicate GPU column allocation");
    }

    void upload_terrain_section(ColumnCoord key, std::span<const DrawVertex> vertices, Vec3,
                                float) override {
        if (fail_upload) {
            fail_upload = false;
            throw std::runtime_error("injected upload error");
        }
        auto &column = columns.at(key);
        check(!column.published && !vertices.empty() && vertices.size() % 3 == 0 &&
                  vertices.size() <= column.expected - column.uploaded,
              "invalid staged upload");
        column.uploaded += vertices.size();
    }

    void publish_terrain_column(ColumnCoord key) override {
        auto &column = columns.at(key);
        check(!column.published && column.uploaded == column.expected,
              "partially uploaded column reached draw list");
        column.published = true;
    }

    void remove_terrain_column(ColumnCoord key) noexcept override {
        removals += columns.erase(key);
    }
};

ColumnRuntimeConfig test_config() {
    ColumnRuntimeConfig config;
    config.radii = {0, 0, 0};
    config.workers = 1;
    config.pending_columns = 1;
    config.upload_bytes = 64U * 1024U;
    config.worker_delay = 20ms;
    return config;
}

void stale_and_retry() {
    WorldDefinition definition;
    PhysicsWorld physics;
    FakeVisuals visuals;
    constexpr CellCoord spawn{kWorldSceneCenter + 16, 33, kWorldSceneCenter + 16},
        east{kWorldSceneCenter + 80, 33, kWorldSceneCenter + 16};
    const ColumnCoord second = columnOf(east);
    {
        ColumnRuntime runtime(definition, kWorldSceneBounds, physics, &visuals, test_config());
        runtime.update_observer(spawn);
        runtime.pump();
        check(!runtime.collision_ready(kMiniColumn), "slow worker fabricated spawn collision");
        check(runtime.visible_ray(definition.spawn(), {1, 0, 0}, 1).status ==
                  QueryStatus::missingWorld,
              "hover inspected unloaded cells");

        pump_until(runtime, [&] { return visuals.columns.contains(kMiniColumn); });
        check(!runtime.resident(kMiniColumn) && !visuals.columns.at(kMiniColumn).published &&
                  physics.section_count() == 0,
              "column published before its upload completed");
        runtime.update_observer(east);
        pump_until(runtime, [&] { return runtime.collision_ready(second); });
        check(!visuals.columns.contains(kMiniColumn) && runtime.stats().stale_results == 1 &&
                  runtime.stats().loaded_columns == 1,
              "stale partially uploaded column reached SDL or physics");

        runtime.update_observer(spawn);
        visuals.fail_upload = true;
        bool failed = false;
        try {
            pump_until(runtime, [&] { return runtime.collision_ready(kMiniColumn); });
        } catch (const std::runtime_error &error) {
            check(std::string_view(error.what()) == "injected upload error",
                  "unexpected World graphics failure");
            failed = true;
        }
        check(failed && !runtime.resident(kMiniColumn), "partial result published after failure");
        pump_until(runtime, [&] { return runtime.collision_ready(kMiniColumn); });
        check(runtime.stats().loaded_columns == 2 && runtime.stats().retired_columns == 1 &&
                  runtime.stats().collider_bytes == physics.section_bytes(),
              "column retry corrupted residency or accounting");
    }
    check(physics.section_count() == 0 && physics.section_bytes() == 0 && visuals.columns.empty() &&
              visuals.removals == 3,
          "runtime did not release its GPU and Jolt allocations");
}

void guard_preserves_vertical_motion() {
    World world;
    std::vector<VoxelEdit> floor;
    for (std::int64_t z = 0; z < 6; ++z)
        for (std::int64_t x = 0; x < 6; ++x)
            floor.push_back({{x, 0, z}, MaterialId{1}, std::nullopt});
    check(world.edit(floor).ok, "build guarded motor floor");
    PhysicsWorld physics;
    for (const auto &[section, mesh] : world.meshes())
        check(physics.set_section_mesh(section, mesh), "adopt guarded motor floor");
    CharacterMotor motor(physics, MotorConfig{}, {2, 1, 2});
    for (int tick = 0; tick < 12; ++tick)
        motor.fixed_step({});
    check(motor.grounded(), "motor fixture has no floor");

    const MotorMovementGuard guard{
        nullptr, [](void *, Vec3, Vec3 end, float radius) { return end.x + radius <= 2.5F; }};
    motor.add_impulse({20, 0, 0});
    for (int tick = 0; tick < 12; ++tick)
        motor.fixed_step({{1, 0, 0}, tick == 0}, 1.0F / 120.0F, guard);
    check(motor.position().x < 2.15F && motor.position().y > 1.2F,
          "streaming boundary blocked a jump or allowed prior momentum through");
    // Air steering first has to reverse the velocity accumulated on the
    // safe side. Leave enough ticks for that reversal and a clear retreat.
    for (int tick = 0; tick < 48; ++tick)
        motor.fixed_step({{-1, 0, 0}, false}, 1.0F / 120.0F, guard);
    check(motor.position().x < 1.9F, "guard trapped player against the boundary");
}
} // namespace

int main() {
    try {
        stale_and_retry();
        guard_preserves_vertical_motion();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
