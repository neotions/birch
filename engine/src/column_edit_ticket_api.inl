// Called from column_runtime.cpp. The unqualified status is debugging/legacy;
// a receipt belongs to its mount and one real batch, not that mutable status.
TerrainEditStatus ColumnRuntime::begin_receipted_terrain_edit(std::span<const VoxelEdit> edits) {
    return impl_->begin_edit(edits, true);
}
std::uint64_t ColumnRuntime::terrain_edit_ticket() const noexcept {
    return impl_->edit ? impl_->editTicket : 0;
}
TerrainEditStatus ColumnRuntime::terrain_edit_status(std::uint64_t ticket) const noexcept {
    if (!ticket || ticket != impl_->editTicket) return TerrainEditStatus::stale;
    return impl_->edit ? impl_->editStatus : impl_->editOutcome;
}
TerrainEditStatus ColumnRuntime::commit_terrain_edit(std::uint64_t ticket,
                                                      std::span<const Aabb> liveOccupancy) {
    if (!ticket || ticket != impl_->editTicket) return TerrainEditStatus::stale;
    return impl_->edit ? impl_->commit_edit(liveOccupancy, ticket) : impl_->editOutcome;
}
void ColumnRuntime::cancel_terrain_edit(std::uint64_t ticket) noexcept {
    if (ticket && ticket == impl_->editTicket && impl_->edit)
        impl_->cancel_edit(TerrainEditStatus::stale);
}
