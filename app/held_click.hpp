#pragma once

#include "birch/world_play.hpp"

namespace birch::app {

// Scoped to the item that received the captured mouse-down. Repeating is an
// input intent; the fixed-tick item action still owns timing and validation.
class HeldPrimaryClick {
  public:
    void press(const WorldPlay &play, ItemUseRequest request) noexcept {
        releaseItem_ = request.action == WorldItemAction::primary && play.world_item_releases_primary(request.item)
            ? std::optional{request.item} : std::nullopt;
        item_ = request.action == WorldItemAction::primary &&
                play.world_item_repeats_primary(request.item)
            ? std::optional{request.item} : std::nullopt;
    }

    [[nodiscard]] std::optional<ItemUseRequest> release(Vec3 aim) noexcept {
        const auto item = releaseItem_;
        clear();
        return item ? std::optional{ItemUseRequest{*item, aim, WorldItemAction::primary,
                                                  ItemInputPhase::release}} : std::nullopt;
    }

    void clear() noexcept { item_.reset(); releaseItem_.reset(); }

    [[nodiscard]] std::optional<ItemUseRequest> repeat(const WorldPlay &play, Vec3 aim) noexcept {
        if (!item_)
            return {};
        if (play.equipped_world_item() != item_ || !play.world_item_repeats_primary(*item_)) {
            clear();
            return {};
        }
        return ItemUseRequest{*item_, aim, WorldItemAction::primary};
    }

  private:
    std::optional<EntityHandle> item_, releaseItem_;
};

} // namespace birch::app
