#include "../games/dangerous_cavern/knockwater_props.hpp"
#include "../games/dangerous_cavern/knockwater_scene.hpp"
#include "../games/dangerous_cavern/world.hpp"
#include "../games/dangerous_cavern/last_place.hpp"
#include "../games/dangerous_cavern/walk_bob.hpp"
#include "birch/path.hpp"
#include "birch/world_camera_motion.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <thread>

namespace {
namespace kw = dangerous_cavern::knockwater;
using namespace birch;

TEST(CavernCamera, WalkingModesFadeWhileAimingAndKeepQueriesAtTheOriginalEye) {
    using dangerous_cavern::WalkBob;
    WalkBob bob;
    bob.begin_frame(true, false, 1. / 60.);
    EXPECT_GT(bob.sample(1.F), 0.F);
    EXPECT_LT(bob.sample(1.F), .010F);
    bob.begin_frame(true, false, 1.);
    EXPECT_NEAR(bob.sample(1.F), .010F, 1.e-6F);
    EXPECT_NEAR(bob.sample(-1.F), -.010F, 1.e-6F);
    EXPECT_FLOAT_EQ(bob.aim_height(79.125F + bob.sample(.9F)), 79.125F);
    bob.begin_frame(true, true, 1. / 60.);
    EXPECT_FLOAT_EQ(bob.aim_height(79.125F), 79.125F); // No visual sample during E preview.
    EXPECT_GT(bob.sample(1.F), 0.F);
    EXPECT_LT(bob.sample(1.F), .010F);
    bob.begin_frame(true, true, .5);
    EXPECT_NEAR(bob.sample(1.F), 0.F, .00001F);
    bob.mode = WalkBob::Mode::subtle;
    bob.begin_frame(true, false, 1.);
    EXPECT_NEAR(bob.sample(1.F), .004F, 1.e-6F);
    bob.mode = WalkBob::Mode::off;
    bob.begin_frame(true, false, 0.);
    EXPECT_FLOAT_EQ(bob.sample(1.F), 0.F);
}

TEST(CavernCamera, ResolvedWalkingMovesTheViewWithoutChangingStairsOrAim) {
    dangerous_cavern::WalkBob bob;
    WorldCameraMotion camera;
    const MotorInput forward{{1.F, 0.F, 0.F}};
    float peak{};
    for (int tick = 0; tick < 240; ++tick) {
        camera.advance({.035F, tick == 110 ? .25F : 0.F, 0.F}, true, true, forward, 0.F, kWorldFixedStep);
        bob.begin_frame(true, false, kWorldFixedStep);
        const float base = 80.F + camera.offset();
        const float offset = bob.sample(camera.walking_stride());
        peak = std::max(peak, std::abs(offset));
        EXPECT_FLOAT_EQ(bob.aim_height(base + offset), base);
    }
    EXPECT_GT(peak, .007F);
    EXPECT_LE(peak, .010F);
    EXPECT_FLOAT_EQ(bob.sample(0.F), 0.F);
    bob.begin_frame(false, false, 0.);
    EXPECT_FLOAT_EQ(bob.sample(1.F), 0.F);
}

TEST(CavernLayout, ColdLoginsRespectEveryCrossingAndTheReturnPassage) {
    using namespace dangerous_cavern;
    LastPlace p{2, 5, {}, .832717F, -.073F, cave_entrance(), 1.75F, .25F};
    const auto resume = [&](Vec3 feet, unsigned openings, bool cleared = false, bool complete = false) {
        p.feet = feet;
        return reachable_place(p, openings, cleared, complete);
    };
    constexpr std::array<std::size_t, 4> legs{12, 27, 36, 46};
    for (unsigned i = 0; i < legs.size(); ++i) {
        const auto closed = (1U << i) - 1;
        const auto before = kw::route[legs[i]], beyond = kw::route[legs[i] + 1];
        const auto a = resume(before, closed);
        EXPECT_EQ(a.feet, before);
        EXPECT_EQ(a.checkpoint, i + 1);
        EXPECT_EQ(a.pitch, p.pitch);
        const auto b = resume(beyond, closed);
        EXPECT_LE(b.checkpoint, i + 1);
        EXPECT_EQ(b.feet, kw::checkpoints.at(b.checkpoint));
        EXPECT_NE(b.feet, beyond);
        EXPECT_EQ(resume(beyond, closed | (1U << i)).feet, beyond);
    }
    EXPECT_EQ(resume(kw::hart, 15).feet, kw::checkpoints.back());
    EXPECT_EQ(resume(kw::hart, 31, true, true).feet, kw::hart);
    EXPECT_EQ(resume(kw::hart, 0, true, true).feet, kw::hart);
    EXPECT_NE(resume(kw::hart, 0, true, false).feet, kw::hart);
    EXPECT_EQ(resume(kw::portalShortcut, 0, true, false).feet, kw::portalShortcut);
    EXPECT_NE(resume(kw::portalShortcut, 0).feet, kw::portalShortcut);
    EXPECT_EQ(resume(kw::route[8], 0).feet, kw::route[8]); // Backtracked before quitting.
    EXPECT_EQ(decode_place(encode_place(p)), p);
    EXPECT_FALSE(decode_place(encode_place(p) + " extra"));
    p.returnFeet = {};
    EXPECT_FALSE(decode_place(encode_place(p)));
}

WorldDefinition packed_cave() {
    return kw::load_pack(birch::path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK));
}

ColumnRuntimeConfig cave_config() {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    cfg.resident_bytes = 640U * 1024U * 1024U;
    return cfg;
}

bool wait_for_spawn(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

TEST(CavernReplicas, AuthoredCaveBatResumesFromTheHostTickWithoutAdvancingSimulation) {
    WorldPlay view{packed_cave(), nullptr, cave_config()};
    const auto residents = view.definition().residents();
    const auto bat = std::ranges::find(residents, "Little brown bat", &SceneResident::name);
    ASSERT_NE(bat, residents.end());
    const auto observer = Vec3{static_cast<float>(bat->home.x), static_cast<float>(bat->home.y),
                               static_cast<float>(bat->home.z)} * kWorldVoxelSize;
    view.set_scene_clock(12.F, {}, 0);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        view.pump_view(observer);
        if (view.ready()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < deadline);
    ASSERT_TRUE(view.ready());
    const auto position = [&]() -> std::optional<Vec3> {
        const auto figure = std::ranges::find_if(view.figures(), [&](const WorldFigure &fig) {
            return fig.name == bat->name && lengthSquared(fig.bounds.min - observer) < 25.F;
        });
        return figure == view.figures().end() ? std::nullopt : std::optional{figure->bounds.min};
    };
    const auto before = position();
    ASSERT_TRUE(before);
    const auto movingTick = bat->pauseTicks + bat->travelTicks / 2U;
    view.set_scene_clock(12.F, {}, movingTick);
    view.pump_view(observer);
    const auto moving = position();
    ASSERT_TRUE(moving);
    EXPECT_GT(lengthSquared(*before - *moving), .05F);
    EXPECT_EQ(view.time(), 0U);
    view.set_scene_clock(12.F);
    view.pump_view(observer);
    EXPECT_EQ(position(), before);
}

bool walk(WorldPlay &play, Vec3 goal, bool climb = false) {
    Vec3 last = play.position();
    for (int i = 0; i < 2400; ++i) {
        const auto at = play.position();
        const auto delta = Vec3{goal.x - at.x, 0.F, goal.z - at.z};
        const auto distance = length(delta);
        if (distance < .23F && std::abs(goal.y - at.y) < .38F)
            return true;
        // Do not simulate several seconds of input against an unloaded
        // column in the few milliseconds its worker takes to publish it.
        // The motor would correctly slide along that boundary, walking off
        // the ledge. Wait for the next step's footprint, never skip a tick
        // of the actual walk, and fail if the stream cannot promote it.
        for (float dx : {-.85F, .85F})
            for (float dz : {-.85F, .85F}) {
                const auto column = columnOf({static_cast<int>((at.x + dx) * 3), 0,
                                              static_cast<int>((at.z + dz) * 3)});
                if (play.terrain().collision_ready(column))
                    continue;
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
                while (!play.terrain().collision_ready(column)) {
                    if (std::chrono::steady_clock::now() >= deadline) {
                        ADD_FAILURE() << "Collision stalled at " << at.x << "," << at.z;
                        return false;
                    }
                    play.pump();
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        // A visible broken stair can be taken with the normal jump control.
        // Do not use this on gates or ordinary floors.
        const bool jump =
            climb && i > 0 && i % 45 == 0 && lengthSquared(at - last) < .05F && play.grounded();
        if (i % 45 == 0)
            last = at;
        play.tick(
            {normalized(delta) * std::clamp(distance * 4.F, .17F, 1.F), jump, distance > 4.F});
        // Let real async terrain promotion catch up to the accelerated ticks.
        if (i % 6 == 0) {
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const auto at = play.position();
    ADD_FAILURE() << "Stopped at " << at.x << "," << at.y << "," << at.z << " heading toward "
                  << goal.x << "," << goal.y << "," << goal.z << " hp " << play.health()
                  << " grounded " << play.grounded() << " pending "
                  << play.terrain().stats().pending_jobs;
    for (float y : {.08F, .49F, 1.26F, 1.82F}) {
        const auto a = at + Vec3{0, y, 0};
        const auto hit =
            play.terrain().solid_ray(a, normalized(Vec3{goal.x - at.x, 0, goal.z - at.z}), 2.F);
        std::cerr << "ray y " << a.y << " status " << static_cast<int>(hit.status) << " collision "
                  << bool(hit.hit);
        if (hit.hit)
            std::cerr << " at " << hit.hit->cell.x << "," << hit.hit->cell.y << ","
                      << hit.hit->cell.z;
        std::cerr << "\n";
    }
    return false;
}

TEST(CavernLayout, SprintSlideAndJumpInThePackedDungeonEntry) {
    WorldPlay play{
        packed_cave(), nullptr, cave_config(), {}, kw::bounds, dangerous_cavern::groundSlide};
    ASSERT_TRUE(wait_for_spawn(play));
    const float start_y = play.position().y;
    const MotorInput sprint{.direction = {1.F, 0.F, 0.F}, .sprint = true};
    for (int i = 0; i < 45; ++i)
        play.tick(sprint);
    const auto pre = play.position();
    const auto eye = play.eye().y - pre.y;
    play.tick(sprint);
    auto here = play.position();
    const float run = (here.x - pre.x) / kWorldFixedStep;
    ASSERT_GT(run, 9.F);
    auto slide = sprint;
    slide.slide_pressed = true;
    play.tick(slide);
    ASSERT_TRUE(play.sliding());
    EXPECT_GT((play.position().x - here.x) / kWorldFixedStep, run * 1.08F);
    EXPECT_LT(play.eye().y - play.position().y, eye - .55F);
    for (int i = 0; i < 7; ++i)
        play.tick(sprint);
    here = play.position();
    auto jump = sprint;
    jump.jump_pressed = true;
    play.tick(jump);
    ASSERT_FALSE(play.sliding());
    EXPECT_GT((play.position().x - here.x) / kWorldFixedStep, run * .90F);
    for (int i = 0; i < 25; ++i)
        play.tick({});
    EXPECT_GT(play.position().y, start_y + .75F);
    EXPECT_GT(play.eye().y - play.position().y, 1.50F);
}

TEST(CavernLayout, AuthoredAndPackedTiersKeepTheSameOccupancy) {
    const auto packed = packed_cave();
    const auto scene = kw::scene();
    EXPECT_EQ(scene->bounds().max, (CellCoord{1536, 576, 1152}));
    EXPECT_EQ(packed.spawn(), kw::spawn);
    float metres = 0.F;
    for (std::size_t i = 0; i < kw::route.size(); ++i) {
        const auto point = kw::route[i];
        if (i)
            metres += length(point - kw::route[i - 1]);
        const auto x = static_cast<int>(point.x * 3), z = static_cast<int>(point.z * 3),
                   y = static_cast<int>(point.y * 3);
        for (int dy = -1; dy < 8; ++dy) {
            const CellCoord p{x, y + dy, z};
            const auto id = packed.material(p);
            EXPECT_EQ(id, scene->material(p));
            EXPECT_EQ(packed.materials()[id].solid, dy < 0) << "Station " << i << " at dy=" << dy;
        }
    }
    EXPECT_NEAR(metres, 1600.F, 15.F);
    EXPECT_FLOAT_EQ(kw::spawn.y - kw::portal.y, 142.F);
    for (const auto &station : kw::stations) {
        auto p = station.feet * 3;
        const CellCoord foot{static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.z)};
        EXPECT_FALSE(packed.materials()[packed.material(foot)].solid) << station.name;
        EXPECT_TRUE(packed.materials()[packed.material({foot.x, foot.y - 1, foot.z})].solid)
            << station.name;
    }
    const auto x = static_cast<std::int64_t>(kw::huntStart.x * 3);
    const auto z = static_cast<std::int64_t>(kw::huntStart.z * 3);
    EXPECT_LT(kw::map_surface(2, x, z).height, kw::map_surface(1, x, z).height);
    EXPECT_EQ(kw::tier(kw::spawn), 0U);
    EXPECT_EQ(kw::tier(kw::route[30]), 1U);
    EXPECT_EQ(kw::tier(kw::hart), 2U);
    // The portal's animated view ends in a sealed rock face, even where
    // the rounded end of the approach tunnel would otherwise protrude.
    for (int row = 235 * 3; row < 255 * 3; ++row)
        for (int y = 21 * 3; y < 40 * 3; ++y)
            ASSERT_TRUE(packed.materials()[packed.material({481 * 3, y, row})].solid);
    for (auto name : {"Veil fern", "Dripvine", "Little brown bat", "Spring salamander", "Salt tern",
                      "Silverfin", "Rust shelf fungus", "Silt cap", "Lantern moth", "Bone limpet"}) {
        EXPECT_TRUE(std::ranges::any_of(packed.residents(), [&](const auto &r) {
            return r.name == name;
        })) << name;
    }
}

TEST(CavernLayout, CathedralSpringReachesThePool) {
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    // Geometry is only emitted for the resident waterfall column.
    play.teleport(kw::route[22]);
    ASSERT_TRUE(wait_for_spawn(play));
    const auto water = play.definition().liquid_source();
    ASSERT_TRUE(water);
    for (int i = 0; i < 3600 && play.terrain().stats().liquid_frontier; ++i)
        play.tick({});
    const auto stats = play.terrain().stats();
    EXPECT_EQ(stats.liquid_frontier, 0U);
    EXPECT_GE(stats.liquid_cells, 138U * 9U);
    EXPECT_LT(stats.liquid_cells, 2048U);
    EXPECT_TRUE(stats.liquid_reached_receiver);
    std::vector<DrawVertex> surface, a, b;
    play.terrain().append_liquid_vertices(surface);
    // Opted-in water has no sheet of white flecks. Only contact geometry
    // should move above the live receiver, independently of the wet mesh.
    play.terrain().append_liquid_flecks(a, 2.0);
    ASSERT_TRUE(a.empty());
    play.terrain().append_liquid_vertices(a, 2.0);
    play.terrain().append_liquid_vertices(b, 2.25);
    EXPECT_FALSE(surface.empty());
    ASSERT_GT(a.size(), surface.size());
    ASSERT_EQ(a.size(), b.size());
    const auto at = a[surface.size()].position;
    EXPECT_NEAR(at.y, 94.F, .15F);
    EXPECT_NEAR(at.x, 406.F, 2.F);
    EXPECT_NEAR(at.z, 179.F, 2.F);
    EXPECT_NE(at, b[surface.size()].position);
}

TEST(CavernLayout, SwimOutOfKnockwaterAtVerticalEdges) {
    struct Bank {
        const char *name;
        Vec3 start;
        float toward, past, height;
        bool ascend = true;
    };
    constexpr std::array banks{
        Bank{"Fishery planks", {418.5F, 139.F, 85.F}, 1.F, 90.5F, 140.F},
        Bank{"Fishery without jump", {418.5F, 139.F, 85.F}, 1.F, 90.5F, 140.F, false},
        Bank{"Tarn ford", {400.F, 35.F, 257.F}, -1.F, 254.F, 36.F},
        Bank{"Cathedral return stair", {402.F, 88.7F, 210.5F}, -1.F, 199.F, 94.F},
    };
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    for (const auto &bank : banks) {
        SCOPED_TRACE(bank.name);
        play.teleport(bank.start);
        ASSERT_TRUE(wait_for_spawn(play));
        const auto actor = play.spawn_mortal_entity(bank.start, {0.F, 100.F, 100.F});
        ASSERT_TRUE(actor);
        bool swam = false;
        for (int tick = 0; tick < 960; ++tick) {
            if (tick % 6 == 0) play.pump();
            const MotorInput input{.direction = {0, 0, bank.toward},
                                   .jump_pressed = bank.ascend && tick == 0,
                                   .swim_axis = bank.ascend ? 1.F : 0.F};
            ASSERT_TRUE(play.step_actor_motor(*actor, input));
            play.tick(input);
            swam |= play.water_movement() == WaterMovement::swimming;
            if ((play.position().z - bank.past) * bank.toward > 0.F && play.grounded())
                break;
        }
        EXPECT_TRUE(swam);
        const auto remote = play.actor_motion(*actor);
        ASSERT_TRUE(remote);
        for (const auto feet : {play.position(), remote->motor.feet}) {
            EXPECT_GT((feet.z - bank.past) * bank.toward, 0.F) << feet.x << ", " << feet.y << ", " << feet.z;
            EXPECT_NEAR(feet.y, bank.height, .05F);
        }
        EXPECT_TRUE(play.grounded());
        EXPECT_TRUE(remote->motor.grounded);
        EXPECT_TRUE(play.despawn_game_actor(*actor));
    }
    // The far wall still requires the timber bridge.
    play.teleport({406.F, 88.66F, 210.5F});
    ASSERT_TRUE(wait_for_spawn(play));
    for (int tick = 0; tick < 480; ++tick) {
        play.tick({.direction = {0, 0, 1}, .swim_axis = 1.F});
        ASSERT_LT(play.position().y, 89.67F);
    }
    EXPECT_GT(play.position().z, 212.F);
    EXPECT_LT(play.position().z, 213.F);
    EXPECT_EQ(play.water_movement(), WaterMovement::swimming);
}

TEST(CavernLayout, SwimUnderTheCurtainToTheTimber) {
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    play.teleport(kw::route[27] + Vec3{0,.04F,0});
    ASSERT_TRUE(wait_for_spawn(play));
    bool swam = false;
    for (int i=0; i<1450 && play.position().z>175.6F; ++i) {
        if (i%6 == 0) play.pump();
        play.tick({.direction={0,0,-1}, .jump_pressed=i%75==0 && play.grounded() && swam,
                   .swim_axis=1.F});
        swam |= play.water_movement()==WaterMovement::swimming;
    }
    EXPECT_TRUE(swam);
    EXPECT_LT(length(play.position()-kw::logJam),1.5F)
        << play.position().x << ", " << play.position().y << ", " << play.position().z;
}

TEST(CavernLayout, SunkenCathedralIsOneWayAcrossTheGorgeAndClearOfTheLiveWater) {
    const auto packed = packed_cave();
    const auto additions = kw::edits(packed, 1, true);
    const auto reset = kw::edits(packed, 1, false);
    ASSERT_EQ(additions.size(), kw::spanLength * kw::spanWidth);
    ASSERT_EQ(additions.size(), reset.size());
    for (std::size_t i = 0; i < additions.size(); ++i) {
        const auto &add = additions[i];
        EXPECT_EQ(packed.material(add.cell), 0U);
        EXPECT_EQ(add.expected, 0U);
        EXPECT_TRUE(packed.materials()[add.material].solid);
        EXPECT_EQ(packed.liquid_space(add.cell), LiquidSpace::blocked);
        EXPECT_EQ(packed.liquid_space({add.cell.x, add.cell.y+1, add.cell.z}), LiquidSpace::blocked);
        EXPECT_EQ(reset[i].cell, add.cell);
        EXPECT_EQ(reset[i].material, 0U);
        EXPECT_EQ(reset[i].expected, add.material);
    }
    EXPECT_TRUE(packed.water_motion());
    EXPECT_LT(packed.liquid_current({406, 94, 182}).z, 0.F);
    EXPECT_TRUE(packed.materials()[packed.material({3*406, 3*94-4, 3*181})].liquid);
    for (const auto p : kw::cacheSites) {
        const auto cell = CellCoord{static_cast<int>(p.x*3), static_cast<int>(p.y*3),
                                    static_cast<int>(p.z*3)};
        EXPECT_TRUE(packed.materials()[packed.material({cell.x, cell.y-1, cell.z})].solid);
        EXPECT_FALSE(packed.materials()[packed.material(cell)].solid);
    }
    const auto forepool = packed.material({3*473, 3*24-1, 3*245});
    EXPECT_TRUE(packed.materials()[forepool].liquid);
    const auto deep = kw::lighting({123, 71, 295}).value();
    const auto fishery = kw::lighting({418, 141, 102}).value();
    EXPECT_LT(deep.ambient, fishery.ambient * .3F);
    EXPECT_LT(fishery.ambient, .1F);
    EXPECT_GT(fishery.hazeDensity, 0.F);
    EXPECT_GT(fishery.lights[0].radius, 0.F);
    EXPECT_GT(fishery.lights[0].color.x, fishery.lights[0].color.z);
}

void commit_crossing(WorldPlay &play, unsigned id) {
    const auto edits = kw::edits(play.definition(), id, true);
    ASSERT_EQ(edits.size(), id == 1 ? kw::spanLength * kw::spanWidth : 110U);
    TerrainEditStatus status = TerrainEditStatus::idle;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
    do {
        play.pump();
        play.tick({});
        status = play.submit_terrain_edit(edits, [&](TerrainEditStatus s) { status = s; });
        if (status == TerrainEditStatus::unavailable)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (status == TerrainEditStatus::unavailable &&
             std::chrono::steady_clock::now() < deadline);
    while ((status == TerrainEditStatus::preparing || status == TerrainEditStatus::ready) &&
           std::chrono::steady_clock::now() < deadline) {
        play.pump();
        play.tick({});
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_EQ(status, TerrainEditStatus::committed) << "panel " << id;
}

// Exercise real streamed collision over the entire main trail, isolating
// terrain from the encounter fixtures which test each control's eligibility.
TEST(CavernLayout, PackedMotorWalksEveryTierAndTheClearedPortalPassage) {
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    ASSERT_TRUE(wait_for_spawn(play));
    for (std::size_t i = 1; i < kw::route.size() - 1; ++i) {
        SCOPED_TRACE(i);
        if (i == 13)
            ASSERT_NO_FATAL_FAILURE(commit_crossing(play, 0));
        if (i == 28) {
            for (auto p : kw::farBank)
                ASSERT_TRUE(walk(play, p));
            ASSERT_NO_FATAL_FAILURE(commit_crossing(play, 1));
            ASSERT_TRUE(walk(play, kw::farBank[1]));
            ASSERT_TRUE(walk(play, kw::farBank[0]));
            ASSERT_TRUE(walk(play, kw::route[27]));
        }
        if (i == 37) {
            ASSERT_TRUE(walk(play, kw::plate));
            ASSERT_NO_FATAL_FAILURE(commit_crossing(play, 2));
        }
        if (i == 47)
            ASSERT_NO_FATAL_FAILURE(commit_crossing(play, 3));
        ASSERT_TRUE(walk(play, kw::route[i]));
        if (i == 47)
            ASSERT_TRUE(walk(play, kw::overlook));
    }
    ASSERT_TRUE(play.terrain().solid_ray(play.eye(), {1, 0, 0}, 14.F).hit);
    play.teleport(kw::huntLanding);
    ASSERT_TRUE(wait_for_spawn(play));
    for (std::size_t i = 5; i <= 12; ++i)
        ASSERT_TRUE(walk(play, kw::circuit[i]));
    for (auto p : kw::approach) {
        ASSERT_TRUE(walk(play, p));
        if (p == kw::gate)
            ASSERT_NO_FATAL_FAILURE(commit_crossing(play, 4));
    }
}

TEST(CavernLayout, ActorRevivesAtLaterCheckpoint) {
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    play.teleport(kw::checkpoints.back());
    ASSERT_TRUE(wait_for_spawn(play));
    const auto spawn = kw::overlook;
    const auto actor = play.spawn_mortal_entity(spawn, {0.F, 100.F, 100.F});
    ASSERT_TRUE(actor);
    EXPECT_FALSE(play.respawn_actor(*actor, spawn));
    ASSERT_TRUE(play.change_entity_health(*actor, -100.F));
    play.tick({});
    ASSERT_TRUE(play.entity_dead(*actor));
    EXPECT_FALSE(play.respawn_actor(*actor, {-1.F, -1.F, -1.F}));
    EXPECT_TRUE(play.entity_dead(*actor));
    EXPECT_TRUE(play.respawn_actor(*actor, spawn));
    EXPECT_FALSE(play.entity_dead(*actor));
    EXPECT_FLOAT_EQ(play.entity_health(*actor).value_or(0.F), 100.F);
    EXPECT_EQ(play.entities().get(*actor)->position, spawn);
    EXPECT_FALSE(play.respawn_actor(*actor, spawn));
}

TEST(CavernLayout, LoadedCageClearsBothDocksAndTheShaft) {
    WorldPlay play{packed_cave(), nullptr, cave_config(), {}, kw::bounds};
    play.teleport(kw::skipTop);
    ASSERT_TRUE(wait_for_spawn(play));
    const auto carrier = play.spawn_mount(kw::cageTop);
    ASSERT_TRUE(carrier);
    for (bool down : {true, false}) {
        const auto destination = down ? kw::cageBottom : kw::cageTop;
        ASSERT_TRUE(play.try_mount(*carrier, down ? kw::cageTop : kw::cageBottom));
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (play.position() != destination && std::chrono::steady_clock::now() < deadline) {
            play.pump();
            play.tick({});
            const auto delta = destination - play.position();
            constexpr float step = 7.F * kWorldFixedStep;
            const auto next =
                length(delta) < step ? destination : play.position() + normalized(delta) * step;
            if (!play.try_step_mount(*carrier, next))
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        ASSERT_EQ(play.position(), destination);
        ASSERT_TRUE(
            play.try_dismount(*carrier, (down ? kw::skipBottom : kw::skipTop) + Vec3{0, .04F, 0}));
    }
}

} // namespace
