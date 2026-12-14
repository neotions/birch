#pragma once

#include "../../app/world_host.hpp"
#include "birch/loot_panel.hpp"
#include "item_portraits.hpp"
#include "trail_rewards.hpp"

#include <array>
#include <optional>
#include <utility>

namespace dangerous_cavern {

// The host owns the contents. Keep a selection and at most one outstanding
// transfer here, never a second copy of the player's inventory.
class LootWindow final : public birch::app::GameModal {
  public:
    struct Request {
        unsigned row;
        std::uint32_t serial;
    };

    bool active() const override { return open_; }
    std::optional<Request> take_request() { return std::exchange(request_, std::nullopt); }
    void dismiss() override {
        if (open_) request_ = Request{LootView::closed, offer_.serial};
        open_ = pending_ = false;
    }
    void rejected(std::uint32_t serial, std::string_view reason = {}) {
        if (!open_ || serial != offer_.serial || !pending_) return;
        pending_ = false;
        for (auto &row : rows_) row.enabled = true;
        status_ = reason.empty() ? "Couldn't take that. Check your bag and distance." : reason;
    }
    void sync(const Provisions &bag, bool interrupted, const birch::app::GameControls *keys) {
        const auto &next = bag.loot;
        const bool fresh = initialized_ && next.serial != offer_.serial;
        initialized_ = true;
        const bool changed = next.remaining != offer_.remaining;
        offer_ = next;
        if (interrupted || next.source > LootView::hart || !next.remaining) {
            open_ = pending_ = false;
            request_.reset();
            return;
        }
        if (fresh) {
            panel_ = {};
            open_ = true;
            request_.reset();
        }
        if (fresh || changed) {
            status_.clear();
            if (!fresh && pendingAll_ && pending_)
                status_ = "Some items didn't fit. You can come back for them.";
            pending_ = false;
            count_ = 0;
            for (unsigned i = 1; i <= static_cast<unsigned>(LootItem::manifest); ++i) {
                const auto item = static_cast<LootItem>(i);
                if (next.remaining & loot_bit(item))
                    rows_[count_++] = {i, name(item), item == LootItem::coins ? next.coins : 1U};
            }
        }
        takeKey_ = keys ? keys->key(SDL_SCANCODE_F) : SDL_SCANCODE_F;
        allKey_ = keys ? keys->key(SDL_SCANCODE_R) : SDL_SCANCODE_R;
    }

    void input(SDL_Scancode key, std::optional<birch::Vec3> click) override {
        using enum birch::ui::LootAction;
        if (!active()) return;
        if (key == SDL_SCANCODE_ESCAPE) return dismiss();
        const auto content = view();
        birch::ui::LootResult result;
        if (click)
            result = panel_.click(content, size_.width, size_.height, click->x, click->y);
        else if (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN)
            panel_.move(content, key == SDL_SCANCODE_UP ? -1 : 1);
        else if (key == SDL_SCANCODE_F || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)
            result = panel_.activate(content, take);
        else if (key == SDL_SCANCODE_R || key == SDL_SCANCODE_Q)
            result = panel_.activate(content, takeAll);
        if (result.action == close) return dismiss();
        if (pending_ || result.action == none) return;
        pendingAll_ = result.action == takeAll;
        request_ = Request{pendingAll_ ? 0U : static_cast<unsigned>(result.id), offer_.serial};
        pending_ = true;
        for (auto &row : rows_) row.enabled = false;
        status_ = "Taking items...";
    }

    void draw(birch::DrawList &ui, birch::ui::Viewport viewport, birch::Vec3 pointer,
              std::string_view padAccept, std::string_view padBack) override {
        if (!active()) return;
        size_ = viewport;
        confirm_ = padAccept.empty() ? SDL_GetScancodeName(takeKey_) : padAccept;
        all_ = padAccept.empty() ? SDL_GetScancodeName(allKey_) : "RB";
        cancel_ = padBack.empty() ? "Esc" : padBack;
        panel_.draw(ui, view(), size_.width, size_.height,
                    padAccept.empty() ? std::optional{pointer} : std::nullopt, draw_icon);
    }

  private:
    birch::ui::LootPanel panel_;
    birch::ui::Viewport size_{};
    LootView offer_;
    std::array<birch::ui::LootRow, birch::ui::LootPanel::maxRows> rows_{};
    std::size_t count_{};
    std::optional<Request> request_;
    bool initialized_{}, open_{}, pending_{}, pendingAll_{};
    std::string status_, confirm_{"F"}, all_{"R"}, cancel_{"Esc"};
    SDL_Scancode takeKey_{SDL_SCANCODE_F}, allKey_{SDL_SCANCODE_R};

    std::string_view name(LootItem item) const {
        switch (item) {
        case LootItem::coins: return "Coins";
        case LootItem::healing: return "Healing Potion";
        case LootItem::damage: return "Damage Potion";
        case LootItem::scimitar: return "Scimitar";
        case LootItem::longbow: return "Longbow";
        case LootItem::ice: return "Ice Wand";
        case LootItem::clue: return offer_.source == 0 ? "Forester's note" : "Waterlogged note";
        case LootItem::manifest: return "Nell's manifest";
        }
        return {};
    }
    birch::ui::LootView view() const {
        const auto title = offer_.source == LootView::hart ? "Hart chest" : trail::caches[offer_.source].name;
        return {title, std::span{rows_}.first(count_), status_, confirm_, all_, cancel_,
                birch::ui::UiIcon::packageOpen};
    }
    static void draw_icon(birch::DrawList &ui, const birch::ui::LootRow &row, float x, float y, float size) {
        const auto item = static_cast<LootItem>(row.id);
        const auto pixel = [&](float u, float v, float w, float h, birch::Color color) {
            const float step = size / 16.F;
            ui.rect(x + step*u, y + step*v, w*step, h*step, color);
        };
        if (item == LootItem::coins) {
            for (int i = 0; i < 3; ++i) {
                const float u = i == 1 ? 4.F : 3.F, v = 10.F - 3.F*i;
                pixel(u,v,9,4,{.63F,.33F,.09F,1});
                pixel(u+1,v-1,7,3,{.96F,.68F,.21F,1});
                pixel(u+1,v,4,1,{1,.9F,.5F,1});
                pixel(u+1,v+2,2,1,{.94F,.58F,.14F,1});
            }
        } else if (item == LootItem::clue || item == LootItem::manifest) {
            pixel(3,2,10,13,{.55F,.39F,.23F,1});
            pixel(3,1,9,13,{.91F,.83F,.64F,1});
            pixel(10,1,2,2,{1,.94F,.79F,1});
            for (float v : {4.F,6.F,8.F}) pixel(5,v,v==8.F?3.F:5.F,1,{.4F,.29F,.19F,1});
            pixel(9,10,4,3,item==LootItem::manifest ? birch::Color{.77F,.18F,.13F,1}
                                                     : birch::Color{.19F,.43F,.32F,1});
        } else {
            constexpr std::array<unsigned,7> slots{0,0,3,6,1,8,9};
            portraits::draw(ui,slots.at(row.id),x + size*.5F,y + size*.5F,size);
        }
    }
};
} // namespace dangerous_cavern
