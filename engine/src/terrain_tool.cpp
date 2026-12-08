#include "birch/terrain_tool.hpp"

#include <type_traits>

namespace birch {
namespace {

TerrainToolStatus gameplay_status(TerrainEditStatus s) noexcept {
    switch (s) {
    case TerrainEditStatus::idle: return TerrainToolStatus::idle;
    case TerrainEditStatus::preparing:
    case TerrainEditStatus::ready: return TerrainToolStatus::preparing;
    case TerrainEditStatus::committed: return TerrainToolStatus::committed;
    case TerrainEditStatus::busy: return TerrainToolStatus::busy;
    case TerrainEditStatus::occupied: return TerrainToolStatus::occupied;
    case TerrainEditStatus::unavailable: return TerrainToolStatus::unavailable;
    default: return TerrainToolStatus::failed;
    }
}
} // namespace

std::optional<CellCoord> TerrainToolInstance::target() const noexcept {
    return pending_ ? std::optional{pending_->target} : std::nullopt;
}

TerrainToolStatus TerrainToolInstance::start(TerrainToolWorld &world, TerrainToolAction action,
                                              CellCoord cell) {
    if (pending_) return TerrainToolStatus::busy; // Preserve the armed operation, not a second edge.
    if (!world.authority()) return status_ = TerrainToolStatus::unavailable;
    const bool lifting = action == TerrainToolAction::lift;
    if (lifting && carried_) return status_ = TerrainToolStatus::carryFull;
    if (lifting && !attributes_.can_spend(wear_.attribute, wear_.perLift))
        return status_ = TerrainToolStatus::worn;
    if (!lifting && !carried_) return status_ = TerrainToolStatus::carryEmpty;
    if (!lifting && carriedFrom_ != world.authority()) return status_ = TerrainToolStatus::unavailable;
    const auto before = world.read(cell);
    if (before.status != CellStatus::resident) return status_ = TerrainToolStatus::unavailable;
    if (lifting ? before.material == MaterialId{} : before.material != MaterialId{})
        return status_ = TerrainToolStatus::noTarget;

    const MaterialId exact = lifting ? before.material : *carried_;
    const auto staged = world.stage({cell, lifting ? MaterialId{} : exact, before.material});
    // An actual guarded change can never be a no-op. Never credit a payload
    // from a late success, an invalid ticket, or an unsolicited commit.
    if ((staged.status != TerrainEditStatus::preparing && staged.status != TerrainEditStatus::ready) ||
        staged.ticket == 0)
        return status_ = staged.status == TerrainEditStatus::committed
                           ? TerrainToolStatus::failed : gameplay_status(staged.status);
    pending_ = Pending{world.authority(), staged.ticket, action, cell, exact};
    return status_ = TerrainToolStatus::preparing;
}

TerrainToolStatus TerrainToolInstance::advance(TerrainToolWorld &world, bool eligibleNow,
                                                std::span<const Aabb> occupied) {
    if (!pending_) return status_;
    const auto p = *pending_;
    if (p.authority != world.authority()) {
        // The old mount owns its own cleanup. Never use a numerically identical
        // ticket to touch a different mount.
        pending_.reset();
        return status_ = TerrainToolStatus::unavailable;
    }
    const auto current = world.status(p.ticket);
    if (current != TerrainEditStatus::preparing && current != TerrainEditStatus::ready) {
        pending_.reset();
        return status_ = current == TerrainEditStatus::committed
                           ? TerrainToolStatus::failed : gameplay_status(current);
    }
    if (!eligibleNow) {
        world.cancel(p.ticket);
        pending_.reset();
        return status_ = TerrainToolStatus::outOfReach;
    }
    if (current == TerrainEditStatus::preparing) {
        if (++pending_->waitingSteps < maxPrepareSteps) return status_ = TerrainToolStatus::preparing;
        world.cancel(p.ticket);
        pending_.reset();
        return status_ = TerrainToolStatus::timedOut;
    }

    static_assert(std::is_nothrow_copy_assignable_v<ItemInstanceAttributes>);
    // Prepare the nothrow-assignable item state *before* asking for the
    // irreversible world publication. No callbacks/reads of item state may
    // interleave this owner's terrain commit and assignment.
    auto after = attributes_;
    if (p.action == TerrainToolAction::lift && !after.spend(wear_.attribute, wear_.perLift)) {
        world.cancel(p.ticket);
        pending_.reset();
        return status_ = TerrainToolStatus::worn;
    }
    const auto result = world.commit(p.ticket, occupied);
    if (result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready)
        return status_ = TerrainToolStatus::preparing;
    pending_.reset();
    if (result == TerrainEditStatus::committed) {
        attributes_ = after;
        if (p.action == TerrainToolAction::lift) {
            carried_ = p.material;
            carriedFrom_ = p.authority;
        } else {
            carried_.reset();
            carriedFrom_ = nullptr;
        }
    }
    return status_ = gameplay_status(result);
}

} // namespace birch

