#include "birch/terrain_delta.hpp"
#include <gtest/gtest.h>

using namespace birch;

namespace {
constexpr WorldBounds fixture{{-128, 0, -128}, {192, 32, 192}};
constexpr MaterialId air = 0, rock = 1, marker = 2;

class TerrainDelta : public ::testing::Test {
  protected:
    MaterialRegistry materials;
    TerrainDeltaSnapshot empty;
    TerrainBaseRead base = [](CellCoord c) -> CellRead {
        if (!fixture.contains(c)) return {CellStatus::outsideWorld, {}};
        return {CellStatus::resident, c.y < 8 ? rock : air};
    };

    void SetUp() override {
        ASSERT_EQ(materials.add({"fixture:rock", {}}), rock);
        ASSERT_EQ(materials.add({"fixture:marker", {}}), marker);
    }

    TerrainDeltaStage stage(const TerrainDeltaSnapshot &start,
                            std::initializer_list<VoxelEdit> edits,
                            TerrainDeltaLimits limits = {}) const {
        return stage_terrain_edits(start, fixture, materials,
                                  {edits.begin(), edits.size()}, base, limits);
    }
};
} // namespace

TEST_F(TerrainDelta, SeamEditPreservesUnmentionedProceduralStoneAndPinnedWorkerView) {
    const CellCoord left{63, 8, 12}, right{64, 7, 12}, sentinel{66, 7, 12};
    // Right need not have a resident render product: its provider can still
    // supply actual stone. A missing chunk must never be initialized to air.
    const auto candidate = stage(empty, {{left, marker, air}, {right, air, rock}});
    ASSERT_TRUE(candidate);
    ASSERT_EQ(candidate.changes.size(), 2U);
    EXPECT_EQ(candidate.changes[0].expected, air);
    EXPECT_EQ(candidate.changes[1].expected, rock);
    EXPECT_EQ(candidate.snapshot.override_at(left), marker);
    EXPECT_EQ(candidate.snapshot.override_at(right), air);
    EXPECT_FALSE(candidate.snapshot.override_at(sentinel));
    EXPECT_EQ(candidate.snapshot.override_at(sentinel).value_or(base(sentinel).material), rock);
    EXPECT_EQ(candidate.affected_columns, (std::vector<ColumnCoord>{{0,0}, {1,0}}));
    for (const auto column : candidate.affected_columns) {
        EXPECT_EQ(candidate.snapshot.halo_overrides(column).size(), 2U);
        EXPECT_FALSE(empty.same_build_inputs(column, candidate.snapshot));
        EXPECT_TRUE(empty.halo_overrides(column).empty());
    }
    EXPECT_TRUE(empty.same_build_inputs({2, 0}, candidate.snapshot));
    EXPECT_EQ(empty.size(), 0U);
}

TEST_F(TerrainDelta, RevertingToBaseDropsOverrideWithoutChangingOlderSnapshot) {
    const CellCoord p{20, 4, 20};
    const auto erased = stage(empty, {{p, air, rock}});
    ASSERT_TRUE(erased);
    const auto noop = stage(erased.snapshot, {{p, air, air}});
    ASSERT_TRUE(noop);
    EXPECT_TRUE(noop.changes.empty());
    EXPECT_TRUE(noop.affected_columns.empty());
    const auto restored = stage(erased.snapshot, {{p, rock, air}});
    ASSERT_TRUE(restored);
    EXPECT_FALSE(restored.snapshot.override_at(p));
    EXPECT_EQ(restored.snapshot.size(), 0U);
    EXPECT_EQ(erased.snapshot.override_at(p), air);
    EXPECT_TRUE(restored.snapshot.same_build_inputs({0,0}, empty));
}

TEST_F(TerrainDelta, UnknownIsNotAirEvenForAnUnguardedEdit) {
    const auto known_base = base;
    base = [known_base](CellCoord c) -> CellRead {
        if (c.x == 64) return {CellStatus::unloaded, {}};
        return known_base(c);
    };
    for (auto expected : {std::optional<MaterialId>{air}, std::optional<MaterialId>{}}) {
        const auto failure = stage(empty, {{{63,9,12}, marker, air}, {{64,9,12}, marker, expected}});
        EXPECT_EQ(failure.error, TerrainDeltaError::unavailable);
        EXPECT_EQ(failure.snapshot.size(), 0U);
        EXPECT_TRUE(failure.changes.empty());
        EXPECT_TRUE(failure.affected_columns.empty());
    }
}

TEST_F(TerrainDelta, RejectsInvalidBatchesWithoutPartialWrites) {
    const CellCoord p{3, 8, 9}, q{6, 8, 9};
    EXPECT_EQ(stage(empty, {{p, rock, air}, {p, air, rock}}).error,
              TerrainDeltaError::duplicateCell);
    EXPECT_EQ(stage(empty, {{{fixture.max.x,0,0}, rock, {}}}).error,
              TerrainDeltaError::outsideWorld);
    EXPECT_EQ(stage(empty, {{p, 42, {}}}).error, TerrainDeltaError::unknownMaterial);
    const auto failure = stage(empty, {{p, rock, air}, {q, rock, marker}});
    EXPECT_EQ(failure.error, TerrainDeltaError::guardFailed);
    EXPECT_TRUE(failure.changes.empty());
    EXPECT_FALSE(failure.snapshot.override_at(p));
}

TEST_F(TerrainDelta, SignedCornerEditInvalidatesExactlyFourBuilders) {
    const CellCoord corner{-1, 8, -1};
    const auto candidate = stage(empty, {{corner, marker, air}});
    ASSERT_TRUE(candidate);
    EXPECT_EQ(candidate.affected_columns, (std::vector<ColumnCoord>{{-1,-1},{-1,0},{0,-1},{0,0}}));
    for (const auto col : candidate.affected_columns) {
        const auto halo = candidate.snapshot.halo_overrides(col);
        ASSERT_EQ(halo.size(), 1U);
        EXPECT_EQ(halo[0], (TerrainOverride{corner, marker}));
        EXPECT_FALSE(candidate.snapshot.same_build_inputs(col, empty));
    }
    EXPECT_TRUE(candidate.snapshot.halo_overrides({1,0}).empty());
}

TEST_F(TerrainDelta, NeighborInteriorChangeDoesNotCancelUnaffectedWork) {
    const auto seam = stage(empty, {{{64,8,15}, marker, air}});
    ASSERT_TRUE(seam);
    const auto interior = stage(seam.snapshot, {{{66,8,15}, marker, air}});
    ASSERT_TRUE(interior);
    EXPECT_FALSE(empty.same_build_inputs({0,0}, seam.snapshot));
    EXPECT_TRUE(seam.snapshot.same_build_inputs({0,0}, interior.snapshot));
    EXPECT_FALSE(seam.snapshot.same_build_inputs({1,0}, interior.snapshot));
    EXPECT_EQ(interior.snapshot.halo_overrides({0,0}), seam.snapshot.halo_overrides({0,0}));
}

TEST_F(TerrainDelta, CapsRawCommandsDirtyFootprintAndNetRetainedCells) {
    const CellCoord left{63, 8, 12}, right{64, 8, 12};
    TerrainDeltaLimits limits{1, 2, 1};
    EXPECT_EQ(stage(empty, {{left, marker, {}}, {right, marker, {}}}, limits).error,
              TerrainDeltaError::tooManyCells);
    limits = {2, 1, 1};
    EXPECT_EQ(stage(empty, {{left, marker, {}}}, limits).error, TerrainDeltaError::tooManyColumns);
    limits = {2, 2, 1};
    const auto one = stage(empty, {{right, marker, {}}}, limits);
    ASSERT_TRUE(one);
    EXPECT_EQ(stage(one.snapshot, {{left, marker, {}}}, limits).error, TerrainDeltaError::capacity);
    // The lower x is staged first, but restoring the right cell frees its slot
    // in this same atomic command. Limits apply to net retained state.
    const auto swapped = stage(one.snapshot, {{left, marker, air}, {right, air, marker}}, limits);
    ASSERT_TRUE(swapped);
    EXPECT_EQ(swapped.snapshot.size(), 1U);
    EXPECT_EQ(swapped.snapshot.override_at(left), marker);
    EXPECT_FALSE(swapped.snapshot.override_at(right));
}