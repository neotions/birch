#include "birch/packed_world.hpp"
#include "birch/terrain_delta.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <future>

namespace birch {
namespace {

class PackFixture final : public WorldSceneProvider {
  public:
    explicit PackFixture(bool failAuthored = false, std::size_t plantLimit = 1)
        : failAuthored_(failAuthored), plantLimit_(plantLimit) {}
    std::optional<std::size_t> total_plant_capacity() const noexcept override { return plantLimit_; }
    [[nodiscard]] WorldBounds bounds() const noexcept override { return {{-64, 0, 0}, {64, 32, 64}}; }
    [[nodiscard]] SceneBiome biome() const noexcept override { return {"test:pack", "Pack fixture"}; }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return {-1, 2, 1}; }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return 1; }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return 1; }
    [[nodiscard]] MaterialId material(CellCoord c) const override {
        if (failAuthored_ && c.x < 0) throw std::logic_error("baked terrain accessed its procedural source");
        if (!bounds().contains(c)) return 0;
        if (c.y < 3) return c.x < 0 ? 1 : 2;
        if (c.y == 6) return 3;
        return 0;
    }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                   std::span<MaterialId> cells) const override {
        for (int y = 0; y <= 6; ++y) cells[static_cast<std::size_t>(y)] = material({x, y, z});
        if (x == -1 && z == 1) return {7, ScenePlant{{x, 3, z}, "Rooted fern"}};
        return {7, {}};
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t) const override {
        if (failAuthored_ && x < 0) throw std::logic_error("baked navigation accessed its procedural source");
        return {4, {.2F, .3F, .4F, 1.F}};
    }
    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x, std::int64_t) const override {
        if (failAuthored_ && x < 0) throw std::logic_error("baked exterior accessed its procedural source");
        return {7, {.3F, .4F, .5F, .7F}};
    }
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t) const override {
        if (failAuthored_ && x < 0) throw std::logic_error("baked height accessed its procedural source");
        return 3;
    }
  private:
    MaterialRegistry materials_ = MaterialRegistry::defaults();
    bool failAuthored_;
    std::size_t plantLimit_;
};

struct ScratchPack {
    const std::filesystem::path path = std::filesystem::current_path() /
        ("packed-world-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bwp");
    ~ScratchPack() {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};

WorldDefinition fixture(bool forbidBakedReads = false) {
    return WorldDefinition(std::make_shared<PackFixture>(forbidBakedReads));
}

TEST(PackedWorld, RejectsAnUnderestimatedScenePlantCapacityBeforePublishing) {
    ScratchPack scratch;
    const WorldDefinition scene{std::make_shared<PackFixture>(false, 0)};
    EXPECT_THROW(write_world_pack(scratch.path, scene), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(scratch.path));
}

TEST(PackedWorld, CompleteArchivePreservesTerrainViewsPlantsAndTransactionalEdits) {
    ScratchPack scratch;
    const auto source = fixture();
    write_world_pack(scratch.path, source, {}, PackedCoverage::complete, 27);
    const auto info = inspect_world_pack(scratch.path);
    EXPECT_EQ(info.coverage, PackedCoverage::complete);
    EXPECT_EQ(info.revision, 27U);
    EXPECT_EQ(info.columns, 2U);
    EXPECT_LT(info.fileBytes, 100000U);
    const auto packed = mount_world_pack(scratch.path, fixture(true), PackedCoverage::complete, 27);
    const CellCoord floor{-1, 2, 1}, pocket{-1, 4, 1}, roof{-1, 6, 1};
    EXPECT_EQ(packed.material(floor), 1);
    EXPECT_EQ(packed.material(pocket), 0);
    EXPECT_EQ(packed.material(roof), 3);
    EXPECT_EQ(packed.ground_height(-1, 1), 3);
    EXPECT_EQ(packed.navigation_surface(-1, 1).height, 4);
    EXPECT_EQ(packed.navigation_surface(-1, 1).color, (Color{.2F, .3F, .4F, 1.F}));
    EXPECT_EQ(packed.exterior_surface(-1, 1).height, 7);
    EXPECT_EQ(packed.exterior_surface(-1, 1).color, (Color{.3F, .4F, .5F, .7F}));
    const auto compiled = build_column(packed, {-1, 0});
    const auto original = build_column(source, {-1, 0});
    ASSERT_EQ(compiled.plants.size(), 1U);
    EXPECT_EQ(compiled.plants, original.plants);
    EXPECT_EQ(compiled.material_at(pocket), 0);
    ASSERT_EQ(compiled.sections.size(), original.sections.size());
    for (std::size_t i = 0; i < compiled.sections.size(); ++i) {
        EXPECT_EQ(compiled.sections[i].vertices.size(), original.sections[i].vertices.size());
        EXPECT_EQ(compiled.sections[i].collisionVertices.size(), original.sections[i].collisionVertices.size());
        EXPECT_EQ(compiled.sections[i].indices, original.sections[i].indices);
    }
    const std::array edits{VoxelEdit{floor, 0, 1}};
    const auto stage = stage_terrain_edits({}, packed.bounds(), packed.materials(), edits,
        [&](CellCoord c) { return CellRead{CellStatus::resident, packed.material(c)}; });
    ASSERT_TRUE(stage);
    EXPECT_EQ(build_column(packed, {-1, 0}, 8U << 20, stage.snapshot).material_at(floor), 0);
    EXPECT_EQ(packed.material(floor), 1);
}

TEST(PackedWorld, SparseUsesProceduralSpaceButNeverRepairsCorruptIndexedColumns) {
    ScratchPack scratch;
    const auto source = fixture();
    const std::array keys{ColumnCoord{-1, 0}};
    write_world_pack(scratch.path, source, keys, PackedCoverage::sparse, 10);
    EXPECT_THROW((void)mount_world_pack(scratch.path, source, PackedCoverage::complete, 10), std::runtime_error);
    EXPECT_THROW((void)mount_world_pack(scratch.path, source, PackedCoverage::sparse, 11), std::runtime_error);
    {
        const auto packed = mount_world_pack(scratch.path, fixture(true), PackedCoverage::sparse, 10);
        EXPECT_EQ(packed.material({-1, 2, 0}), 1);
        EXPECT_EQ(packed.material({0, 2, 0}), 2);
        // This job draws an unbaked main column beside a baked halo. The
        // authoring provider is deliberately unavailable in that baked halo.
        EXPECT_EQ(build_column(packed, {0, 0}).material_at({0, 2, 0}), 2);
    }
    {
        std::fstream bytes(scratch.path, std::ios::binary | std::ios::in | std::ios::out);
        ASSERT_TRUE(bytes);
        bytes.seekg(-1, std::ios::end);
        char last = 0;
        bytes.get(last);
        bytes.seekp(-1, std::ios::end);
        bytes.put(static_cast<char>(last ^ 1));
    }
    const auto corrupted = mount_world_pack(scratch.path, source, PackedCoverage::sparse, 10);
    EXPECT_EQ(corrupted.material({0, 2, 0}), 2);
    EXPECT_THROW((void)corrupted.material({-1, 2, 0}), std::runtime_error);
    EXPECT_THROW((void)build_column(corrupted, {0, 0}), std::runtime_error);
}

TEST(PackedWorld, RecipeIsExplicitAndReaderRejectsTruncatedIndex) {
    ScratchPack scratch;
    const auto source = fixture();
    write_world_pack(scratch.path, source, {}, PackedCoverage::recipe);
    EXPECT_EQ(inspect_world_pack(scratch.path).columns, 0U);
    EXPECT_EQ(mount_world_pack(scratch.path, source, PackedCoverage::recipe).material({-1, 2, 0}), 1);
    EXPECT_THROW(write_world_pack(scratch.path, source, {}, PackedCoverage::sparse), std::runtime_error);
    write_world_pack(scratch.path, source);
    std::filesystem::resize_file(scratch.path, 100);
    EXPECT_THROW((void)inspect_world_pack(scratch.path), std::runtime_error);
}

TEST(PackedWorld, ConcurrentReadersShareAnImmutableMount) {
    ScratchPack scratch;
    write_world_pack(scratch.path, fixture());
    const auto packed = mount_world_pack(scratch.path, fixture(true));
    std::array<std::future<bool>, 8> clients;
    for (std::size_t client = 0; client < clients.size(); ++client)
        clients[client] = std::async(std::launch::async, [&, client] {
            for (int n = 0; n < 1024; ++n) {
                const auto x = client % 2 == 0 ? -1 : 0;
                const auto expected = x < 0 ? 1 : 2;
                if (packed.material({x, 2, n % kColumnWidth}) != expected ||
                    packed.exterior_surface(x, n % kColumnWidth).height != 7) return false;
            }
            return true;
        });
    for (auto &client : clients) EXPECT_TRUE(client.get());
}
} // namespace
} // namespace birch

