#include "birch/terrain_tool.hpp"
#include <gtest/gtest.h>

#include <array>
#include <map>
#include <limits>

namespace {
using namespace birch;
constexpr ItemAttributeId wear{1};
constexpr MaterialId earth{8};
constexpr CellCoord west{63,12,24}, east{64,12,24}, untouched{66,12,24};

ItemInstanceAttributes fresh() {
    static const auto schema = ItemAttributeSchema::create({
        ItemAttributeSpec::scalar(wear, "test:durability", {0, 20, 20}, 0, true),
    });
    return ItemInstanceAttributes(schema);
}

// Deterministic owner-thread receipts for state-machine cases. Native Jolt,
// world controls, SDL routing and actual geometry are separately integrated.
class Terrain final : public TerrainToolWorld {
  public:
    std::map<CellCoord, MaterialId> exact{{west, earth},{east,0},{untouched,7}};
    std::optional<VoxelEdit> pending;
    std::uint64_t id{};
    TerrainEditStatus phase{TerrainEditStatus::idle};
    int commits{}, zeros{}, cancellations{};
    bool readyNow = false;
    const void *authority() const noexcept override { return this; }
    CellRead read(CellCoord c) const noexcept override {
        const auto it = exact.find(c);
        return it == exact.end() ? CellRead{CellStatus::unloaded,0}
                                 : CellRead{CellStatus::resident,it->second};
    }
    TerrainToolEdit stage(VoxelEdit e) override {
        if (pending) return {TerrainEditStatus::busy,0};
        if (read(e.cell).status != CellStatus::resident)
            return {TerrainEditStatus::unavailable,0};
        if (read(e.cell).material != e.expected.value_or(std::numeric_limits<MaterialId>::max()))
            return {TerrainEditStatus::stale,0};
        pending = e;
        phase = TerrainEditStatus::preparing;
        return {phase,++id};
    }
    TerrainEditStatus status(std::uint64_t ticket) const noexcept override {
        if (ticket != id || ticket == 0) return TerrainEditStatus::stale;
        return readyNow && phase == TerrainEditStatus::preparing ? TerrainEditStatus::ready : phase;
    }
    TerrainEditStatus commit(std::uint64_t ticket, std::span<const Aabb> occupied) override {
        if (status(ticket) != TerrainEditStatus::ready) return status(ticket);
        if (!pending) return TerrainEditStatus::stale;
        const auto change = *pending;
        pending.reset();
        if (change.material && !occupied.empty()) return phase = TerrainEditStatus::occupied;
        if (exact.at(change.cell) != *change.expected) return phase = TerrainEditStatus::stale;
        exact.at(change.cell) = change.material;
        ++commits;
        if (!change.material) ++zeros;
        return phase = TerrainEditStatus::committed;
    }
    void cancel(std::uint64_t ticket) noexcept override {
        if (ticket != id || !pending) return;
        pending.reset();
        ++cancellations;
        phase = TerrainEditStatus::stale;
    }
};
auto left(TerrainToolInstance &t) { return t.attributes().scalar_range(wear)->current; }

TEST(TerrainToolTransfer, LastWearMovesTheExactCellAndTheCarriedBlockCanStillBePlaced) {
    Terrain world;
    TerrainToolInstance tool(fresh(),{wear});
    for (int i=0; i<20; ++i) {
        const auto a = i % 2 == 0 ? west : east, b = a == west ? east : west;
        world.readyNow = false;
        ASSERT_EQ(tool.start(world,TerrainToolAction::lift,a), TerrainToolStatus::preparing);
        EXPECT_EQ(tool.advance(world,true,{}),TerrainToolStatus::preparing);
        EXPECT_EQ(tool.start(world,TerrainToolAction::lift,a),TerrainToolStatus::busy);
        EXPECT_EQ(left(tool),20-i);
        EXPECT_EQ(world.read(a).material,earth);
        EXPECT_FALSE(tool.carried());
        world.readyNow = true;
        ASSERT_EQ(tool.advance(world,true,{}),TerrainToolStatus::committed);
        EXPECT_EQ(tool.advance(world,true,{}),TerrainToolStatus::committed);
        EXPECT_EQ(left(tool),19-i);
        EXPECT_EQ(world.read(a).material,0);
        EXPECT_EQ(tool.carried(),earth);
        EXPECT_EQ(tool.start(world,TerrainToolAction::lift,b),TerrainToolStatus::carryFull);
        ASSERT_EQ(tool.start(world,TerrainToolAction::place,b),TerrainToolStatus::preparing);
        EXPECT_EQ(tool.carried(),earth);
        ASSERT_EQ(tool.advance(world,true,{}),TerrainToolStatus::committed);
        EXPECT_FALSE(tool.carried());
        EXPECT_EQ(world.read(b).material,earth);
        EXPECT_EQ(left(tool),19-i);
        EXPECT_EQ(world.read(untouched).material,7);
    }
    EXPECT_EQ(world.zeros,20);
    EXPECT_EQ(world.commits,40);
    EXPECT_EQ(tool.start(world,TerrainToolAction::lift,west),TerrainToolStatus::worn);
}

TEST(TerrainToolTransfer, OccupiedPlacementAndOutOfReachCancellationCannotLoseThePayload) {
    Terrain world;
    TerrainToolInstance tool(fresh(),{wear});
    world.readyNow = true;
    ASSERT_EQ(tool.start(world,TerrainToolAction::lift,west),TerrainToolStatus::preparing);
    ASSERT_EQ(tool.advance(world,true,{}),TerrainToolStatus::committed);
    ASSERT_EQ(tool.start(world,TerrainToolAction::place,east),TerrainToolStatus::preparing);
    const std::array actorEntered{Aabb{{21.33F,4.F,8.F},{21.66F,6.F,8.33F}}};
    EXPECT_EQ(tool.advance(world,true,actorEntered),TerrainToolStatus::occupied);
    EXPECT_EQ(tool.carried(),earth);
    EXPECT_EQ(left(tool),19);
    EXPECT_EQ(world.read(east).material,0);
    ASSERT_EQ(tool.start(world,TerrainToolAction::place,east),TerrainToolStatus::preparing);
    EXPECT_EQ(tool.advance(world,false,{}),TerrainToolStatus::outOfReach);
    EXPECT_EQ(world.cancellations,1);
    EXPECT_EQ(tool.carried(),earth);
    ASSERT_EQ(tool.start(world,TerrainToolAction::place,east),TerrainToolStatus::preparing);
    ASSERT_EQ(tool.advance(world,true,{}),TerrainToolStatus::committed);
    EXPECT_EQ(world.read(east).material,earth);
    EXPECT_EQ(left(tool),19);
}

TEST(TerrainToolTransfer, StaleTicketsAndOtherMountsCannotCreditOrSpendAnItem) {
    Terrain world, other;
    TerrainToolInstance tool(fresh(),{wear});
    EXPECT_EQ(tool.start(world,TerrainToolAction::lift,{64,12,37}),TerrainToolStatus::unavailable);
    ASSERT_EQ(tool.start(world,TerrainToolAction::lift,west),TerrainToolStatus::preparing);
    world.cancel(world.id);
    const auto newEdit = world.stage({untouched,8,7});
    ASSERT_EQ(newEdit.status,TerrainEditStatus::preparing);
    world.readyNow = true;
    EXPECT_EQ(tool.advance(world,true,{}),TerrainToolStatus::failed);
    ASSERT_TRUE(world.pending);
    EXPECT_EQ(world.pending->cell,untouched);
    world.cancel(world.id);
    ASSERT_EQ(tool.start(world,TerrainToolAction::lift,west),TerrainToolStatus::preparing);
    other.id = world.id - 1; // a distinct mount may issue the same integer ticket
    ASSERT_EQ(other.stage({untouched,8,7}).ticket,world.id);
    EXPECT_EQ(tool.advance(other,true,{}),TerrainToolStatus::unavailable);
    EXPECT_EQ(left(tool),20);
    EXPECT_FALSE(tool.carried());
    EXPECT_EQ(world.read(west).material,earth);
    EXPECT_EQ(other.read(untouched).material,7);
    EXPECT_EQ(other.commits,0);
}
TEST(TerrainToolTransfer, ATimeoutOrForeignPaletteCannotClearACarriedBlock) {
    Terrain original, other;
    TerrainToolInstance tool(fresh(), {wear});
    original.readyNow = true;
    ASSERT_EQ(tool.start(original, TerrainToolAction::lift, west), TerrainToolStatus::preparing);
    ASSERT_EQ(tool.advance(original, true, {}), TerrainToolStatus::committed);
    ASSERT_EQ(tool.start(other, TerrainToolAction::place, east), TerrainToolStatus::unavailable);
    original.readyNow = false;
    ASSERT_EQ(tool.start(original, TerrainToolAction::place, east), TerrainToolStatus::preparing);
    for (std::uint32_t i = 1; i < TerrainToolInstance::maxPrepareSteps; ++i)
        ASSERT_EQ(tool.advance(original, true, {}), TerrainToolStatus::preparing);
    EXPECT_EQ(tool.advance(original, true, {}), TerrainToolStatus::timedOut);
    EXPECT_EQ(original.cancellations, 1);
    EXPECT_EQ(tool.carried(), earth);
    EXPECT_EQ(left(tool), 19);
    EXPECT_EQ(original.read(east).material, 0);
    original.readyNow = true;
    ASSERT_EQ(tool.start(original, TerrainToolAction::place, east), TerrainToolStatus::preparing);
    EXPECT_EQ(tool.advance(original, true, {}), TerrainToolStatus::committed);
    EXPECT_EQ(original.read(east).material, earth);
    EXPECT_EQ(other.read(east).material, 0);
}

} // namespace

