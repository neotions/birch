#include "../app/mountain_vista_plane_input.hpp"
#include "../games/birch_demo/mountain_vista_plane.hpp"
#include "../games/birch_demo/world_catalog.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <string>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

bool ready(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + 25s;
    do {
        play.pump();
        if (play.ready())
            return true;
        std::this_thread::sleep_for(1ms);
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

void drive(WorldPlay &play, VistaPlane &plane, VistaPlane::Input input) {
    play.pump();
    plane.step(play, input);
    // Pedestrian controls still get delivered to WorldPlay. They must not
    // introduce any extra seat/player displacement while the mount exists.
    play.tick(MotorInput{.direction = {1.F, 0.F, 0.F}, .jump_pressed = true});
}

void expect_same_seat(const WorldPlay &play, const VistaPlane &plane) {
    const auto pose = plane.pose();
    const auto *entity = play.entities().get(plane.entity());
    ASSERT_NE(entity, nullptr);
    EXPECT_LT(length(entity->position - pose.position), .001F);
    const auto expected = pose.position + pose.right * VistaPlane::seatOffset.x +
        pose.up * VistaPlane::seatOffset.y + pose.forward * VistaPlane::seatOffset.z;
    EXPECT_LT(length(play.position() - expected), .001F);
}

TEST(FlightMotion, TurnsByBankingThenLevelsAndGlidesWhenPowerIsReleased) {
    FlightState state{.position = {0.F, 15.F, 0.F}, .velocity = {0.F, 0.F, -18.F},
                      .throttle = .78F, .grounded = false};
    for (int i = 0; i < 240; ++i)
        state = step_flight_motion(state, {.power = 1.F, .roll = 1.F}, VistaPlane::tuning, kWorldFixedStep);
    const auto held = state;
    EXPECT_GT(held.bank, .65F);
    EXPECT_GT(held.position.x, 8.F);
    EXPECT_GT(held.heading, .55F);
    for (int i = 0; i < 120; ++i)
        state = step_flight_motion(state, {}, VistaPlane::tuning, kWorldFixedStep);
    EXPECT_LT(state.throttle, .05F);
    EXPECT_GT(state.bank, .01F);
    EXPECT_LT(state.bank, .045F);
    EXPECT_GT(length(state.position - held.position), 12.F);
    const auto frame = flight_frame(state);
    EXPECT_NEAR(dot(frame.forward, frame.right), 0.F, 1.e-5F);
    EXPECT_NEAR(dot(frame.up, frame.right), 0.F, 1.e-5F);
}

TEST(FlightMotion, PullingUpWithNoAirspeedSinksAndAPoweredNoseDownRecovers) {
    FlightState state{.position = {0.F, 60.F, 0.F}, .velocity = {0.F, 0.F, -4.F},
                      .pitch = .35F, .grounded = false};
    for (int i = 0; i < 120; ++i)
        state = step_flight_motion(state, {.power = 1.F, .pitch = 1.F}, VistaPlane::tuning, kWorldFixedStep);
    EXPECT_LT(state.position.y, 57.F);
    EXPECT_LT(state.velocity.y, -6.F);
    EXPECT_LT(state.pitch, -.15F);
    for (int i = 0; i < 600; ++i)
        state = step_flight_motion(state, {.power = 1.F, .pitch = i < 168 ? -.6F : 0.F},
                                   VistaPlane::tuning, kWorldFixedStep);
    EXPECT_GT(state.position.y, 31.F);
    EXPECT_GT(state.velocity.y, 0.F);
    EXPECT_GT(-state.velocity.z, 18.F);
    EXPECT_LT(std::abs(state.pitch), .05F);
    EXPECT_FALSE(state.grounded);
}

TEST(FlightControls, MouseYawAndPitchChangeTheActualAircraftPose) {
    app::VistaPlanePilot pilot;
    FlightState state{.position = {0.F, 100.F, 0.F}, .velocity = {0.F, 0.F, -20.F},
                      .throttle = .95F, .grounded = false};
    pilot.mouse(120.F, -58.F, state.heading, false, false);
    for (int i = 0; i < 112; ++i)
        state = step_flight_motion(state, pilot.controls(state.heading, true, 0.F),
                                   VistaPlane::tuning, kWorldFixedStep);
    const auto afterRight = state;
    EXPECT_GT(state.heading, .24F);
    EXPECT_GT(flight_frame(state).forward.y, .08F);
    EXPECT_GT(state.position.x, 2.F);
    pilot.mouse(-200.F, 90.F, state.heading, false, false);
    for (int i = 0; i < 140; ++i)
        state = step_flight_motion(state, pilot.controls(state.heading, true, 0.F),
                                   VistaPlane::tuning, kWorldFixedStep);
    EXPECT_LT(state.heading, afterRight.heading - .44F);
    EXPECT_LT(flight_frame(state).forward.y, -.035F);
}

TEST(FlightControls, MouseTargetsNoseWhilePanLeavesPilotInputsAlone) {
    app::VistaPlanePilot pilot;
    const float start = std::numbers::pi_v<float> - .02F;
    pilot.mouse(130.F, -60.F, start, false, false);
    const auto intent = pilot.controls(start, true, -1.F);
    EXPECT_GT(intent.pitch, .30F);
    EXPECT_GT(intent.yaw, .8F);
    EXPECT_EQ(intent.roll, -1.F);
    EXPECT_EQ(intent.power, 1.F);
    pilot.mouse(-1000.F, 1000.F, start, true, false);
    const auto afterPan = pilot.controls(start, false, 1.F);
    EXPECT_EQ(afterPan.pitch, intent.pitch);
    EXPECT_EQ(afterPan.yaw, intent.yaw);
    EXPECT_EQ(afterPan.roll, 1.F);
    EXPECT_EQ(afterPan.power, 0.F);
    // Once yaw crosses the requested heading (including across +/-pi),
    // the mouse goal retires rather than fighting further keyboard banking.
    EXPECT_EQ(pilot.controls(-std::numbers::pi_v<float> + .43F, true, 1.F).yaw, 0.F);
    EXPECT_EQ(pilot.controls(-std::numbers::pi_v<float> + .70F, true, 0.F).yaw, 0.F);
    pilot.reset();
    pilot.mouse(0.F, -40.F, start, false, true);
    EXPECT_LT(pilot.controls(start, false, 0.F).pitch, 0.F);
}

TEST(MountainVistaPlane, BoardsTakesOffOnWAndLandsOnTheRealRunway) {
    auto mount = mount_world(WorldMode::mountainVista);
    WorldPlay play{std::move(mount.definition), nullptr, demo_streaming_config(WorldMode::mountainVista)};
    VistaPlane plane{play};
    const auto start = plane.pose().position;
    play.teleport(vista_zipline::world_position(VistaPlane::parking) + Vec3{-1.2F, .035F, 0.F});
    ASSERT_TRUE(ready(play));
    for (int i = 0; i < 8; ++i)
        play.tick({});
    const auto player = play.player_handle();
    const auto health = play.health();
    const auto aim = normalized(start + Vec3{0.F, .35F, 0.F} - play.eye());
    EXPECT_FALSE(plane.interact(play, play.eye(), -aim));
    ASSERT_TRUE(plane.interact(play, play.eye(), aim));
    ASSERT_TRUE(plane.riding(play));
    expect_same_seat(play, plane);

    std::optional<float> takeoffZ;
    for (int i = 0; i < 690 && plane.pose().position.y < start.y + .79F; ++i) {
        drive(play, plane, {.power = 1.F});
        if (!plane.pose().grounded && !takeoffZ)
            takeoffZ = plane.pose().position.z;
        if (i % 24 == 0)
            std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(takeoffZ);
    ASSERT_FALSE(plane.pose().grounded);
    ASSERT_GT(plane.pose().position.y - start.y, .75F) <<
        "Takeoff ended at Z=" << plane.pose().position.z <<
        ", blocked=" << static_cast<int>(plane.pose().blocked);
    EXPECT_GT(plane.pose().speed, 11.F);
    EXPECT_GT(*takeoffZ, start.z + 9.F);
    EXPECT_LT(*takeoffZ, start.z + 33.F);
    EXPECT_GT(plane.pose().position.z, start.z + 25.F);
    EXPECT_GT(plane.pose().forward.y, .035F);
    EXPECT_FALSE(plane.dismount(play));
    expect_same_seat(play, plane);

    // Low circuit parallel to the original runway center, not a teleport or
    // a test-mode flight path. Watch the committed pose for the flare.
    const auto yAtRotation = plane.pose().position.y;
    bool flare = false, observedSink = false;
    auto priorY = yAtRotation;
    for (int i = 0; i < 760 && !plane.pose().grounded; ++i) {
        flare = flare || (observedSink && plane.pose().position.y - start.y < .74F);
        drive(play, plane, {.pitch = flare ? .065F : -.44F});
        observedSink = observedSink || plane.pose().position.y < priorY - .007F;
        priorY = plane.pose().position.y;
        if (i % 24 == 0)
            std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(plane.pose().grounded) << "Approach Y=" << plane.pose().position.y <<
        ", Z=" << plane.pose().position.z << ", blocked=" << static_cast<int>(plane.pose().blocked);
    EXPECT_TRUE(observedSink);
    EXPECT_NEAR(plane.pose().position.y, start.y, .2F);
    const auto onRunway = [](Vec3 p) {
        return p.x >= static_cast<float>(vista_airfield::runwayMin.x) * kWorldVoxelSize &&
               p.x < static_cast<float>(vista_airfield::runwayMax.x) * kWorldVoxelSize &&
               p.z >= static_cast<float>(vista_airfield::runwayMin.z) * kWorldVoxelSize &&
               p.z < static_cast<float>(vista_airfield::runwayMax.z) * kWorldVoxelSize;
    };
    const auto touchdown = plane.pose().position;
    EXPECT_TRUE(onRunway(touchdown));
    for (int i = 0; i < 300 && plane.pose().speed > .35F; ++i)
        drive(play, plane, {});
    ASSERT_LT(plane.pose().speed, .45F);
    ASSERT_TRUE(plane.dismount(play));
    EXPECT_FALSE(plane.riding(play));
    EXPECT_EQ(play.player_handle(), player);
    EXPECT_EQ(play.health(), health);
    const auto landed = plane.pose().position;
    EXPECT_TRUE(onRunway(landed));
    EXPECT_GT(length(landed - start), 35.F);
    RecordProperty("takeoff_from_park_m", std::to_string(*takeoffZ - start.z));
    RecordProperty("touchdown_from_park_m", std::to_string(touchdown.z - start.z));
    RecordProperty("stop_from_park_m", std::to_string(landed.z - start.z));
    EXPECT_NEAR(play.position().y, static_cast<float>(VistaPlane::parking.y) * kWorldVoxelSize, .12F);
    ASSERT_TRUE(plane.interact(play, play.eye(), normalized(landed + Vec3{0.F, .35F, 0.F} - play.eye())));
    EXPECT_TRUE(plane.riding(play)) << "the interaction must move with the landed plane";
    expect_same_seat(play, plane);
}

TEST(MountainVistaPlane, MeadowDepartureClearsTheOpenValleyAtCruise) {
    auto mount = mount_world(WorldMode::mountainVista);
    WorldPlay play{std::move(mount.definition), nullptr, demo_streaming_config(WorldMode::mountainVista)};
    VistaPlane plane{play};
    const auto start = plane.pose();
    play.teleport(vista_zipline::world_position(VistaPlane::parking) + start.right * 1.65F +
                  Vec3{0.F, .035F, 0.F});
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(plane.interact(play, play.eye(), normalized(start.position - play.eye())));
    ASSERT_TRUE(plane.riding(play));
    app::VistaPlanePilot pilot;
    std::size_t blocked = 0;
    const auto distance = [&] { return dot(plane.pose().position - start.position, start.forward); };
    for (int i = 0; i < 1500 && distance() < 150.F; ++i) {
        drive(play, plane, pilot.controls(plane.pose().heading, true, 0.F));
        if (plane.pose().blocked == VistaPlane::Blocked::terrain)
            ++blocked;
        if (i % 12 == 0)
            std::this_thread::sleep_for(1ms);
    }
    EXPECT_GE(distance(), 150.F);
    EXPECT_EQ(blocked, 0U);
    EXPECT_FALSE(plane.pose().grounded);
    EXPECT_GT(plane.pose().position.y - start.position.y, 6.F);
    EXPECT_GE(plane.pose().speed, 18.F);
    EXPECT_LE(plane.pose().speed, 24.F);
    RecordProperty("departure_m", std::to_string(distance()));
    RecordProperty("climb_m", std::to_string(plane.pose().position.y - start.position.y));
    RecordProperty("cruise_mps", std::to_string(plane.pose().speed));
    expect_same_seat(play, plane);
}

// Deliberately lives beyond the nose/seat path: only the right wing can
// touch this narrow pier. Flat ground and constant dimensions isolate it.
class WingPierWorld final : public WorldSceneProvider {
  public:
    explicit WingPierWorld(bool pier = true) : pier_(pier) {}
    [[nodiscard]] WorldBounds bounds() const noexcept override {
        return {{2112, 0, 2368}, {2368, 352, 2816}};
    }
    [[nodiscard]] SceneBiome biome() const noexcept override { return {"wing-pier", "Wing Pier"}; }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return 0; }
    [[nodiscard]] Vec3 spawn() const noexcept override {
        return vista_zipline::world_position(VistaPlane::parking) + Vec3{-1.2F, .035F, 0.F};
    }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                  std::span<MaterialId> cells) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        const auto top = surface(x, z);
        std::fill_n(cells.begin(), std::min(cells.size(), static_cast<std::size_t>(top)), solid_);
        return {.top = top};
    }
    [[nodiscard]] MaterialId material(CellCoord p) const override {
        return bounds().contains(p) && p.y < surface(p.x, p.z) ? solid_ : MaterialId{0};
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        return {surface(x, z), {.3F, .3F, .3F, 1.F}};
    }

    static constexpr std::int64_t pierX = VistaPlane::parking.x - 8;
    static constexpr std::int64_t pierZ = VistaPlane::parking.z + 20;

  private:
    [[nodiscard]] int surface(std::int64_t x, std::int64_t z) const noexcept {
        return pier_ && x == pierX && z == pierZ ? 301 : 294;
    }
    bool pier_;
    MaterialRegistry materials_;
    MaterialId solid_ = materials_.add({"test:wing-pier", {.3F, .3F, .3F, 1.F}});
};

TEST(MountainVistaPlane, SweepsTheWingtipAndKeepsSeatAndHullAtLastClearPose) {
    ColumnRuntimeConfig config;
    config.column_bytes = 32U * 1024U * 1024U;
    WorldPlay play{WorldDefinition{std::make_shared<WingPierWorld>()}, nullptr, config};
    VistaPlane plane{play};
    ASSERT_TRUE(ready(play));
    ASSERT_TRUE(plane.interact(play, play.eye(),
        normalized(plane.pose().position + Vec3{0.F, .35F, 0.F} - play.eye())));
    ASSERT_TRUE(plane.riding(play));

    bool blocked = false;
    for (int i = 0; i < 450 && !blocked; ++i) {
        const auto before = plane.pose();
        drive(play, plane, {.power = 1.F});
        const auto current = plane.pose();
        blocked = current.blocked == VistaPlane::Blocked::terrain;
        if (blocked) {
            EXPECT_EQ(current.position, before.position);
            EXPECT_EQ(current.forward, before.forward);
            EXPECT_EQ(current.right, before.right);
        }
    }
    ASSERT_TRUE(blocked);
    const auto pose = plane.pose();
    EXPECT_NEAR(pose.position.z, static_cast<float>(WingPierWorld::pierZ) * kWorldVoxelSize, .6F);
    EXPECT_NEAR(pose.position.x, VistaPlane::parking_pose().x, .06F);
    EXPECT_TRUE(pose.grounded);
    expect_same_seat(play, plane);
}

TEST(MountainVistaPlane, MissingStreamingColumnIsNotAcceptedAsEmptySpace) {
    ColumnRuntimeConfig config;
    config.radii = {1, 2, 3};
    config.column_bytes = 32U * 1024U * 1024U;
    constexpr auto spawnColumn = columnOf(VistaPlane::parking);
    // Not needed at spawn. After crossing the first boundary it is within
    // the collision-ready radius while still ahead of the plane.
    constexpr ColumnCoord ahead{spawnColumn.x, spawnColumn.z + 2};
    bool admit = false, heldWorkerResult = false;
    config.admit_worker_result = [&](ChunkRequest request, const BuiltColumn &) {
        if (request.column != ahead || admit)
            return true;
        heldWorkerResult = true;
        return false;
    };
    WorldPlay play{WorldDefinition{std::make_shared<WingPierWorld>(false)}, nullptr, config};
    VistaPlane plane{play};
    ASSERT_TRUE(ready(play));
    const auto heldDeadline = std::chrono::steady_clock::now() + 5s;
    while (!heldWorkerResult && std::chrono::steady_clock::now() < heldDeadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(heldWorkerResult);
    ASSERT_FALSE(play.terrain().collision_ready(ahead));
    ASSERT_TRUE(plane.interact(play, play.eye(),
        normalized(plane.pose().position + Vec3{0.F, .35F, 0.F} - play.eye())));
    ASSERT_TRUE(plane.riding(play));

    for (int i = 0; i < 700 && plane.pose().blocked != VistaPlane::Blocked::streaming; ++i) {
        drive(play, plane, {.power = 1.F});
        if (i % 24 == 0)
            std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(plane.pose().blocked, VistaPlane::Blocked::streaming);
    const auto stopped = plane.pose().position;
    const auto boundary = static_cast<float>(ahead.z * kColumnWidth) * kWorldVoxelSize;
    EXPECT_LE(stopped.z, boundary - 3.F);
    EXPECT_GT(stopped.z, boundary - 4.F);
    for (int i = 0; i < 12; ++i)
        drive(play, plane, {.power = 1.F});
    EXPECT_EQ(plane.pose().position, stopped);
    expect_same_seat(play, plane);

    admit = true;
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!play.terrain().collision_ready(ahead) && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(play.terrain().collision_ready(ahead));
    drive(play, plane, {.power = 1.F});
    EXPECT_EQ(plane.pose().blocked, VistaPlane::Blocked::none);
    EXPECT_GT(plane.pose().position.z, stopped.z);
    expect_same_seat(play, plane);
}

} // namespace
