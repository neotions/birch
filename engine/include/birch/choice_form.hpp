#pragma once

#include "birch/ui_style.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace birch::ui {

struct ChoiceId {
    std::uint32_t value{};
    friend constexpr bool operator==(ChoiceId, ChoiceId) = default;
};

struct ChoiceOption {
    ChoiceId id;
    std::string_view label, description;
};

struct ChoiceFormView {
    std::string_view title, subtitle;
    std::span<const ChoiceOption> options;
    std::string_view confirmLabel = "Continue", cancelLabel = "Cancel";
};

enum class ChoiceFormStatus { choosing, confirmed, cancelled };

struct ChoiceFormRect {
    float x{}, y{}, width{}, height{};
    [[nodiscard]] constexpr bool contains(float px, float py) const noexcept {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};

class ChoiceFormLayout {
  public:
    static constexpr std::size_t maxOptions = 9;

    ChoiceFormLayout(float width, float height, std::size_t optionCount) noexcept
        : optionCount_(optionCount) {
        if (!std::isfinite(width) || !std::isfinite(height) || width < 240.F || height < 180.F ||
            optionCount == 0 || optionCount > maxOptions)
            return;
        const float baseHeight = header + rowStep * static_cast<float>(optionCount) + footer;
        scale_ = std::min({1.18F, (width - 24.F) / baseWidth, (height - 24.F) / baseHeight});
        panel_ = {(width - baseWidth * scale_) * .5F, (height - baseHeight * scale_) * .5F,
                  baseWidth * scale_, baseHeight * scale_};
    }

    [[nodiscard]] float scale() const noexcept { return scale_; }
    [[nodiscard]] std::size_t option_count() const noexcept { return optionCount_; }
    [[nodiscard]] ChoiceFormRect panel() const noexcept { return panel_; }

    // The footer controls follow the option rows in keyboard focus order.
    [[nodiscard]] ChoiceFormRect control(std::size_t index) const noexcept {
        if (scale_ <= 0.F || index > optionCount_ + 1U)
            return {};
        const float x = panel_.x + inset * scale_;
        const float width = panel_.width - 2.F * inset * scale_;
        const float rowTop = panel_.y + header * scale_;
        if (index < optionCount_)
            return {x, rowTop + rowStep * static_cast<float>(index) * scale_, width,
                    (rowStep - 6.F) * scale_};
        const float y = rowTop + (rowStep * static_cast<float>(optionCount_) + 8.F) * scale_;
        constexpr float buttonWidth = 135.F, buttonGap = 8.F;
        return {x + width - (index == optionCount_ ? (2.F * buttonWidth + buttonGap) : buttonWidth) * scale_,
                y, buttonWidth * scale_, 35.F * scale_};
    }

    [[nodiscard]] std::optional<std::size_t> hit(float px, float py) const noexcept {
        if (scale_ > 0.F)
            for (std::size_t i = 0; i < optionCount_ + 2U; ++i)
                if (control(i).contains(px, py))
                    return i;
        return {};
    }

  private:
    static constexpr float baseWidth = 488.F, header = 86.F, rowStep = 62.F, footer = 59.F, inset = 18.F;
    std::size_t optionCount_;
    float scale_{};
    ChoiceFormRect panel_{};
};

// This component owns transient focus/selection only. The caller keeps the
// borrowed form strings and options alive and acts on a confirmed game ID.
class ChoiceForm {
  public:
    explicit ChoiceForm(ChoiceFormView view) noexcept : view_(view), valid_(valid_view(view)) {}

    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] ChoiceFormStatus status() const noexcept { return status_; }
    [[nodiscard]] std::size_t focused_control() const noexcept { return focus_; }
    [[nodiscard]] std::optional<std::size_t> selection() const noexcept { return selection_; }
    [[nodiscard]] std::optional<ChoiceId> result() const noexcept {
        if (status_ == ChoiceFormStatus::confirmed && selection_)
            return view_.options[*selection_].id;
        return {};
    }

    void move_focus(bool backwards) noexcept {
        if (!active())
            return;
        const std::size_t count = view_.options.size() + 2U;
        focus_ = (focus_ + (backwards ? count - 1U : 1U)) % count;
    }

    void pick(std::size_t index) noexcept {
        if (!active() || index >= view_.options.size())
            return;
        selection_ = index;
        // A distinct second action confirms the choice, from any input device.
        focus_ = view_.options.size() + 1U;
    }

    void activate(std::size_t index) noexcept {
        if (!active())
            return;
        if (index < view_.options.size())
            pick(index);
        else if (index == view_.options.size())
            cancel();
        else if (index == view_.options.size() + 1U && selection_)
            status_ = ChoiceFormStatus::confirmed;
    }

    void activate_focused() noexcept { activate(focus_); }
    void cancel() noexcept {
        if (active())
            status_ = ChoiceFormStatus::cancelled;
    }

    [[nodiscard]] ChoiceFormLayout layout(float width, float height) const noexcept {
        return {width, height, valid_ ? view_.options.size() : 0U};
    }

    void draw(DrawList &ui, const ChoiceFormLayout &geometry,
              std::optional<std::size_t> hovered = {}) const {
        const float s = geometry.scale();
        if (!valid() || s <= 0.F || geometry.option_count() != view_.options.size())
            return;
        const auto font = ui.text_style;
        ui.text_style = DrawList::TextStyle::modern;
        const auto panel = geometry.panel();
        const auto text = [&](float x, float y, float width, std::string_view label, float size, Color color) {
            if (!label.empty()) {
                const auto measured = ui.text_width(label, size * s);
                const auto fit = measured > width ? width / measured : 1.F;
                ui.text(x, y, std::string(label), size * s * fit, color);
            }
        };
        constexpr Color bright = ui_neutral(.97F, 1.F);
        constexpr Color muted = ui_neutral(.74F, 1.F);
        hud_rounded_fill(ui, panel.x, panel.y, panel.width, panel.height, 12.F * s, panelBorder);
        hud_rounded_fill(ui, panel.x + s, panel.y + s, panel.width - 2.F * s,
                         panel.height - 2.F * s, 11.F * s, panelBackground);
        text(panel.x + 22.F * s, panel.y + 18.F * s, panel.width - 44.F * s, view_.title, 3.04F, bright);
        text(panel.x + 22.F * s, panel.y + 54.F * s, panel.width - 44.F * s, view_.subtitle, 1.5F, muted);

        for (std::size_t i = 0; i < view_.options.size() + 2U; ++i) {
            const auto rect = geometry.control(i);
            const bool option = i < view_.options.size();
            const bool confirm = i == view_.options.size() + 1U;
            const bool selected = option && i == selection_;
            const bool focused = focus_ == i || hovered == i;
            const bool enabled = !confirm || selection_.has_value();
            if (selected || (focused && enabled)) {
                hud_rounded_fill(ui, rect.x, rect.y, rect.width, rect.height, 7.F * s,
                                 ui_neutral(selected ? .66F : .44F, .72F));
                hud_rounded_fill(ui, rect.x + s, rect.y + s, rect.width - 2.F * s, rect.height - 2.F * s,
                                 6.F * s, selected ? panelAction : panelInset);
            } else {
                hud_rounded_fill(ui, rect.x, rect.y, rect.width, rect.height, 7.F * s, panelInset);
            }
            if (option) {
                const auto &entry = view_.options[i];
                text(rect.x + 14.F * s, rect.y + 20.F * s, 18.F * s, std::to_string(i + 1U), 1.5F, muted);
                if (selected)
                    ui.rect(rect.x + 35.F * s, rect.y + 13.F * s, 2.F * s, rect.height - 26.F * s, bright);
                const float left = 49.F * s, available = rect.width - left - 12.F * s;
                text(rect.x + left, rect.y + 10.F * s, available, entry.label, 2.05F, bright);
                text(rect.x + left, rect.y + 33.F * s, available, entry.description, 1.40F, muted);
            } else {
                const auto caption = confirm ? view_.confirmLabel : view_.cancelLabel;
                const auto width = std::min(ui.text_width(caption, 1.65F * s), rect.width - 18.F * s);
                text(rect.x + (rect.width - width) * .5F, rect.y + 10.F * s, width, caption, 1.65F,
                     enabled ? bright : ui_neutral(.52F, 1.F));
            }
        }
        ui.text_style = font;
    }

  private:
    [[nodiscard]] bool active() const noexcept {
        return valid_ && status_ == ChoiceFormStatus::choosing;
    }

    [[nodiscard]] static bool valid_view(ChoiceFormView view) noexcept {
        if (view.options.empty() || view.options.size() > ChoiceFormLayout::maxOptions ||
            view.title.empty() || view.confirmLabel.empty() || view.cancelLabel.empty())
            return false;
        for (std::size_t i = 0; i < view.options.size(); ++i) {
            if (view.options[i].label.empty())
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (view.options[i].id == view.options[j].id)
                    return false;
        }
        return true;
    }

    ChoiceFormView view_;
    bool valid_;
    std::size_t focus_{};
    std::optional<std::size_t> selection_;
    ChoiceFormStatus status_ = ChoiceFormStatus::choosing;
};

} // namespace birch::ui
