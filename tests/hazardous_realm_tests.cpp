#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/birch_demo/hazard_walkthrough.hpp"
#include "../games/birch_demo/flashlight_item.hpp"
#include "../games/birch_demo/voxel_textures.hpp"
#include "birch/script.hpp"
#include "birch/weather.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <limits>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

TEST(HazardousRealm, CinematicDetailMountFitsTheEntityRegistryWithoutThinning) {
    WorldDefinition definition{hazardous_realm(RainforestDensity::dense)};
    auto config = birch_demo::demo_streaming_config(WorldMode::peaceful);
    config.radii.prefetch = 12;
    config.radii.retain = 14;
    config.spawn_visual_radius = config.radii.prefetch;
    config.column_bytes = birch_demo::kHazardousColumnWorkerBytes;
    EXPECT_GE(definition.plant_capacity(), 36U);
    EXPECT_NO_THROW(WorldPlay(definition, nullptr, config));
}

TEST(HazardousRealm, MountsAsContentAndWalksThroughStingToCureWithoutCombat) {
    const auto content = load_player_content(std::filesystem::path{BIRCH_SOURCE_DIR} /
                                             "games/birch_demo/hazardous_content.lua");
    const auto mount = hazardous_realm();
    const WorldDefinition definition{mount};
    ASSERT_TRUE(definition.authored_provider());
    ASSERT_TRUE(definition.biome());
    EXPECT_EQ(definition.bounds().max.x, 1024);
    EXPECT_EQ(definition.bounds().max.z, 1024);
    EXPECT_EQ(definition.fixed_solar_hour(), 22.F);
    EXPECT_FALSE(definition.has_test_fixtures());
    EXPECT_TRUE(definition.npcs().empty());
    ASSERT_GE(definition.residents().size(), 2U);
    auto config = birch_demo::demo_streaming_config(WorldMode::peaceful);
    config.spawn_visual_radius = config.radii.prefetch;
    WorldPlay play{definition, nullptr, config, content};
    const auto flashlight = hazardous_flashlight_pickup(definition.spawn());
    const auto firstLight = place_flashlight(play, flashlight);
    ASSERT_TRUE(firstLight);
    EXPECT_FALSE(play.register_world_item(flashlight_definition(flashlightId)));
    EXPECT_FALSE(flashlight_use(play));
    bool checkedFlashlight = false;
    HazardRules rules;
    HazardWalkthrough run;
    float lowest=100.F;
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(45);
    while (!run.done() && std::chrono::steady_clock::now()<until) {
        play.pump();
        if (play.ready()) {
            if (!checkedFlashlight) {
                const auto aim = flashlight - play.eye();
                const auto pickup = play.hover(play.eye(), aim);
                ASSERT_TRUE(pickup && pickup->entity);
                EXPECT_EQ(pickup->name, "Flashlight");
                play.tick({}, aim);
                const auto carried = flashlight_use(play);
                ASSERT_TRUE(carried);
                EXPECT_EQ(carried->item, pickup->entity);
                EXPECT_FALSE(flashlight_on(play));
                ASSERT_TRUE(play.set_equipped_world_item(carried->item));
                play.tick({}, {}, carried);
                EXPECT_TRUE(flashlight_on(play));
                EXPECT_TRUE(play.world_spotlight(play.eye(), {0.F, 0.F, 1.F}));
                EXPECT_TRUE(std::ranges::any_of(play.last_tick_facts(), [&](const GameplayFact &fact) {
                    const auto *used = std::get_if<ItemUsed>(&fact);
                    return used && used->item == carried->item && used->definition == "flashlight";
                }));
                play.tick({}, {}, carried);
                EXPECT_FALSE(flashlight_on(play));
                EXPECT_TRUE(flashlight_use(play));
                checkedFlashlight = true;
            }
            ASSERT_NO_THROW(run.step(play,rules));
            lowest=std::min(lowest,play.health());
        } else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(run.done()) << "Walkthrough did not finish by the CI deadline";
    EXPECT_EQ(play.health(),lowest);
    EXPECT_LT(lowest,100.F);
    EXPECT_GT(lowest,0.F);
    EXPECT_TRUE(play.player_effects().empty());
    EXPECT_GT(play.time(),kWorldTicksPerSecond);
    EXPECT_EQ(play.definition().fixed_solar_hour(),22.F);
}

TEST(HazardousRealm, DensityTiersKeepTheSameSpawnAndTerrainProfile) {
    const WorldDefinition light{hazardous_realm(RainforestDensity::light)};
    const WorldDefinition dense{hazardous_realm(RainforestDensity::dense)};
    EXPECT_EQ(light.spawn(),dense.spawn());
    for (const auto c:hazardous_trail())
        EXPECT_EQ(light.ground_height(c.x,c.z),dense.ground_height(c.x,c.z));

    std::size_t lowerRoots=0,higherRoots=0;
    for (const ColumnCoord col : {ColumnCoord{7,8}, ColumnCoord{8,9}}) {
        auto low = build_column(light,col);
        auto high = build_column(dense,col);
        lowerRoots+=low.plants.size();
        higherRoots+=high.plants.size();
        EXPECT_LE(high.plants.size(),kMaxAuthoredPlantsPerColumn);
    }
    EXPECT_GT(higherRoots,lowerRoots);
}

TEST(HazardousRealm, AtmosphereGainsAreAuthoredAndDoNotLeakToOtherWorlds) {
    const WorldDefinition hazard{hazardous_realm()};
    const auto lighting = hazard.atmosphere_lighting();
    EXPECT_FLOAT_EQ(lighting.ambientGain, .42F);
    EXPECT_FLOAT_EQ(lighting.keyGain, .62F);
    EXPECT_FLOAT_EQ(lighting.skyGain, .59F);
    const auto neutral = DemoWorldDefinition{WorldMode::peaceful}.atmosphere_lighting();
    EXPECT_FLOAT_EQ(neutral.ambientGain, 1.F);
    EXPECT_FLOAT_EQ(neutral.keyGain, 1.F);
    EXPECT_FLOAT_EQ(neutral.skyGain, 1.F);
    const auto regular = sample_atmosphere(12.F, .75F);
    const auto graded = sample_atmosphere(12.F, .75F, lighting);
    const auto invalid = sample_atmosphere(12.F, .75F, {.ambientGain = std::numeric_limits<float>::infinity()});
    EXPECT_EQ(graded.sun, regular.sun);
    EXPECT_EQ(invalid.ambient, regular.ambient);
    for (std::size_t c = 0; c < 3; ++c) {
        EXPECT_FLOAT_EQ(graded.ambient[c], regular.ambient[c] * lighting.ambientGain);
        EXPECT_FLOAT_EQ(graded.key[c], regular.key[c] * lighting.keyGain);
        EXPECT_FLOAT_EQ(graded.horizon[c], regular.horizon[c] * lighting.skyGain);
        EXPECT_FLOAT_EQ(graded.zenith[c], regular.zenith[c] * lighting.skyGain);
    }
    EXPECT_EQ(graded.ambient[3], regular.ambient[3]);
    EXPECT_EQ(graded.key[3], regular.key[3]);
    EXPECT_EQ(graded.horizon[3], regular.horizon[3]);
    EXPECT_EQ(graded.zenith[3], regular.zenith[3]);
}

TEST(HazardousRealm, TextureLayersAreBoundOnlyToTheThreeAuthoredSurfaces) {
    const WorldDefinition definition{hazardous_realm()};
    const auto &materials = definition.materials();
    constexpr std::array bindings{
        std::pair{std::string_view{"hazardous:dry_trail"}, VoxelTexture::dirt},
        std::pair{std::string_view{"hazardous:buttress_bark"}, VoxelTexture::bark},
        std::pair{std::string_view{"birch:stone"}, VoxelTexture::stone},
    };
    std::size_t textured = 0;
    for (std::size_t i = 0; i < materials.size(); ++i) {
        const auto &material = materials[static_cast<MaterialId>(i)];
        SCOPED_TRACE(material.name);
        const auto binding = std::ranges::find(bindings, material.name, &decltype(bindings)::value_type::first);
        if (binding == bindings.end()) {
            EXPECT_EQ(material.textureLayer, 0);
            continue;
        }
        ++textured;
        EXPECT_EQ(material.textureLayer, binding->second);
        EXPECT_TRUE(material.visible && material.solid);
        EXPECT_FALSE(material.translucent());
    }
    EXPECT_EQ(textured, bindings.size());
    // Demo art must not change the stock palette in other worlds.
    const auto defaults = MaterialRegistry::defaults();
    const auto stockStone = defaults.find("birch:stone");
    ASSERT_TRUE(stockStone);
    EXPECT_EQ(defaults[*stockStone].textureLayer, 0);
}

TEST(HazardousRealm, MaterialTextureApiValidatesLayersAndKeepsAnExplicitFlatFallback) {
    MaterialRegistry materials;
    const Color color{.34F, .41F, .28F, 1.F};
    const auto opaque = materials.add({"test:opaque", color});
    const auto water = materials.add({"test:water", {.6F, .7F, .8F, .65F}, false, true, true});
    const auto hidden = materials.add({"test:invisible", color, true, false});
    constexpr auto tooFar = static_cast<VoxelTextureLayer>(kMaxVoxelTextureLayer + 1U);
    const auto count = materials.size();
    EXPECT_THROW(materials.add({"test:invalid", color, true, true, false, tooFar}), std::invalid_argument);
    EXPECT_EQ(materials.size(), count);
    EXPECT_THROW(materials.set_texture(std::numeric_limits<MaterialId>::max(), VoxelTexture::dirt),
                 std::out_of_range);
    for (const auto rejected : {MaterialId{0}, water, hidden}) {
        EXPECT_THROW(materials.set_texture(rejected, VoxelTexture::dirt), std::invalid_argument);
        EXPECT_EQ(materials[rejected].textureLayer, 0);
    }
    ASSERT_NO_THROW(materials.set_texture(opaque, kMaxVoxelTextureLayer));
    EXPECT_THROW(materials.set_texture(opaque, tooFar), std::invalid_argument);
    EXPECT_EQ(materials[opaque].textureLayer, kMaxVoxelTextureLayer);
    ASSERT_NO_THROW(materials.set_texture(opaque, 0));
    EXPECT_EQ(materials[opaque].textureLayer, 0);
    EXPECT_EQ(materials[opaque].color, color);
    EXPECT_TRUE(materials[opaque].solid);
    const Vec3 direction{0.F, 1.F, 0.F};
    EXPECT_EQ(encode_voxel_face(direction, materials[opaque].textureLayer, .75F), direction);
}

// A control mount samples the exact same immutable world through the same
// provider but with content texture bindings removed.
class FlatPaletteControl final : public WorldSceneProvider {
  public:
    explicit FlatPaletteControl(std::shared_ptr<const WorldSceneProvider> source)
        : source_(std::move(source)), materials_(source_->materials()) {
        for (std::size_t i = 0; i < materials_.size(); ++i)
            materials_.set_texture(static_cast<MaterialId>(i), 0);
    }
    WorldBounds bounds() const noexcept override { return source_->bounds(); }
    SceneBiome biome() const noexcept override { return source_->biome(); }
    Vec3 spawn() const noexcept override { return source_->spawn(); }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    MaterialId deep_material() const noexcept override { return source_->deep_material(); }
    MaterialId material(CellCoord cell) const override { return source_->material(cell); }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        return source_->navigation_surface(x, z);
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        return source_->sample_column(x, z, cells);
    }
  private:
    std::shared_ptr<const WorldSceneProvider> source_;
    MaterialRegistry materials_;
};

TEST(HazardousRealm, TextureMetadataDoesNotChangeTerrainCollisionOrFlatFallbackMesh) {
    const auto source = hazardous_realm();
    const WorldDefinition textured{source};
    const WorldDefinition flat{std::make_shared<FlatPaletteControl>(source)};
    std::array<bool, 4> seen{};
    for (const auto key : {ColumnCoord{7, 8}, ColumnCoord{0, 0}, ColumnCoord{8, 9}}) {
        SCOPED_TRACE(::testing::Message() << key.x << ',' << key.z);
        const auto a = build_column(textured, key);
        const auto b = build_column(flat, key);
        ASSERT_EQ(a.sections.size(), b.sections.size());
        EXPECT_EQ(a.plants, b.plants);
        for (std::size_t i = 0; i < a.sections.size(); ++i) {
            const auto &ts = a.sections[i];
            const auto &fs = b.sections[i];
            EXPECT_EQ(ts.section, fs.section);
            EXPECT_EQ(ts.origin, fs.origin);
            EXPECT_TRUE(ts.collisionVertices == fs.collisionVertices);
            EXPECT_TRUE(ts.collisionIndices == fs.collisionIndices);
            EXPECT_TRUE(ts.indices == fs.indices);
            EXPECT_TRUE(std::ranges::equal(ts.vertices, fs.vertices, [](const Vertex &v, const Vertex &w) {
                return v.position == w.position && v.normal == w.normal && v.color == w.color &&
                       v.material == w.material && v.ambientShade == w.ambientShade;
            }));
            for (const auto &vertex : ts.vertices)
                seen.at(textured.materials()[vertex.material].textureLayer) = true;
        }
    }
    EXPECT_TRUE(std::ranges::all_of(seen, [](bool bound) { return bound; }));
}

// Using a visual adapter takes the real CPU packing/upload route. It catches
// a configuration that passes headless BuiltColumn tests but fails in-game.
struct CountingVisuals final : ColumnVisuals {
    std::size_t packedVertices{}, publishedColumns{};
    std::array<std::size_t, 4> layers{};
    std::size_t unexpectedLayers{};
    void begin_terrain_column(ColumnCoord, std::size_t) override {}
    void upload_terrain_section(ColumnCoord, std::span<const DrawVertex> vertices,
                                Vec3, float) override {
        packedVertices += vertices.size();
        for (const auto &vertex : vertices) {
            const float encoded = length(vertex.normal);
            const auto layer = encoded >= 3.F ? static_cast<std::size_t>(std::floor(encoded)) - 2U : 0U;
            if (layer < layers.size())
                ++layers[layer];
            else
                ++unexpectedLayers;
        }
    }
    void publish_terrain_column(ColumnCoord) override { ++publishedColumns; }
    void remove_terrain_column(ColumnCoord) noexcept override {}
};

TEST(HazardousRealm, VisualAdapterPacksAndPublishesTheInitialDenseColumns) {
    const auto content = load_player_content(std::filesystem::path{BIRCH_SOURCE_DIR} /
                                             "games/birch_demo/hazardous_content.lua");
    const WorldDefinition definition{hazardous_realm()};
    auto config = birch_demo::demo_streaming_config(WorldMode::peaceful);
    config.spawn_visual_radius = config.radii.prefetch;
    config.column_bytes = kHazardousColumnWorkerBytes;
    // Test fixture only: use the application's lowest GPU allowance instead
    // of the engine's 128 MiB headless default for this upload-path test.
    config.gpu_bytes = 512U * 1024U * 1024U;
    CountingVisuals visuals;
    WorldPlay play{definition, &visuals, config, content};
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!play.ready() && std::chrono::steady_clock::now() < until) {
        ASSERT_NO_THROW(play.pump());
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    EXPECT_GE(visuals.publishedColumns, 9U);
    EXPECT_GT(visuals.packedVertices, 1000U);
    EXPECT_GT(visuals.layers[0], 0U); // Flat fallback is still sent by the worker.
    EXPECT_GT(visuals.layers[VoxelTexture::dirt], 0U);
    EXPECT_GT(visuals.layers[VoxelTexture::bark], 0U);
    // Deep stone is generally hidden at the landing; the edge-column test
    // above checks visible stone faces without widening initial streaming.
    EXPECT_EQ(visuals.unexpectedLayers, 0U);
}

} // namespace
