#include "../app/graphics_lab.hpp"
#include "../games/birch_demo/gullrock_sky.hpp"
#include "../games/birch_demo/gullrock_visual.hpp"
#include "../games/birch_demo/gullrock_weather.hpp"
#include "../games/birch_demo/world_packs.hpp"
#include "birch/world_play.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

TEST(Gullrock, SpeedChangesPreserveTheCurrentSampleAndPauseWithPlay) {
    constexpr auto second = kWorldTicksPerSecond;
    gullrock::WeatherClock clock;
    ASSERT_TRUE(gullrockWeather.valid());
    EXPECT_FLOAT_EQ(clock.speed(), 1.5F);
    EXPECT_EQ(clock.at(12 * second), 18 * second);
    clock.toggle(12 * second);
    EXPECT_FLOAT_EQ(clock.speed(), 6.F);
    EXPECT_EQ(clock.at(12 * second), 18 * second);
    const auto peak = sample_weather(gullrockWeather, clock.at(19 * second));
    EXPECT_FLOAT_EQ(peak.seconds, 60.F);
    EXPECT_FLOAT_EQ(peak.rain_at(gullrock::spawnPoint), 1.F);
    clock.toggle(19 * second);
    EXPECT_EQ(clock.at(19 * second), 60 * second);
    EXPECT_EQ(clock.at(21 * second), 63 * second);
    const auto clear = sample_weather(gullrockWeather, clock.at(59 * second));
    EXPECT_FLOAT_EQ(clear.seconds, 0.F);
    EXPECT_FLOAT_EQ(clear.rain_at(gullrock::spawnPoint), 0.F);
    EXPECT_GT(clear.cloudTravel, peak.cloudTravel);
    EXPECT_FLOAT_EQ(gullrock::WeatherClock{}.speed(), 1.5F);
}

TEST(Gullrock, SpeedChangesKeepFractionalTicks) {
    gullrock::WeatherClock clock;
    clock.toggle(1);
    EXPECT_EQ(clock.at(1), 1U);
    clock.toggle(2);
    EXPECT_EQ(clock.at(2), 7U);
    EXPECT_EQ(clock.at(3), 9U);
}

TEST(Gullrock, OneSquallPerSolarDayWithThunderheadsAtDusk) {
    constexpr auto second = kWorldTicksPerSecond;
    WorldClock sun;
    gullrock::WeatherClock clock;
    ASSERT_FALSE(gullrock_light()->fixed_solar_hour());
    EXPECT_EQ(sun.calendar(clock.solar_tick(0)).hour, 8U);
    EXPECT_EQ(sun.calendar(clock.solar_tick(40 * second)).hour, 20U);
    EXPECT_EQ(sun.calendar(clock.solar_tick(80 * second)).day, 2U);
    EXPECT_EQ(sun.calendar(clock.solar_tick(80 * second)).hour, 8U);
    EXPECT_EQ(clock.at(80 * second), gullrockWeather.periodSeconds * second);
    clock.toggle(0);
    EXPECT_EQ(sun.calendar(clock.solar_tick(10 * second)).hour, 20U);
    EXPECT_EQ(sun.calendar(clock.solar_tick(20 * second)).day, 2U);
    EXPECT_EQ(sun.calendar(clock.solar_tick(20 * second)).hour, 8U);
    ASSERT_FALSE(gullrock::lighting(0.F));
    const auto lamps = gullrock::lighting(1.F);
    ASSERT_TRUE(lamps);
    EXPECT_GT(lamps->lights[0].radius, 0);
    std::vector<DrawVertex> bolts;
    const auto sample = [&](std::uint64_t tick) {
        auto sky = sample_atmosphere(20.F, 1.F);
        gullrock::storm_sky(sky, bolts, sample_weather(gullrockWeather, tick), gullrock::spawnPoint,
                            1.F);
        return sky;
    };
    const auto dark = sample(60 * second);
    EXPECT_TRUE(bolts.empty());
    const auto flash = sample(61 * second + second / 4);
    EXPECT_GT(flash.ambient[2], dark.ambient[2]);
    EXPECT_FALSE(bolts.empty());
    bolts.clear();
    EXPECT_EQ(sample(64 * second).ambient, dark.ambient);
    EXPECT_TRUE(bolts.empty());
}

TEST(Gullrock, GraphicsLabOpensWithF12AndLeavesWeatherKeysAlone) {
    app::GraphicsLab lab{"World", {}, {}, true};
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = SDL_SCANCODE_F12;
    if (!lab.visible())
        ASSERT_TRUE(lab.event(key));
    ASSERT_TRUE(lab.visible());
    key.key.scancode = SDL_SCANCODE_F5;
    EXPECT_FALSE(lab.event(key));
    key.key.scancode = SDL_SCANCODE_HOME;
    ASSERT_TRUE(lab.event(key));
    EXPECT_EQ(lab.resolve(), GraphicsProfile{});
    key.key.scancode = SDL_SCANCODE_PAGEDOWN;
    ASSERT_TRUE(lab.event(key));
    EXPECT_NE(lab.resolve(), GraphicsProfile{});
    key.key.scancode = SDL_SCANCODE_BACKSLASH;
    ASSERT_TRUE(lab.event(key));
    EXPECT_EQ(lab.resolve(), GraphicsProfile{});
    key.type = SDL_EVENT_KEY_UP;
    ASSERT_TRUE(lab.event(key));
    EXPECT_NE(lab.resolve(), GraphicsProfile{});
}

TEST(Gullrock, GrassAndSeaRespondToWindWhileGullsKeepTheirOwnTime) {
    const auto eye = gullrock::spawnPoint + Vec3{0, 1.6F, 0};
    const auto frame = [&](unsigned second, double playSeconds) {
        std::pair<std::vector<DrawVertex>, std::vector<DrawVertex>> mesh;
        const auto weather = sample_weather(gullrockWeather, second * kWorldTicksPerSecond);
        gullrock::append(mesh.first, mesh.second, weather, eye, {-1, 0, 0}, playSeconds);
        return mesh;
    };
    const auto fair = frame(0, 0), rain = frame(60, 0), later = frame(0, 1);
    const auto moved = [](const auto &a, const auto &b, float low, float high) {
        std::size_t count{};
        for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
            const auto v = a[i].position;
            if (v.y > low && v.y < high && lengthSquared(v - b[i].position) > .0001F)
                ++count;
        }
        return count;
    };
    ASSERT_EQ(fair.first.size(), rain.first.size());
    EXPECT_GT(moved(fair.first, rain.first, 14, 23), 100U);
    EXPECT_GT(moved(fair.second, rain.second, 10, 10.5F), 10U);
    EXPECT_EQ(moved(fair.first, rain.first, 27, 40), 0U);
    EXPECT_GT(moved(fair.first, later.first, 27, 40), 20U);
    EXPECT_GT(moved(fair.second, later.second, 40, 50), 0U);
}

TEST(Gullrock, GrassUsesSolidBlocksWithSixAxisAlignedFaces) {
    std::vector<DrawVertex> scene, translucent;
    gullrock::append(scene, translucent, sample_weather(gullrockWeather, 60 * kWorldTicksPerSecond),
                     gullrock::spawnPoint + Vec3{0, 1.6F, 0}, {-1, 0, 0}, 1.);
    // Grass is the only opaque decoration below the flock on this path.
    std::array<unsigned, 6> faces{};
    for (const auto &v : scene) {
        if (v.position.y > 23 || v.position.y < 14)
            continue;
        const auto n = v.normal;
        ASSERT_TRUE(finite(v.position));
        ASSERT_EQ(lengthSquared(n), 1.F);
        ASSERT_EQ(std::abs(n.x) + std::abs(n.y) + std::abs(n.z), 1.F);
        ++faces[n.x == 1 ? 0 : n.x == -1 ? 1 : n.y == 1 ? 2 : n.y == -1 ? 3 : n.z == 1 ? 4 : 5];
    }
    for (unsigned count : faces)
        EXPECT_GT(count, 60U);
}

TEST(Gullrock, WalkFromLookoutToTowerAndBackToKeeperPorch) {
    using namespace std::chrono_literals;
    const auto recipe =
        std::ranges::find(demoPackRecipes, DemoSelection::gullrock, &DemoPackRecipe::scene);
    ASSERT_NE(recipe, demoPackRecipes.end());
    EXPECT_EQ(demo_pack_coverage(*recipe), PackedCoverage::complete);
    ColumnRuntimeConfig config;
    config.column_bytes = 24U * 1024U * 1024U;
    config.resident_bytes = 256U * 1024U * 1024U;
    WorldPlay play(authored_mount(*recipe).definition, nullptr, config);
    ASSERT_EQ(play.definition().weather_profile(), gullrockWeather);
    const auto deadline = std::chrono::steady_clock::now() + 12s;
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(play.ready());
    const auto &path = gullrock::approach;
    for (const auto point : {path[1], path[2], path[3], path[2], path[1], gullrock::porchPoint}) {
        SCOPED_TRACE(testing::Message() << "target " << point.x << ", " << point.z);
        bool arrived = false;
        for (unsigned steps = 0; steps < 10 * kWorldTicksPerSecond; ++steps) {
            const auto pos = play.position();
            const Vec3 toward{point.x - pos.x, 0, point.z - pos.z};
            if (lengthSquared(toward) < .36F) {
                arrived = true;
                break;
            }
            play.tick({normalized(toward)});
            if (steps % 4 == 0)
                play.pump();
            if (steps % 40 == 0 && lengthSquared(play.position() - pos) < .0001F)
                std::this_thread::sleep_for(1ms);
        }
        ASSERT_TRUE(arrived) << "feet " << play.position().x << ", " << play.position().y << ", "
                             << play.position().z;
        EXPECT_NEAR(play.position().y, point.y, .8F);
    }
}
} // namespace
