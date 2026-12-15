#include "../games/birch_demo/rainwatch_bend.hpp"
#include "../games/birch_demo/rainwatch_visual.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/world_play.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

constexpr Vec3 deck{252, 31.6F, 165}, shelter{264, 31.6F, 165}, jetty{192, 13.6F, 165},
    openWater{169, 11.6F, 165};

CellCoord horizontal_cell(Vec3 at) {
    return {static_cast<std::int64_t>(std::floor(at.x / kWorldVoxelSize)), 0,
            static_cast<std::int64_t>(std::floor(at.z / kWorldVoxelSize))};
}

ColumnRuntimeConfig streaming() {
    ColumnRuntimeConfig config;
    config.column_bytes = 24U * 1024U * 1024U;
    config.resident_bytes = 256U * 1024U * 1024U;
    return config;
}

bool wait_for(const auto &pump, const auto &condition) {
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (std::chrono::steady_clock::now() < deadline) {
        pump();
        if (condition())
            return true;
        std::this_thread::sleep_for(1ms);
    }
    return false;
}

WeatherSample weather(unsigned second) {
    return sample_weather(rainwatchWeather, second * kWorldTicksPerSecond);
}

TEST(Rainwatch, PackedColumnsPreserveAuthoredRainProfileAndViews) {
    const auto recipe =
        std::ranges::find(demoPackRecipes, DemoSelection::rainwatch, &DemoPackRecipe::scene);
    ASSERT_NE(recipe, demoPackRecipes.end());
    EXPECT_EQ(demo_pack_coverage(*recipe), PackedCoverage::complete);
    const auto world = authored_mount(*recipe).definition;
    ASSERT_TRUE(world.biome());
    EXPECT_EQ(world.biome()->id, "rainwatch-bend");
    EXPECT_EQ(world.bounds().max, (CellCoord{1024, 192, 1024}));
    EXPECT_EQ(world.fixed_solar_hour(), 16.75F);
    EXPECT_EQ(world.weather_profile(), rainwatchWeather);
    EXPECT_FALSE(authored_mount(demoPackRecipes.front()).definition.weather_profile());
    const auto roofCell = horizontal_cell(shelter);
    EXPECT_GT(world.exterior_surface(roofCell.x, roofCell.z).height,
              world.navigation_surface(roofCell.x, roofCell.z).height + 6);

    struct ScratchPack {
        const std::filesystem::path path =
            std::filesystem::current_path() /
            ("rainwatch-test-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
             ".birchpack");
        ~ScratchPack() {
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    };
    const ScratchPack scratch;
    const std::array probes{deck, shelter, jetty, openWater, rainwatchTrail[3], rainwatchTrail[9]};
    std::vector<ColumnCoord> columns;
    for (const auto probe : probes) {
        const auto column = columnOf(horizontal_cell(probe));
        if (std::ranges::find(columns, column) == columns.end())
            columns.push_back(column);
    }
    // Bake the actual provider's route columns without repeating the full 256-column release bake.
    const auto revision = demo_pack_revision(*recipe);
    write_world_pack(scratch.path, world, columns, PackedCoverage::sparse, revision);
    EXPECT_EQ(inspect_world_pack(scratch.path).columns, columns.size());
    EXPECT_THROW((void)mount_world_pack(scratch.path, world, PackedCoverage::sparse, revision + 1),
                 std::runtime_error);
    const auto packed = mount_world_pack(scratch.path, world, PackedCoverage::sparse, revision);
    EXPECT_EQ(packed.weather_profile(), world.weather_profile());
    EXPECT_EQ(packed.fixed_solar_hour(), world.fixed_solar_hour());
    EXPECT_EQ(packed.spawn(), world.spawn());
    for (const auto probe : probes) {
        auto cell = horizontal_cell(probe);
        SCOPED_TRACE(testing::Message() << cell.x << "," << cell.z);
        EXPECT_EQ(packed.ground_height(cell.x, cell.z), world.ground_height(cell.x, cell.z));
        EXPECT_EQ(packed.exterior_surface(cell.x, cell.z).height,
                  world.exterior_surface(cell.x, cell.z).height);
        EXPECT_EQ(packed.navigation_surface(cell.x, cell.z).height,
                  world.navigation_surface(cell.x, cell.z).height);
        for (; cell.y < world.bounds().max.y; ++cell.y)
            EXPECT_EQ(packed.material(cell), world.material(cell));
    }
}

TEST(Rainwatch, MovingFrontAndCloudTravelUseActiveTicks) {
    ASSERT_TRUE(rainwatchWeather.valid());
    auto invalid = rainwatchWeather;
    invalid.direction = {2, 0, 0};
    EXPECT_FALSE(invalid.valid());
    const auto fair = sample_atmosphere(16.75F, 1.F);
    const auto dry = weather(0);
    EXPECT_EQ(dry.shade(fair).key, fair.key);
    EXPECT_EQ(dry.rain_at(deck), 0.F);
    EXPECT_EQ(dry.rain_at(jetty), 0.F);
    EXPECT_GT(weather(90).rain_at(jetty), .95F);
    EXPECT_EQ(weather(90).rain_at(deck), 0.F);
    EXPECT_GT(weather(120).rain_at(deck), .95F);
    EXPECT_GT(weather(120).rain_at(shelter), .95F);
    EXPECT_LT(weather(120).shade(fair).key[0], fair.key[0]);
    EXPECT_EQ(weather(140).rain_at(jetty), 0.F);
    EXPECT_GT(weather(140).rain_at(deck), .95F);
    const auto seam = rainwatchWeather.periodSeconds * kWorldTicksPerSecond;
    const auto before = sample_weather(rainwatchWeather, seam - 1);
    const auto after = sample_weather(rainwatchWeather, seam);
    EXPECT_EQ(before.shade(fair).horizon, after.shade(fair).horizon);
    EXPECT_EQ(before.rain_at(jetty), after.rain_at(jetty));
    EXPECT_EQ(after.seconds, 0.F);
    EXPECT_NEAR(after.cloudTravel - before.cloudTravel,
                rainwatchWeather.cloudSpeed / static_cast<double>(kWorldTicksPerSecond), 1.e-7);
}

TEST(Rainwatch, CloudVolumeRejectsInvalidDirectionsAndRanges) {
    auto profile = rainwatchWeather;
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    for (const auto wind : {Vec3{0, 1, 0}, Vec3{2, 0, 0}, Vec3{nan, 0, 0}}) {
        profile.cloudDirection = wind;
        EXPECT_FALSE(profile.valid());
    }
    profile.cloudDirection.reset();
    for (const float range : {-1.F, kWeatherTile - 1.F, kMaxCloudDistance + 1.F, nan}) {
        profile.cloudDistance = range;
        EXPECT_FALSE(profile.valid());
    }
    for (const float range : {0.F, static_cast<float>(kWeatherTile), kMaxCloudDistance}) {
        profile.cloudDistance = range;
        EXPECT_TRUE(profile.valid());
    }
}

std::vector<DrawVertex> deck_clouds(CloudLayer &layer, float terrainDistance,
                                    const WeatherSample *sample = nullptr) {
    std::vector<DrawVertex> vertices;
    layer.append(vertices, deck, {-std::cos(.11F), -std::sin(.11F), 0}, terrainDistance, 78.F,
                 16.F / 10.F, sample);
    return vertices;
}

TEST(Rainwatch, CloudVolumeIsIndependentOfTerrainAndLeavesLegacySkiesUnchanged) {
    CloudLayer layer;
    const auto legacy = deck_clouds(layer, 450.F);
    const auto fair = weather(0);
    const auto shortView = deck_clouds(layer, 450.F, &fair);
    const auto same = [](const DrawVertex &a, const DrawVertex &b) {
        return a.position == b.position && a.normal == b.normal && a.color == b.color;
    };
    EXPECT_TRUE(std::ranges::equal(shortView, deck_clouds(layer, 8192.F, &fair), same));
    auto inherited = fair;
    inherited.profile.cloudDistance = 0.F;
    inherited.profile.cloudDirection.reset();
    EXPECT_TRUE(std::ranges::equal(legacy, deck_clouds(layer, 450.F, &inherited), same));
    inherited.cloudTravel = 50.;
    auto explicitFront = inherited;
    explicitFront.profile.cloudDirection = inherited.profile.direction;
    EXPECT_TRUE(std::ranges::equal(deck_clouds(layer, 450.F, &inherited),
                                   deck_clouds(layer, 450.F, &explicitFront), same));
    // Allow the full half-width of a cloud beyond the old 1,800 m placement limit.
    const auto distant = [](const DrawVertex &v) { return deck.x - v.position.x > 1800.F + 320.F; };
    EXPECT_TRUE(std::ranges::any_of(shortView, distant));
    EXPECT_FALSE(std::ranges::any_of(legacy, distant));
    EXPECT_TRUE(std::ranges::any_of(deck_clouds(layer, 8192.F), distant));
    EXPECT_TRUE(std::ranges::equal(legacy, deck_clouds(layer, 450.F), same));
}

TEST(Rainwatch, CloudsCrossTheDeckViewAndKeepMovingAcrossTileAndCycleBoundaries) {
    CloudLayer layer;
    const auto &profile = rainwatchWeather;
    const auto velocity = profile.cloudDirection.value_or(profile.direction) * profile.cloudSpeed;
    ASSERT_GT(std::abs(velocity.z) * 5.F, 30.F);
    const auto check = [&](std::uint64_t tick, std::uint64_t elapsed) {
        SCOPED_TRACE(tick);
        const auto start = sample_weather(profile, tick);
        const auto end = sample_weather(profile, tick + elapsed);
        const auto before = deck_clouds(layer, 450.F, &start);
        const auto after = deck_clouds(layer, 450.F, &end);
        // Follow a visible underside in the west-facing deck view. Drift can reorder the faces.
        const auto corner = std::ranges::find_if(before, [](const DrawVertex &v) {
            const auto d = v.position - deck;
            return v.normal.y < 0 && v.color.a > .1F && std::abs(d.z) < -.65F * d.x &&
                   d.y < -.5F * d.x;
        });
        ASSERT_NE(corner, before.end());
        const auto offset = velocity * (static_cast<float>(elapsed) / kWorldTicksPerSecond);
        EXPECT_TRUE(std::ranges::any_of(after, [&](const DrawVertex &v) {
            return v.normal == corner->normal &&
                   length(v.position - corner->position - offset) < .001F;
        }));
    };
    check(0, 5 * kWorldTicksPerSecond);
    const auto tileTick =
        static_cast<std::uint64_t>(kWeatherTile * kWorldTicksPerSecond / std::abs(velocity.z));
    check(tileTick - 1, 3);
    check(profile.periodSeconds * kWorldTicksPerSecond - 1, 2);
}

TEST(Rainwatch, HighGlassBlocksRainWhileDecorativeFoliageDoesNot) {
    class RoofFixture final : public WorldSceneProvider {
      public:
        WorldBounds bounds() const noexcept override {
            return {{0, 0, 0}, {128, 192, 128}};
        }
        SceneBiome biome() const noexcept override {
            return {"test:rain-roofs", "Rain roof fixture"};
        }
        const MaterialRegistry &materials() const noexcept override {
            return palette;
        }
        Vec3 spawn() const noexcept override {
            return {12, 2, 10};
        }
        MaterialId deep_material() const noexcept override {
            return stone;
        }
        std::size_t plant_capacity() const noexcept override {
            return 0;
        }
        DistantSurface navigation_surface(std::int64_t x, std::int64_t) const override {
            return x < 20 ? DistantSurface{6, palette[water].color}
                          : DistantSurface{3, palette[stone].color};
        }
        std::optional<WeatherProfile> weather_profile() const noexcept override {
            return rainwatchWeather;
        }
        MaterialId material(CellCoord cell) const override {
            if (!bounds().contains(cell))
                return 0;
            if (cell.y < 3)
                return stone;
            if (cell.y < 6 && cell.x < 20)
                return water;
            if (cell.y == 140 && cell.x == 35 && cell.z == 30)
                return glass;
            if (cell.y == 155 && cell.z == 30 && (cell.x == 35 || cell.x == 36))
                return foliage;
            return 0;
        }
        SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                        std::span<MaterialId> cells) const override {
            if (!bounds().contains({x, 0, z}))
                return {};
            const int top = z == 30 && (x == 35 || x == 36) ? 156 : x < 20 ? 6 : 3;
            for (int y = 0; y < top; ++y)
                cells[static_cast<std::size_t>(y)] = material({x, y, z});
            return {top, {}};
        }

      private:
        MaterialRegistry palette;
        const MaterialId stone = palette.add({"test:stone", {.3F, .4F, .5F, 1}});
        const MaterialId glass =
            palette.add({"test:glass", {.7F, .8F, .9F, .3F}, true, true, false});
        const MaterialId water =
            palette.add({"test:water", {.1F, .4F, .5F, .7F}, false, true, true});
        const MaterialId foliage =
            palette.add({"test:foliage", {.1F, .4F, .1F, .8F}, false, true, false});
    };
    const WorldDefinition world{std::make_shared<RoofFixture>()};
    PhysicsWorld physics;
    ColumnRuntime terrain(world, world.bounds(), physics, nullptr, streaming());
    const CellCoord glass{35, 0, 30};
    terrain.update_observer(glass);
    ASSERT_TRUE(wait_for([&] { terrain.pump(); }, [&] { return terrain.ready_around(glass); }));
    const auto glassStop = terrain.rain_surface(35, 30);
    ASSERT_TRUE(glassStop);
    EXPECT_NEAR(glassStop->height, 47.F, .001F);
    EXPECT_FALSE(glassStop->water);
    const auto foliageStop = terrain.rain_surface(36, 30);
    ASSERT_TRUE(foliageStop);
    EXPECT_FLOAT_EQ(foliageStop->height, 1.F);
    const auto pool = terrain.rain_surface(12, 30);
    ASSERT_TRUE(pool);
    EXPECT_FLOAT_EQ(pool->height, 2.F);
    EXPECT_TRUE(pool->water);
    EXPECT_FALSE(terrain.rain_surface(-1, 30));
}

TEST(Rainwatch, ResidentRainStopsKeepShelterDryAndTrackCommittedEdits) {
    const WorldDefinition world{rainwatch_bend()};
    PhysicsWorld physics;
    ColumnRuntime terrain(world, world.bounds(), physics, nullptr, streaming());
    const auto roofCell = horizontal_cell(shelter);
    const auto deckCell = horizontal_cell(deck);
    const auto waterCell = horizontal_cell(openWater);
    EXPECT_FALSE(rainwatch::stop(terrain, shelter));
    terrain.update_observer(roofCell);
    const auto ready = [&](CellCoord cell) {
        return wait_for([&] { terrain.pump(); }, [&] { return terrain.ready_around(cell); });
    };
    ASSERT_TRUE(ready(roofCell));
    const auto roof = rainwatch::stop(terrain, shelter);
    ASSERT_TRUE(roof);
    EXPECT_GT(roof->height, shelter.y);
    ASSERT_TRUE(terrain.rain_surface(deckCell.x, deckCell.z));
    EXPECT_NEAR(terrain.rain_surface(deckCell.x, deckCell.z)->height, 30.F, .01F);

    SoundSnapshot covered, outside;
    covered.listener = shelter;
    outside.listener = deck;
    rainwatch::ambience(covered, weather(120), terrain);
    rainwatch::ambience(outside, weather(120), terrain);
    const auto shower = [](const SoundSnapshot &sound) {
        const auto sources = std::span{sound.sources}.first(sound.count);
        const auto found = std::ranges::find(sources, kRainwatchShowerLoop, &SoundSource::loop);
        return found == sources.end() ? nullptr : &*found;
    };
    const auto under = shower(covered);
    const auto open = shower(outside);
    ASSERT_NE(under, nullptr);
    ASSERT_NE(open, nullptr);
    EXPECT_LT(under->strength, open->strength);

    std::vector<DrawVertex> rain;
    rainwatch::append(rain, terrain, weather(0), shelter, {-1, 0, 0});
    EXPECT_TRUE(rain.empty());
    rainwatch::append(rain, terrain, weather(120), shelter, {-1, 0, 0});
    EXPECT_TRUE(std::ranges::any_of(rain, [](const DrawVertex &v) {
        return v.position.x > 251 && v.position.x < 259 && v.position.y < 34 &&
               v.position.z > 162.5F && v.position.z < 167.5F;
    }));
    EXPECT_FALSE(std::ranges::any_of(rain, [](const DrawVertex &v) {
        return v.position.x > 261 && v.position.x < 267 && v.position.y < 32 &&
               v.position.z > 163.5F && v.position.z < 166.5F;
    }));

    const int top = static_cast<int>(std::round(roof->height / kWorldVoxelSize));
    const CellCoord tile{roofCell.x, top - 1, roofCell.z}, beam{roofCell.x, top - 2, roofCell.z};
    const std::array edits{VoxelEdit{tile, 0, world.material(tile)},
                           VoxelEdit{beam, 0, world.material(beam)}};
    const auto revision = terrain.terrain_revision();
    ASSERT_EQ(terrain.begin_receipted_terrain_edit(edits), TerrainEditStatus::preparing);
    const auto ticket = terrain.terrain_edit_ticket();
    ASSERT_TRUE(wait_for(
        [&] { terrain.pump(); },
        [&] { return terrain.terrain_edit_status(ticket) != TerrainEditStatus::preparing; }));
    ASSERT_EQ(terrain.terrain_edit_status(ticket), TerrainEditStatus::ready);
    ASSERT_TRUE(rainwatch::stop(terrain, shelter));
    EXPECT_EQ(rainwatch::stop(terrain, shelter)->height, roof->height);
    EXPECT_EQ(terrain.commit_terrain_edit(ticket, {}), TerrainEditStatus::committed);
    EXPECT_EQ(terrain.terrain_revision(), revision + 1);
    ASSERT_TRUE(rainwatch::stop(terrain, shelter));
    EXPECT_NEAR(rainwatch::stop(terrain, shelter)->height, 30.F, .01F);

    terrain.update_observer(waterCell);
    ASSERT_TRUE(ready(waterCell));
    ASSERT_TRUE(rainwatch::stop(terrain, openWater));
    EXPECT_TRUE(rainwatch::stop(terrain, openWater)->water);
    EXPECT_NEAR(rainwatch::stop(terrain, openWater)->height, 10.F, .01F);
    EXPECT_FALSE(rainwatch::stop(terrain, shelter));
    terrain.update_observer(roofCell);
    ASSERT_TRUE(ready(roofCell));
    ASSERT_TRUE(rainwatch::stop(terrain, shelter));
    EXPECT_NEAR(rainwatch::stop(terrain, shelter)->height, 30.F, .01F);
}

TEST(Rainwatch, WalksTheLookoutTrailThroughBothShoreApproaches) {
    WorldPlay play(WorldDefinition{rainwatch_bend()}, nullptr, streaming());
    ASSERT_TRUE(wait_for([&] { play.pump(); }, [&] { return play.ready(); }));
    for (const auto waypoint : std::span{rainwatchTrail}.subspan(1)) {
        SCOPED_TRACE(testing::Message() << "walk to " << waypoint.x << "," << waypoint.z);
        bool reached = false;
        for (unsigned ticks = 0; ticks < 18 * kWorldTicksPerSecond; ++ticks) {
            const Vec3 here = play.position();
            const Vec3 aim{waypoint.x - here.x, 0.F, waypoint.z - here.z};
            if (lengthSquared(aim) < .65F * .65F) {
                reached = true;
                break;
            }
            play.tick({normalized(aim)});
            if (ticks % 4 == 0)
                play.pump();
            // Give asynchronous collision work time if the owner stopped at a seam.
            if (ticks % 40 == 0 && lengthSquared(play.position() - here) < .0001F)
                std::this_thread::sleep_for(1ms);
        }
        ASSERT_TRUE(reached) << "last feet = " << play.position().x << "," << play.position().y
                             << "," << play.position().z;
        EXPECT_NEAR(play.position().y, waypoint.y, .8F);
    }
}

TEST(Rainwatch, DISABLED_WeatherPresentationCpuBenchmark) {
    const WorldDefinition world{rainwatch_bend()};
    PhysicsWorld physics;
    ColumnRuntime terrain(world, world.bounds(), physics, nullptr, streaming());
    const auto source = horizontal_cell(deck);
    terrain.update_observer(source);
    ASSERT_TRUE(wait_for([&] { terrain.pump(); }, [&] { return terrain.ready_around(source); }));

    constexpr std::size_t frames = 96;
    const auto measure = [&](float distance, bool wet, unsigned run) {
        CloudLayer layer;
        std::vector<DrawVertex> clouds, rain;
        const auto frame = [&](unsigned index) {
            clouds.clear();
            rain.clear();
            const float swing = .14F * std::sin(float(index) * .09F);
            const Vec3 aim = normalized(Vec3{-1, 0, swing});
            if (!wet) {
                layer.append(clouds, deck, aim, distance, 78.F, 16.F / 9.F);
                return std::size_t{0};
            }
            const auto sample =
                sample_weather(rainwatchWeather, 120 * kWorldTicksPerSecond + index);
            layer.append(clouds, deck, aim, distance, 78.F, 16.F / 9.F, &sample);
            rainwatch::append(rain, terrain, sample, deck, aim);
            SoundSnapshot sound;
            sound.listener = deck;
            rainwatch::ambience(sound, sample, terrain);
            return sound.count;
        };
        for (unsigned i = 0; i < 12; ++i)
            frame(i);
        std::array<double, frames> ms{};
        std::size_t peakVertices = 0, activeSounds = 0;
        for (unsigned i = 0; i < frames; ++i) {
            const auto start = std::chrono::steady_clock::now();
            activeSounds = std::max(activeSounds, frame(i));
            ms[i] =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            peakVertices = std::max(peakVertices, clouds.size() + rain.size());
        }
        std::ranges::sort(ms);
        std::cout << "Rainwatch presentation CPU only distance=" << distance << " wet=" << wet
                  << " run=" << run << " p95_ms=" << ms[90] << " p99_ms=" << ms[94]
                  << " worst_ms=" << ms.back() << " peak_vertices=" << peakVertices
                  << " peak_sounds=" << activeSounds << " vertex_storage_bytes="
                  << sizeof(DrawVertex) * (clouds.capacity() + rain.capacity())
                  << " resident_column_bytes=" << terrain.stats().resident_bytes << '\n';
    };
    for (float distance : {450.F, 8192.F})
        for (unsigned run = 0; run < 3; ++run) {
            measure(distance, run % 2 == 1, run + 1);
            measure(distance, run % 2 == 0, run + 1);
        }
}

} // namespace
