#include "../games/birch_demo/gullrock_light.hpp"
#include "../games/birch_demo/gullrock_weather.hpp"
#include "../games/birch_demo/rainwatch_bend.hpp"
#include "../games/birch_demo/rainwatch_visual.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
using namespace std::chrono_literals;

TEST(Wind, CalmByDefaultAndRejectsInvalidHorizontalGusts) {
    ASSERT_TRUE(rainwatchWeather.valid());
    EXPECT_EQ(sample_weather(rainwatchWeather, 13841).wind_at({4, 7, 11}), Vec3{});
    auto recipe = gullrockWeather;
    ASSERT_TRUE(recipe.valid());
    for (const auto v : {Vec3{}, Vec3{0, 1, -3}, Vec3{0, 0, 95},
                         Vec3{std::numeric_limits<float>::quiet_NaN(), 0, 0}}) {
        recipe.wind = v;
        EXPECT_FALSE(recipe.valid());
    }
    recipe.wind = {-5, 0, 2};
    recipe.gustSpeed = -1;
    EXPECT_FALSE(recipe.valid());
    recipe.gustSpeed = 0;
    ASSERT_TRUE(recipe.valid());
    EXPECT_EQ(sample_weather(recipe, 531).wind_at({35, 0, 2}), recipe.wind);
}

TEST(Wind, SnowBandBlendsOnlyWhenTheWorldOptsIn) {
    auto recipe = rainwatchWeather;
    EXPECT_EQ(sample_weather(recipe, 0).snow_fraction({0,120,0}),0.F);
    recipe.snow = SnowBand{75,95};
    ASSERT_TRUE(recipe.valid());
    const auto storm = sample_weather(recipe, 80*kWorldTicksPerSecond);
    EXPECT_EQ(storm.snow_fraction({0,40,0}),0.F);
    EXPECT_FLOAT_EQ(storm.snow_fraction({0,85,0}),.5F);
    EXPECT_EQ(storm.snow_fraction({0,120,0}),1.F);
    recipe.snow = SnowBand{95,75};
    EXPECT_FALSE(recipe.valid());
    recipe.snow = SnowBand{95,95};
    EXPECT_FALSE(recipe.valid());
}

TEST(Wind, CrossesTheIslandAndKeepsMovingAcrossWeatherCycles) {
    constexpr auto second = kWorldTicksPerSecond;
    constexpr auto seam = gullrockWeather.periodSeconds * second;
    const auto p = gullrock::spawnPoint;
    const auto breeze = sample_weather(gullrockWeather, 0);
    const auto storm = sample_weather(gullrockWeather, 60 * second);
    EXPECT_FLOAT_EQ(breeze.rain_at(p), 0.F);
    EXPECT_FLOAT_EQ(storm.rain_at(p), 1.F);
    EXPECT_GT(length(storm.wind_at(p)), length(breeze.wind_at(p)));
    const auto downwind = p + Vec3{0, 0, -10.5F};
    float weakest = 100, strongest = 0;
    for (auto tick = 50 * second; tick < 72 * second; tick += second / 4) {
        const auto now = sample_weather(gullrockWeather, tick).wind_at(p);
        const auto next = sample_weather(gullrockWeather, tick + second).wind_at(downwind);
        EXPECT_LT(length(now - next), .0001F);
        EXPECT_EQ(now.x, 0);
        EXPECT_EQ(now.y, 0);
        EXPECT_LT(now.z, 0);
        strongest = std::max(strongest, -now.z);
        weakest = std::min(weakest, -now.z);
    }
    EXPECT_GT(strongest - weakest, 4.F);
    EXPECT_GT(strongest, 16.F);
    EXPECT_LE(strongest, 18.F);
    const auto before = sample_weather(gullrockWeather, seam - 1).wind_at(p);
    const auto after = sample_weather(gullrockWeather, seam).wind_at(p);
    EXPECT_LT(length(after - before), .05F);
    EXPECT_NE(after, breeze.wind_at(p));
}

TEST(Wind, CoastalAudioHasItsOwnBankAndReservesTheCavernWheelSlot) {
    const auto shared = hazardous_audio_loops();
    ASSERT_EQ(shared.size(), 3U);
    EXPECT_TRUE(std::ranges::all_of(shared, [](const auto &loop) { return loop.id < 4; }));
    auto loops = demo_audio_loops();
    ASSERT_EQ(loops.size(), 8U);
    std::size_t bytes = 0;
    for (const auto &loop : loops) {
        bytes += loop.pcm.size() * sizeof(float);
        EXPECT_TRUE(std::ranges::any_of(loop.pcm, [](float v) { return std::abs(v) > .01F; }));
    }
    const std::filesystem::path emptyAssets;
    const AudioMixer baseline(emptyAssets);
    AudioMixer mix(emptyAssets, std::move(loops));
    // The real mixer rejects duplicate IDs, out-of-range amplitudes and oversized clips.
    EXPECT_EQ(mix.decoded_bytes(), baseline.decoded_bytes() + bytes);
    SoundSnapshot sound{.session = 1};
    for (const auto id : {kGullrockWindLoop, kGullrockSurfLoop, kGullrockGullsLoop,
                          kRainwatchShowerLoop, kGullrockThunderLoop})
        sound.sources[sound.count++] = {id, {}, SoundCue::none, 1.F, id};
    mix.publish(sound, {});
    std::array<float, 2 * 8192> pcm{};
    for (int block = 0; block < 65; ++block)
        mix.render(pcm);
    EXPECT_EQ(mix.diagnostics().mixedVoices, 5U);
    EXPECT_TRUE(std::ranges::any_of(pcm, [](float v) { return std::abs(v) > .005F; }));
    EXPECT_EQ(mix.diagnostics().clipping, 0U);
    mix.publish({}, {});
    mix.render(pcm);
    mix.render(pcm);
    mix.render(pcm);
    EXPECT_EQ(mix.diagnostics().mixedVoices, 0U);
    EXPECT_TRUE(std::ranges::all_of(pcm, [](float v) { return v == 0.F; }));
}

TEST(Wind, RainLeansDownwindButTheKeeperPorchRemainsSheltered) {
    const WorldDefinition world{gullrock_light()};
    PhysicsWorld physics;
    ColumnRuntimeConfig config;
    config.column_bytes = 24U * 1024U * 1024U;
    config.resident_bytes = 256U * 1024U * 1024U;
    ColumnRuntime terrain(world, world.bounds(), physics, nullptr, config);
    const auto under = gullrock::porchPoint + Vec3{0, 1.55F, 0};
    const auto storm = sample_weather(gullrockWeather, 60 * kWorldTicksPerSecond);
    constexpr auto coast = rainwatch::Setting::coast;
    SoundSnapshot indoors{.listener = under};
    rainwatch::ambience(indoors, storm, terrain, coast);
    EXPECT_EQ(indoors.count, 0U);
    const CellCoord cell{static_cast<int>(under.x / kWorldVoxelSize), 0,
                         static_cast<int>(under.z / kWorldVoxelSize)};
    terrain.update_observer(cell);
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!terrain.ready_around(cell) && std::chrono::steady_clock::now() < deadline) {
        terrain.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(terrain.ready_around(cell));
    const auto roof = rainwatch::stop(terrain, under);
    ASSERT_TRUE(roof);
    ASSERT_GT(roof->height, under.y);
    const auto wind = storm.wind_at(under);
    EXPECT_LT(rainwatch::wind_exposure(terrain, under, wind), .25F);
    const auto lee = under + Vec3{0, 0, -6};
    EXPECT_LT(rainwatch::wind_exposure(terrain, lee, wind),
              rainwatch::wind_exposure(terrain, lee, -wind));
    const auto above = under + Vec3{0, 12, 0};
    EXPECT_FLOAT_EQ(rainwatch::wind_exposure(terrain, above, wind), 1.F);
    SoundSnapshot outdoors{.listener = above};
    rainwatch::ambience(indoors, storm, terrain, coast);
    rainwatch::ambience(outdoors, storm, terrain, coast);
    const auto gain = [](const SoundSnapshot &snapshot, SoundLoopId id) {
        for (const auto &source : std::span{snapshot.sources}.first(snapshot.count))
            if (source.loop == id)
                return source.strength;
        return 0.F;
    };
    for (const auto id :
         {kRainwatchShowerLoop, kGullrockWindLoop, kGullrockSurfLoop, kGullrockGullsLoop}) {
        EXPECT_GT(gain(indoors, id), 0.F);
        EXPECT_GT(gain(outdoors, id), gain(indoors, id));
    }
    EXPECT_EQ(gain(outdoors, kHazardousInsectsLoop), 0.F);
    EXPECT_EQ(gain(outdoors, kGullrockThunderLoop), 0.F);
    for (float flash : gullrock::lightningSeconds) {
        EXPECT_EQ(rainwatch::thunder_gain(flash), 0.F);
        EXPECT_GT(rainwatch::thunder_gain(flash + 1.F), .65F);
        EXPECT_LT(rainwatch::thunder_gain(flash + 5.F), .1F);
    }
    SoundSnapshot roll{.listener = above};
    rainwatch::ambience(roll, sample_weather(gullrockWeather, 62 * kWorldTicksPerSecond), terrain,
                        coast);
    EXPECT_GT(gain(roll, kGullrockThunderLoop), .65F);
    SoundSnapshot calm{.listener = above};
    rainwatch::ambience(calm, sample_weather(gullrockWeather, 0), terrain, coast);
    EXPECT_GT(gain(outdoors, kGullrockSurfLoop), gain(calm, kGullrockSurfLoop));

    std::vector<DrawVertex> rain;
    rainwatch::append(rain, terrain, sample_weather(gullrockWeather, 0), under, {1, 0, 0}, coast);
    EXPECT_TRUE(rain.empty());
    rainwatch::append(rain, terrain, storm, under, {1, 0, 0}, coast);
    ASSERT_EQ(rain.size() % 6, 0U);
    unsigned streaks = 0;
    for (std::size_t i = 0; i < rain.size(); i += 6) {
        const auto bottom = (rain[i].position + rain[i + 1].position) * .5F;
        const auto top = (rain[i + 2].position + rain[i + 5].position) * .5F;
        if (top.y - bottom.y < .2F || top.y - bottom.y > .5F)
            continue; // Ignore surface rings and distant rain.
        ++streaks;
        EXPECT_LT(bottom.z, top.z);
        for (const auto point : {bottom, top}) {
            const auto surface = rainwatch::stop(terrain, point);
            ASSERT_TRUE(surface);
            EXPECT_GE(point.y, surface->height);
        }
    }
    EXPECT_GT(streaks, 350U);
}
} // namespace
