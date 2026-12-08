#pragma once

#include "birch/column_runtime.hpp"
#include "birch/entities.hpp"
#include "birch/item_attributes.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace birch {

enum class TerrainToolAction { lift, place };

struct TerrainToolRequest {
    EntityHandle item;
    TerrainToolAction action;
    Vec3 direction;
};

enum class TerrainToolStatus {
    idle, preparing, committed, busy, noTarget, unavailable, worn, carryFull, carryEmpty,
    occupied, outOfReach, timedOut, failed
};

struct TerrainToolView {
    EntityHandle item;
    std::string_view name;
    unsigned durability{}, maxDurability{};
    std::optional<MaterialId> carried;
    TerrainToolStatus status{};
};

// Game code chooses which material/face is eligible and performs its reach and
// obstruction queries. This engine helper knows only exact cells and staged
// changes. A valid lease belongs to one still-mounted authority, one batch;
// game-side cancellation cannot commit (or cancel) a different batch.
struct TerrainToolEdit {
    TerrainEditStatus status{TerrainEditStatus::invalid};
    std::uint64_t ticket{}; // Nonzero only for this newly queued transaction.
};

class TerrainToolWorld {
  public:
    virtual ~TerrainToolWorld() = default;
    [[nodiscard]] virtual const void *authority() const noexcept = 0;
    [[nodiscard]] virtual CellRead read(CellCoord cell) const noexcept = 0;
    [[nodiscard]] virtual TerrainToolEdit stage(VoxelEdit edit) = 0;
    [[nodiscard]] virtual TerrainEditStatus status(std::uint64_t ticket) const noexcept = 0;
    [[nodiscard]] virtual TerrainEditStatus commit(std::uint64_t ticket,
                                                  std::span<const Aabb> occupied) = 0;
    virtual void cancel(std::uint64_t ticket) noexcept = 0;
};

struct TerrainToolWear {
    ItemAttributeId attribute;
    std::uint32_t perLift{1};
};

// Part of a single item instance, never of the selected slot. Slot switching
// does not clear it. The carried value is a real palette identity. It becomes
// available only after lift commit and stays held until placement commits.
class TerrainToolInstance {
  public:
    explicit TerrainToolInstance(ItemInstanceAttributes attributes, TerrainToolWear wear) noexcept
        : attributes_(std::move(attributes)), wear_(wear) {}

    TerrainToolInstance(const TerrainToolInstance &) = delete;
    TerrainToolInstance &operator=(const TerrainToolInstance &) = delete;
    TerrainToolInstance(TerrainToolInstance &&) = delete;
    TerrainToolInstance &operator=(TerrainToolInstance &&) = delete;

    [[nodiscard]] const ItemInstanceAttributes &attributes() const noexcept { return attributes_; }
    [[nodiscard]] std::optional<MaterialId> carried() const noexcept { return carried_; }
    [[nodiscard]] TerrainToolStatus status() const noexcept { return status_; }
    [[nodiscard]] std::optional<CellCoord> target() const noexcept;
    [[nodiscard]] TerrainToolStatus start(TerrainToolWorld &, TerrainToolAction, CellCoord);
    // 5 s at Birch's 120 Hz fixed tick. A paused simulation does not charge time.
    static constexpr std::uint32_t maxPrepareSteps = 600;
    // Invoke at the fixed-tick, pre-motion publication boundary. eligibleNow
    // is a fresh game reach/occlusion/liveness decision. The world independently
    // decides whether current bodies permit the proposed solid placement.
    [[nodiscard]] TerrainToolStatus advance(TerrainToolWorld &, bool eligibleNow,
                                            std::span<const Aabb> occupied);

  private:
    struct Pending {
        const void *authority;
        std::uint64_t ticket;
        TerrainToolAction action;
        CellCoord target;
        MaterialId material;
        std::uint32_t waitingSteps{};
    };
    ItemInstanceAttributes attributes_;
    TerrainToolWear wear_;
    std::optional<MaterialId> carried_;
    const void *carriedFrom_{}; // Palette IDs are mount-local.
    std::optional<Pending> pending_;
    TerrainToolStatus status_{TerrainToolStatus::idle};
};

} // namespace birch

