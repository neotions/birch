#include "birch/ui_components.hpp"
#include "birch/animation.hpp"
#include "birch/ui_style.hpp"

#include <cstdio>
#include <stdexcept>

namespace birch::ui {
namespace {

constexpr Color ink{.96F, .98F, .93F, 1.F};
constexpr Color muted{.74F, .84F, .80F, 1.F};

struct Rect {
    float x, y, w, h;
    bool contains(Vec3 point) const {
        return point.x >= x && point.x < x + w && point.y >= y && point.y < y + h;
    }
};

Rect bag_card(Viewport view) {
    const float width = std::max(0.F, std::min(view.width - 32.F, 416.F));
    const float height = std::min(224.F, view.height - 12.F);
    return {(view.width - width) * .5F, (view.height - height) * .5F +
            std::min(8.F, (view.height - height) * .5F), width, height};
}

Rect bag_row(Rect card) {
    const float scale = card.h / 224.F;
    return {card.x + 20.F, card.y + 89.F * scale, card.w - 40.F, 55.F * scale};
}

Rect bag_button(Rect card) {
    const float scale = card.h / 224.F;
    return {card.x + 20.F, card.y + 145.F * scale, card.w - 40.F, 36.F * scale};
}

constexpr float barGap = 4.F, barHeight = 37.F, barBorder = 6.F;
Rect action_bar_layout(Viewport viewport, std::size_t slots, float bottomInset) {
    const float count = static_cast<float>(slots);
    const float slotWidth = std::min(73.F, (viewport.width - 28.F - (count - 1.F) * barGap) / count);
    if (slotWidth < 8.F || viewport.height < barHeight + 2.F * barBorder)
        return {};
    const float width = slotWidth * count + barGap * (count - 1.F);
    const float y = std::max(barBorder, viewport.height - barHeight - std::max(barBorder, bottomInset));
    return {(viewport.width - width) * .5F, y, slotWidth, barHeight};
}

void fitted(DrawList &draw, float x, float y, float width, std::string_view value, float scale,
            Color color = ink) {
    if (!value.empty() && width > 0.F)
        draw.text(x, y, std::string(value), std::min(scale, width / draw.text_width(value, 1.F)), color);
}

// Prefer a word boundary, but allow a single long token to span lines.
std::string message_line(const DrawList &draw, std::string_view &rest, float font, float width) {
    float used = 0.F;
    std::size_t end = 0;
    while (end < rest.size() && rest[end] != '\n') {
        used += draw.text_width(rest.substr(end, 1), font);
        if (used > width) {
            const auto space = rest.rfind(' ', end);
            if (space != std::string_view::npos)
                end = space;
            break;
        }
        ++end;
    }
    std::string line(rest.substr(0, end));
    rest.remove_prefix(end);
    rest.remove_prefix(std::min(rest.size(), rest.find_first_not_of(" \n")));
    return line;
}

} // namespace

void Message::show(std::string_view content, std::optional<double> durationSeconds) {
    const auto first = content.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos ||
        (durationSeconds && (!std::isfinite(*durationSeconds) || *durationSeconds <= 0.0))) {
        clear();
        return;
    }
    content_ = content.substr(first, content.find_last_not_of(" \t\r\n") - first + 1);
    for (auto &ch : content_)
        if (ch == '\t' || ch == '\r')
            ch = ' ';
    duration_ = durationSeconds;
    elapsed_ = 0.0;
}

void Message::clear() noexcept {
    content_.clear();
}

void Message::advance(double seconds) noexcept {
    if (content_.empty() || !std::isfinite(seconds) || seconds <= 0.0)
        return;
    elapsed_ += seconds;
    if (duration_ && elapsed_ >= *duration_)
        clear();
}

void Message::draw(DrawList &draw, Viewport viewport) const {
    if (content_.empty() || !std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 160.F || viewport.height < 120.F)
        return;

    const auto previous = draw.text_style;
    draw.text_style = face;
    const float scale =
        std::clamp(std::min(viewport.height / 800.F, viewport.width / 320.F), .8F, 1.65F);
    const float font = 2.5F * scale;
    const float limit = std::min(520.F * scale, viewport.width - 56.F * scale);
    std::array<std::string, 3> lines;
    std::string_view rest = content_;
    float widest = 0.F;
    std::size_t count = 0;
    while (!rest.empty() && count < lines.size()) {
        auto &line = lines[count++];
        const auto start = rest;
        line = message_line(draw, rest, font, limit);
        if (count == lines.size() && !rest.empty()) {
            rest = start;
            line = message_line(draw, rest, font, limit - draw.text_width("...", font)) + "...";
        }
        widest = std::max(widest, draw.text_width(line, font));
    }

    constexpr AnimationTrack<float> entry{-6.F, 0.F, AnimationCurve::smooth};
    constexpr AnimationTrack<float> fade{0.F, 1.F, AnimationCurve::smooth};
    float opacity = 1.F;
    if (duration_) {
        const double fadeSeconds = std::min(.3, *duration_ * .25);
        const double left = *duration_ - elapsed_;
        if (left < fadeSeconds)
            opacity = fade.sample(float(left / fadeSeconds));
    }
    auto background = surface, foreground = text;
    background.a *= opacity;
    foreground.a *= opacity;
    const float pitch = 26.F * scale;
    const float w = widest + 36.F * scale, h = 16.F * scale + pitch * float(count);
    const float x = (viewport.width - w) * .5F;
    const float y = viewport.height * .18F + scale * entry.sample(float(elapsed_ / .16));
    const float radius = 9.F * scale;
    soft_panel(draw, x, y, w, h, radius, radius, background, background, .45F);
    for (std::size_t i = 0; i < count; ++i) {
        const float left = (viewport.width - draw.text_width(lines[i], font)) * .5F;
        draw.text(left, y + 9.F * scale + pitch * float(i), lines[i], font, foreground);
    }
    draw.text_style = previous;
}

void ActionPrompt::draw(DrawList &draw, Viewport viewport, std::string_view target,
                        std::string_view verb, std::string_view key, std::string_view disabled) const {
    if (target.empty() || viewport.width < 130.F || viewport.height < 135.F)
        return;
    const auto old = draw.text_style;
    draw.text_style = style.face;
    const auto s = std::clamp(viewport.height / 800.F, .70F, 1.55F) *
                   std::clamp(style.scale, .85F, 1.40F);
    const auto w = std::min(viewport.width - 22.F, 232.F * s);
    const auto h = 64.F * s;
    const auto x = (viewport.width - w) * .5F;
    const auto y = std::min(viewport.height - h - 8.F, viewport.height * .5F + 30.F * s);
    hud_rounded_fill(draw, x, y + 2.F*s, w, h, 8.F*s, ui_neutral(.0F,.36F));
    hud_rounded_fill(draw, x, y, w, h, 8.F*s, style.surface);
    fitted(draw, x+13.F*s, y+8.F*s, w-26.F*s, target, 2.05F*s, style.supportingText);
    if (!disabled.empty()) {
        fitted(draw, x+13.F*s, y+34.F*s, w-26.F*s, disabled, 2.35F*s, style.text);
    } else {
        const auto keyWidth = std::clamp(draw.text_width(key, 2.16F*s) + 15.F*s, 29.F*s, w*.38F);
        if (!key.empty()) {
            hud_rounded_fill(draw, x+13.F*s, y+31.F*s, keyWidth, 25.F*s, 4.F*s, style.keySurface);
            const auto glyphWidth = draw.text_width(key, 2.16F*s);
            fitted(draw, x+13.F*s+std::max(3.F*s,(keyWidth-glyphWidth)*.5F),
                   y+34.F*s, keyWidth-6.F*s, key, 2.16F*s, style.text);
        }
        const auto verbX = x + (key.empty() ? 13.F*s : 23.F*s+keyWidth);
        fitted(draw, verbX, y+33.F*s, x+w-13.F*s-verbX, verb, 2.55F*s, style.text);
    }
    draw.text_style = old;
}

float HitMarker::opacity(std::uint64_t tick, std::optional<std::uint64_t> confirmed) const noexcept {
    if (!confirmed || *confirmed > tick)
        return 0.F;
    const auto age = tick - *confirmed;
    if (age < holdTicks)
        return 1.F;
    if (age - holdTicks >= fadeTicks)
        return 0.F;
    return 1.F - static_cast<float>(age - holdTicks) / static_cast<float>(fadeTicks);
}

void HitMarker::draw(DrawList &draw, Viewport viewport, float opacity, bool emphasized) const {
    if (!(opacity > 0.F) || !std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        viewport.width < 30.F || viewport.height < 30.F)
        return;
    const Vec3 center{viewport.width * .5F, viewport.height * .5F, 0.F};
    const float scale = std::clamp(viewport.height / 800.F, .85F, 2.F);
    auto fill = emphasized ? emphasizedInk : ink;
    fill.a *= opacity;
    const auto strokes = [&](float outline, Color color) {
        const auto quad = [&](Vec3 a, Vec3 b, Vec3 edgeA, Vec3 edgeB) {
            for (const auto point : {a+edgeA, b+edgeB, b-edgeB, a+edgeA, b-edgeB, a-edgeA})
                draw.vertices.push_back({center + point * scale, {0.F, 0.F, 1.F}, color});
        };
        for (const float x : {-1.F, 1.F}) {
            for (const float y : {-1.F, 1.F}) {
                const Vec3 axis{x, y, 0.F};
                const Vec3 across{y, -x, 0.F};
                const auto tip = axis * (emphasized ? 12.F : 9.F);
                quad(axis * (4.5F-outline), tip + axis * outline,
                     across * ((emphasized ? .85F : .63F)+outline), across * (.32F+outline));
                if (emphasized) // End caps distinguish a crit even without color.
                    quad(tip-across * (1.75F+outline), tip+across * (1.75F+outline),
                         axis * (.55F+outline), axis * (.55F+outline));
            }
        }
    };
    strokes(.55F, {.05F, .045F, .04F, .78F * opacity});
    strokes(0.F, fill);
}

std::optional<Vec3> project_world_anchor(const CameraView &camera, Viewport viewport,
                                         Vec3 anchor) noexcept {
    if (!finite(anchor) || !(viewport.width > 0.F && viewport.height > 0.F) ||
        !std::isfinite(viewport.width) || !std::isfinite(viewport.height) ||
        !(camera.fov_deg > 0.F && camera.fov_deg < 180.F))
        return {};
    // Match the perspective and +Y-up basis used for the rendered frame.
    const auto [forward, right, up] = camera.axes();
    const auto delta = anchor - camera.eye;
    const auto depth = dot(forward, delta);
    if (right == Vec3{} || !(depth >= .07F && depth <= camera.far_distance))
        return {};
    const float pixelsPerMetre = .5F * viewport.height /
        (depth * std::tan(camera.fov_deg * .00872664626F));
    const Vec3 point{viewport.width * .5F + dot(right, delta) * pixelsPerMetre,
                     viewport.height * .5F - dot(up, delta) * pixelsPerMetre,
                     depth};
    if (!finite(point) || point.x < 0.F || point.x > viewport.width ||
        point.y < 0.F || point.y > viewport.height)
        return {};
    return point;
}

std::optional<float> EntityBar::fraction(float current, float minimum, float maximum) noexcept {
    if (!std::isfinite(current) || !std::isfinite(minimum) || !std::isfinite(maximum) ||
        maximum <= minimum)
        return {};
    // Subtract in double: two finite float endpoints can have a span larger than FLT_MAX.
    const double fraction = (static_cast<double>(current) - minimum) /
                            (static_cast<double>(maximum) - minimum);
    return static_cast<float>(std::clamp(fraction, 0.0, 1.0));
}

namespace {

bool full_bar_in_view(Viewport viewport, Rect bounds) {
    return std::isfinite(viewport.width) && std::isfinite(viewport.height) &&
           bounds.x >= 2.F && bounds.y >= 2.F &&
           bounds.x + bounds.w <= viewport.width - 2.F &&
           bounds.y + bounds.h <= viewport.height - 2.F;
}

void compact_bar(DrawList &draw, Rect bounds, float fraction, Color fill, float border) {
    draw.rect(bounds.x, bounds.y, bounds.w, bounds.h, {.05F, .04F, .06F, .92F});
    const auto width = (bounds.w - 2.F * border) * fraction;
    if (width > 0.F)
        draw.rect(bounds.x + border, bounds.y + border, width, bounds.h - 2.F * border, fill);
}

void compact_caption(DrawList &draw, Rect bar, float scale, std::string_view caption) {
    if (caption.empty())
        return;
    const float textWidth = draw.text_width(caption, 1.F);
    if (!(textWidth > 0.F))
        return;
    const float t = std::min(1.18F * scale, bar.w / textWidth);
    const float x = bar.x + (bar.w - textWidth * t) * .5F;
    const float y = bar.y - 13.F * scale;
    draw.text(x + scale, y + scale, std::string(caption), t, {.05F, .04F, .06F, .91F});
    draw.text(x, y, std::string(caption), t, ink);
}

} // namespace

void EntityBar::draw(DrawList &draw, Viewport viewport, const EntityBarView &view) const {
    const auto level = fraction(view.current, view.minimum, view.maximum);
    if (!level || !finite(view.anchor))
        return;
    const float scale = std::clamp(viewport.height / 800.F, .80F, 1.6F);
    const float width = (thin ? (view.caption.empty() ? 60.F : 102.F) : 78.F) * scale;
    const Rect bar{view.anchor.x - width * .5F, view.anchor.y - 11.F * scale,
                   width, (thin ? 4.F : 7.F) * scale};
    const float labelHeight = view.caption.empty() ? 0.F : 13.F * scale;
    const float numberHeight = view.showValue ? 14.F * scale : 0.F;
    if (!full_bar_in_view(viewport, {bar.x, bar.y - labelHeight, bar.w, bar.h + labelHeight + numberHeight}))
        return;
    if (thin) {
        // An orthographic voxel sliver: muted translucent faces keep the
        // focus on the mob; the warm core reads through the glass front.
        const auto x=bar.x,y=bar.y,w=bar.w,h=bar.h,d=2.2F*scale;
        const auto quad=[&](Vec3 a,Vec3 b,Vec3 c,Vec3 e,Color color) {
            for (const auto point : {a,b,c,a,c,e})
                draw.vertices.push_back({point,{0.F,0.F,1.F},color});
        };
        const Color top{.60F,.72F,.76F,.32F}, side{.34F,.45F,.49F,.36F};
        quad({x,y,0.F},{x+d,y-d,0.F},{x+w+d,y-d,0.F},{x+w,y,0.F},top);
        quad({x+w,y,0.F},{x+w+d,y-d,0.F},{x+w+d,y+h-d,0.F},{x+w,y+h,0.F},side);
        draw.rect(x,y,w,h,{.095F,.14F,.17F,.66F});
        if (*level>0.F)
            draw.rect(x+.65F*scale,y+.52F*scale,(w-1.3F*scale)*(*level),h-1.04F*scale,
                      {fill.r,fill.g,fill.b,.78F});
    } else {
        compact_bar(draw,bar,*level,fill,scale);
    }
    compact_caption(draw, bar, scale, view.caption);
    if (!view.statuses.empty()) {
        constexpr std::size_t maxBadges = 3U;
        struct Badge { const TimedStatusView *view; float w, textScale; };
        std::array<Badge,maxBadges> badges{};
        std::size_t count=0;
        float total=0.F;
        const float gap=3.F*scale, height=14.F*scale;
        for (const auto &status : view.statuses) {
            if (status.name.empty() || !status.remaining || !status.duration || count==badges.size())
                continue;
            const auto measured=draw.text_width(status.name,1.F);
            if (!(measured>0.F))
                continue;
            const auto textScale=std::min(scale,80.F*scale/measured);
            const auto w=measured*textScale+12.F*scale;
            total+=w+(count ? gap : 0.F);
            badges[count++]={&status,w,textScale};
        }
        const auto y=bar.y-labelHeight-height-3.F*scale;
        if (count && full_bar_in_view(viewport,{view.anchor.x-total*.5F,y,total,height})) {
            auto x=view.anchor.x-total*.5F;
            for (std::size_t i=0;i<count;++i) {
                const auto [status,w,textScale]=badges[i];
                const auto remaining=static_cast<float>(std::min(status->remaining,status->duration)) /
                    static_cast<float>(status->duration);
                draw.rect(x,y,w,height,{.035F,.052F,.062F,.93F});
                draw.rect(x+3.F*scale,y+4.F*scale,2.F*scale,5.F*scale,status->fill);
                draw.text(x+8.F*scale,y+2.F*scale,std::string(status->name),textScale,ink);
                draw.rect(x,y+height-scale,w*remaining,scale,status->fill);
                x+=w+gap;
            }
        }
    }
    if (view.showValue) {
        char label[32]{};
        std::snprintf(label, sizeof(label), "%.0f / %.0f", std::ceil(double(view.current)),
                      std::ceil(double(view.maximum)));
        const auto size = 1.58F * scale;
        const auto x = bar.x + (bar.w - draw.text_width(label, size)) * .5F;
        const auto y = bar.y + bar.h + 2.F*scale;
        draw.text(x+scale,y+scale,label,size,{.04F,.04F,.04F,.98F});
        draw.text(x,y,label,size,ink);
    }
}

std::optional<FloatingNumberFrame> FloatingNumber::sample(float elapsed) noexcept {
    if (!(elapsed >= 0.F && elapsed < duration))
        return {};
    constexpr AnimationTrack<float> rise{0.F, 24.F, AnimationCurve::smooth};
    constexpr AnimationTrack<float> entry{.91F, 1.F, AnimationCurve::smooth};
    constexpr AnimationTrack<float> fade{1.F, 0.F, AnimationCurve::smooth};
    constexpr float fadeStart = .20F;
    return FloatingNumberFrame{rise.sample(elapsed / duration), entry.sample(elapsed / .11F),
                               fade.sample((elapsed - fadeStart) / (duration - fadeStart))};
}

void FloatingNumber::draw(DrawList &draw, Viewport viewport, Vec3 anchor, float value,
                          float elapsed) const {
    const auto frame = sample(elapsed);
    if (!frame || !finite(anchor) || !std::isfinite(value) ||
        !std::isfinite(viewport.width) || !std::isfinite(viewport.height))
        return;
    char label[24]{};
    // General format preserves fractional damage without adding .0 to whole values.
    std::snprintf(label, sizeof(label), "%.5g", static_cast<double>(value));
    const float uiScale = std::clamp(viewport.height / 800.F, .8F, 1.65F);
    const auto old = draw.text_style;
    draw.text_style = face;
    const float font = textScale * frame->scale * uiScale;
    const float width = draw.text_width(label, font);
    const float x = anchor.x - width * .5F;
    const float y = anchor.y - (frame->rise + 8.F) * uiScale;
    if (!full_bar_in_view(viewport, {x, y, width + uiScale, 24.F * uiScale})) {
        draw.text_style = old;
        return;
    }
    auto fill = ink;
    fill.a *= frame->opacity;
    auto stroke = outline;
    stroke.a *= frame->opacity;
    for (const Vec3 delta : {Vec3{-1,0,0}, Vec3{1,0,0}, Vec3{0,-1,0}, Vec3{0,1,0}})
        draw.text(x + delta.x*uiScale, y + delta.y*uiScale, label, font, stroke);
    draw.text(x, y, label, font, fill);
    draw.text_style = old;
}

std::optional<float> CastBar::progress(std::uint64_t tick, float subTick, std::uint64_t started,
                                       std::uint64_t completes) noexcept {
    if (completes <= started || tick < started || tick >= completes || !std::isfinite(subTick))
        return {};
    const double elapsed = static_cast<double>(tick - started) + std::clamp(subTick, 0.F, 1.F);
    return static_cast<float>(elapsed / static_cast<double>(completes - started));
}

void CastBar::draw(DrawList &draw, Viewport viewport, std::optional<float> progress,
                   std::string_view caption, std::optional<float> secondsRemaining) const {
    if (!progress || !std::isfinite(*progress))
        return;
    const float s = std::clamp(viewport.height / 800.F, .75F, 1.6F);
    const Rect bar{viewport.width*.5F-106.F*s, viewport.height*.64F, 212.F*s, 19.F*s};
    if (!full_bar_in_view(viewport, {bar.x-2.F*s, bar.y-2.F*s, bar.w+4.F*s, bar.h+4.F*s}))
        return;
    const auto old = draw.text_style;
    draw.text_style = face;
    const Color edge{.47F,.35F,.20F,1.F};
    const float radius = rounded ? bar.h * .5F : 0.F;
    hud_rounded_fill(draw, bar.x-2.F*s, bar.y-2.F*s, bar.w+4.F*s, bar.h+4.F*s,
                     rounded ? radius + 2.F*s : 0.F, surface);
    hud_rounded_fill(draw, bar.x, bar.y, bar.w, bar.h, radius, edge);
    hud_rounded_fill(draw, bar.x+s, bar.y+s, bar.w-2.F*s, bar.h-2.F*s, radius,
                     {.10F,.064F,.036F,.96F});
    const float width = (bar.w-4.F*s) * std::clamp(*progress, 0.F, 1.F);
    if (width > 0.F) {
        const float height = rounded ? std::min(width, bar.h-4.F*s) : bar.h-4.F*s;
        const float cap = rounded ? height * .5F : 0.F;
        const float y = rounded ? bar.y + (bar.h-height)*.5F : bar.y+2.F*s;
        hud_rounded_fill(draw, bar.x+2.F*s, y, width, height, cap, fill);
        hud_rounded_fill(draw, bar.x+2.F*s+cap, y, width-2.F*cap, 3.F*s, cap, {1.F,.74F,.29F,.92F});
        const auto shine = std::min(width, 1.6F*s);
        if (!rounded || width >= 2.F * cap + shine)
            hud_rounded_fill(draw, bar.x+2.F*s+width-shine-cap, y, shine, height, cap,
                             {1.F,.85F,.52F,.96F});
    }
    char time[24]{};
    if (secondsRemaining && std::isfinite(*secondsRemaining))
        std::snprintf(time, sizeof(time), "%.1f s",
                      static_cast<double>(std::clamp(*secondsRemaining,.06F,999.F)));
    const float textY = bar.y+1.F*s;
    const auto text = [&](float x, const std::string &label, float size) {
        draw.text(x+s, textY+s, label, size, {.08F,.035F,.018F,1.F});
        draw.text(x, textY, label, size, {1.F,.96F,.84F,1.F});
    };
    const float timeWidth = draw.text_width(time,1.64F*s);
    if (*time)
        text(bar.x+bar.w-7.F*s-timeWidth,time,1.64F*s);
    if (!caption.empty()) {
        const auto scale = std::min(1.92F*s,
            (bar.w-20.F*s-timeWidth)/std::max(1.F,draw.text_width(caption,1.F)));
        text(bar.x+7.F*s,std::string(caption),scale);
    }
    draw.text_style = old;
}

std::optional<ActivateAction> BagPanel::activate(const BagView &view, Press press) const {
    if (!press.focused || press.repeat || !view.item || !view.item->action)
        return {};
    return ActivateAction{*view.item->action};
}

std::optional<ActivateAction> BagPanel::click(Viewport viewport, const BagView &view,
                                              Vec3 pointer, PointerButton button, Press press) const {
    const auto card = bag_card(viewport);
    if (bag_row(card).contains(pointer) || (button == PointerButton::primary && bag_button(card).contains(pointer)))
        return activate(view, press);
    return {};
}

void BagPanel::draw(DrawList &draw, Viewport viewport, const BagView &view, std::optional<Vec3> pointer) const {
    const auto card = bag_card(viewport);
    if (card.w <= 40.F || card.h <= 0.F)
        return;
    const auto x = card.x + 20.F;
    const auto w = card.w - 40.F;
    const float scale = card.h / 224.F;
    const auto y = [&](float offset) { return card.y + offset * scale; };
    hud_card(draw, card.x, card.y, card.w, card.h);
    draw_icon(draw, UiIcon::bag, x, y(14.F), 26.F * scale);
    fitted(draw, x + 34.F, y(18.F), w - 34.F, "Bag", 2.32F * scale);
    if (view.meter) {
        const auto &meter = *view.meter;
        draw_value_bar(draw, x, y(52.F), w, meter.label, meter.amount,
                       meter.current, meter.maximum, meter.fill);
    }
    const auto row = bag_row(card);
    const bool hovered = pointer && view.item && view.item->action && row.contains(*pointer);
    draw.rect(row.x, row.y, row.w, row.h, hovered ? panelAction : panelInset);
    if (view.item) {
        fitted(draw, x + 10.F, y(94.F), w - 20.F, view.item->name, 2.04F * scale);
        fitted(draw, x + 10.F, y(113.F), w - 20.F, view.item->detail, 1.62F * scale, muted);
        if (view.item->action) {
            const auto button = bag_button(card);
            draw.rect(button.x, button.y, button.w, button.h, panelAction);
            fitted(draw, x + 10.F, y(153.F), w - 20.F, view.useHint, 1.86F * scale);
        }
    } else {
        fitted(draw, x + 10.F, y(97.F), w - 20.F, "Empty", 1.82F * scale);
        fitted(draw, x, y(153.F), w, view.emptyHint, 1.35F * scale, muted);
    }
    fitted(draw, x, y(195.F), w, view.closeHint, 1.32F * scale, muted);
}

std::array<Vec3, 3> map_arrow(Vec3 point, Vec3 direction, float size) {
    const Vec3 forward = normalized(Vec3{direction.x, direction.y, 0});
    const Vec3 side{-forward.y, forward.x, 0};
    return {point + forward * size, point - forward * (.65F * size) + side * (.63F * size),
            point - forward * (.65F * size) - side * (.63F * size)};
}

void MapPanel::draw(DrawList &draw, Viewport viewport, const MapView &view) const {
    const auto n = view.tilesPerSide;
    if (n == 0 || n > 128 || view.tiles.size() != n * n || !finite(view.player) ||
        !std::isfinite(view.metresAcross) || view.metresAcross <= 0.F ||
        viewport.width < 120.F || viewport.height < 160.F)
        return;
    const float side = std::max(68.F, std::min({viewport.width - 60.F, viewport.height - 126.F, 540.F}));
    const float x = (viewport.width - side) * .5F;
    const float y = (viewport.height - side) * .5F + 8.F;
    hud_card(draw, x - 16.F, y - 40.F, side + 32.F, side + 74.F);
    draw_icon(draw, UiIcon::map, x, y - 31.F, 24.F);
    draw.text(x + 32.F, y - 29.F, "Map", 2.2F, ink);
    draw.text(x + side - draw.text_width("N ^", 1.55F), y - 23.F, "N ^", 1.55F, ink);
    const float block = side / static_cast<float>(n);
    for (std::size_t tz = 0; tz < n; ++tz) {
        for (std::size_t tx = 0; tx < n; ++tx) {
            const auto &tile = view.tiles[tz * n + tx];
            const auto rise = view.tiles[tz * n + (tx > 0 ? tx - 1 : tx)].elevation -
                              view.tiles[(tz > 0 ? tz - 1 : tz) * n + tx].elevation;
            const float light = std::clamp(1.F + rise * .023F, .64F, 1.27F);
            draw.rect(x + static_cast<float>(tx) * block, y + static_cast<float>(tz) * block, block, block,
                      {std::min(1.F, tile.color.r * light), std::min(1.F, tile.color.g * light),
                       std::min(1.F, tile.color.b * light), 1.F});
        }
    }
    const Vec3 point{x + std::clamp(view.player.x, 0.F, 1.F) * side,
                     y + std::clamp(view.player.y, 0.F, 1.F) * side, 0};
    std::vector<Rect> occupied{{point.x - 13.F, point.y - 13.F, 26.F, 26.F}};
    for (const auto &marker : view.markers) {
        const auto m = marker.position;
        if (!finite(m) || m.x <= 0.F || m.y <= 0.F || m.x >= 1.F || m.y >= 1.F)
            continue;
        const float locationX = x + m.x * side, locationY = y + m.y * side;
        draw.rect(locationX - 2.F, locationY - 2.F, 4.F, 4.F, ink);
        constexpr float scale = 1.25F;
        const float iconWidth = marker.icon ? 16.F : 0.F;
        const float width = draw.text_width(marker.label, scale) + 8.F + iconWidth;
        if (width > side)
            continue;
        const float left = std::clamp(locationX + 5.F, x, x + side - width);
        for (const float top : {locationY - 19.F, locationY + 5.F}) {
            if (top < y || top + 15.F > y + side ||
                std::ranges::any_of(occupied, [&](const auto &r) {
                    return left < r.x + r.w && left + width > r.x && top < r.y + r.h && top + 15.F > r.y;
                }))
                continue;
            occupied.push_back({left, top, width, 15.F});
            draw.rect(left, top, width, 15.F, panelBackground);
            if (marker.icon)
                draw_icon(draw, *marker.icon, left + 4.F, top + 1.F, 13.F);
            draw.text(left + 4.F + iconWidth, top + 2.F, std::string(marker.label), scale, ink);
            break;
        }
    }
    draw.rect(point.x - 3.F, point.y - 3.F, 6.F, 6.F, {.06F, .10F, .13F, 1.F});
    for (const auto vertex : map_arrow(point, view.facing, 11.F))
        draw.vertices.push_back({vertex, {0, 0, 1}, {.06F, .10F, .13F, 1.F}});
    for (const auto vertex : map_arrow(point, view.facing, 8.F))
        draw.vertices.push_back({vertex, {0, 0, 1}, {.99F, .84F, .39F, 1.F}});

    const float length = side * .25F;
    draw.rect(x, y + side + 11.F, length, 2.F, muted);
    draw.rect(x, y + side + 7.F, 1.F, 6.F, muted);
    draw.rect(x + length - 1.F, y + side + 7.F, 1.F, 6.F, muted);
    const auto scale = std::to_string(std::lround(view.metresAcross * .25F)) + " m";
    fitted(draw, x, y + side + 17.F, side * .28F, scale, 1.3F);
    const float hintWidth = std::min(side * .70F, draw.text_width(view.closeHint, 1.3F));
    fitted(draw, x + side - hintWidth, y + side + 17.F, hintWidth, view.closeHint, 1.3F, muted);
}

bool ActionBar::set_order(std::span<const std::size_t> order) {
    if (order.size()!=count_) return false;
    std::array<bool,maxSlots> seen{};
    for (auto id:order) {
        if (id>=count_ || seen[id]) return false;
        seen[id]=true;
    }
    std::copy(order.begin(),order.end(),order_.begin());
    return true;
}

ActionBar::ActionBar(std::size_t count) : count_(count) {
    for (std::size_t i=0;i<maxSlots;++i) order_[i]=i;
    if (count == 0 || count > maxSlots)
        throw std::invalid_argument("Action bar slot count must be between 1 and 16");
}

void ActionBar::move_selection(int step, Press press, std::span<const ActionSlotView> slots) {
    if (!press.focused || press.repeat || step == 0)
        return;
    const auto count = static_cast<int>(count_);
    const int distance = step % count;
    if (distance == 0)
        return;
    const int direction = distance > 0 ? 1 : -1;
    int remaining = std::abs(distance);
    auto index = static_cast<int>(selected_);
    if (!slots.empty())
        index=static_cast<int>(std::find(order_.begin(),order_.end(),selected_)-order_.begin());
    // Wheel selection never executes an invoke-only action.
    const auto maxHops = count * remaining;
    for (int hops = 0; hops < maxHops && remaining > 0;) {
        index = (index + direction + count) % count;
        const auto slot = slots.empty() ? static_cast<std::size_t>(index) : order_[static_cast<std::size_t>(index)];
        if (slot >= slots.size() || !slots[slot].invokeOnly) {
            selected_ = slot;
            --remaining;
        }
        ++hops;
    }
}

std::optional<ActivateAction> ActionBar::activate(std::span<const ActionSlotView> slots,
                                                 std::size_t slot, Press press) {
    if (!press.focused || press.repeat || slot >= count_)
        return {};
    slot=order_[slot];
    if (slot >= slots.size() || !slots[slot].invokeOnly)
        selected_ = slot;
    if (slot >= slots.size() || !slots[slot].action)
        return {};
    return ActivateAction{*slots[slot].action};
}

std::optional<ActivateAction> ActionBar::click(Viewport viewport, std::span<const ActionSlotView> slots,
                                               Vec3 pointer, float bottomInset, Press press) {
    const auto layout = action_bar_layout(viewport, count_, bottomInset);
    if (layout.w == 0.F)
        return {};
    for (std::size_t i = 0; i < count_; ++i) {
        const Rect slot{layout.x + static_cast<float>(i) * (layout.w + barGap), layout.y, layout.w, layout.h};
        if (slot.contains(pointer))
            return activate(slots, i, press);
    }
    return {};
}

float ActionBar::side_clearance(Viewport viewport) const noexcept {
    const auto layout = action_bar_layout(viewport, count_, 14.F);
    return layout.w > 0.F ? layout.x - barBorder : viewport.width * .5F;
}

std::optional<float> ActionBar::top(Viewport viewport, float bottomInset) const noexcept {
    const auto layout = action_bar_layout(viewport, count_, bottomInset);
    if (layout.w <= 0.F)
        return {};
    return layout.y - barBorder;
}

void ActionBar::draw(DrawList &draw, Viewport viewport, std::span<const ActionSlotView> slots,
                     float bottomInset, bool glass) const {
    const auto layout = action_bar_layout(viewport, count_, bottomInset);
    if (layout.w == 0.F)
        return;
    const float width = layout.w * static_cast<float>(count_) + barGap * static_cast<float>(count_ - 1U);
    const auto card = glass ? glass_card : hud_card;
    card(draw, layout.x - barBorder, layout.y - barBorder, width + 2.F * barBorder,
         layout.h + 2.F * barBorder);
    for (std::size_t i = 0; i < count_; ++i) {
        const auto id=order_[i];
        const auto slot = id < slots.size() ? slots[id] : ActionSlotView{};
        const float left = layout.x + static_cast<float>(i) * (layout.w + barGap);
        if (id == selected_)
            hud_rounded_fill(draw, left - 1.F, layout.y - 1.F, layout.w + 2.F, layout.h + 2.F,
                             4.F, ui_neutral(.82F, .9F));
        hud_rounded_fill(draw, left, layout.y, layout.w, layout.h, 3.F,
                         glass ? ui_neutral(.92F, .16F) : slot.action ? panelAction : panelInset);
        if (slot.cooldownRemaining && std::isfinite(*slot.cooldownRemaining))
            draw.rect(left + 3.F, layout.y + layout.h - 3.F,
                (layout.w - 6.F) * std::clamp(*slot.cooldownRemaining, 0.F, 1.F), 2.F, ui_neutral(.70F, .75F));
        if (slot.active)
            draw.rect(left + layout.w - 10.F, layout.y + 7.F, 4.F, 4.F, {.77F,.66F,.92F,1.F});
        const Color text = glass && id == selected_ ? ui_neutral(.08F, 1.F) : ink;
        const auto key = i < slots.size() ? slots[i].keyLabel : slot.keyLabel;
        const auto label = [&](float y, std::string_view value, float size, Color color) {
            if (glass && id != selected_)
                fitted(draw, left + 6.F, y + .8F, layout.w - 12.F, value, size, ui_neutral(0, .8F));
            fitted(draw, left + 6.F, y, layout.w - 12.F, value, size, color);
        };
        label(layout.y + 3.F, key, 1.70F, id == selected_ || glass ? text : ui_neutral(.74F, 1.F));
        label(layout.y + 21.F, slot.name, 1.62F, text);
    }
}

std::optional<float> HeldItemPanel::draw(DrawList &draw, Viewport viewport, HeldItemPanelArea area,
                                         std::string_view itemName,
                                         std::span<const HeldItemStat> rows) const {
    if (itemName.empty() || rows.empty() || !std::isfinite(area.bottomLimit) ||
        !std::isfinite(area.width) || area.width < 120.F)
        return {};
    constexpr float pad = 11.F, header = 30.F, line = 20.F, extraMeter = 8.F;
    rows = rows.first(std::min(rows.size(), maxRows));
    std::array<std::optional<float>, maxRows> meters{};
    float height = header + pad + line * static_cast<float>(rows.size());
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (const auto range = rows[i].range) {
            meters[i] = EntityBar::fraction(range->current, range->minimum, range->maximum);
            if (meters[i])
                height += extraMeter;
        }
    }
    const Rect card{viewport.width - area.rightInset - area.width, area.top, area.width, height};
    if (!full_bar_in_view(viewport, card) || card.y + card.h > area.bottomLimit)
        return {};

    const auto previous = draw.text_style;
    draw.text_style = face;
    hud_card(draw, card.x, card.y, card.w, card.h);
    const float x = card.x + pad, content = card.w - 2.F * pad;
    fitted(draw, x, card.y + 9.F, content, itemName, 2.05F, title);
    draw.rect(x, card.y + 25.F, content, 1.F, panelBorder);
    float y = card.y + header;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto &row = rows[i];
        constexpr float columnGap = 7.F;
        const float valueWidth = draw.text_width(row.value, 1.74F);
        const float reserved = std::min(valueWidth, content * .58F);
        fitted(draw, x, y + 2.F, content - reserved - columnGap, row.label, 1.57F, label);
        fitted(draw, x + content - reserved, y + 1.F, reserved, row.value, 1.74F, value);
        if (const auto fraction = meters[i]) {
            draw.rect(x, y + 19.F, content, 4.F, panelInset);
            if (*fraction > 0.F)
                draw.rect(x, y + 19.F, content * *fraction, 4.F, meter);
            y += extraMeter;
        }
        y += line;
    }
    draw.text_style = previous;
    return card.y + card.h;
}

std::optional<Vec3> AbilityBadge::beside_action_bar(Viewport viewport, const ActionBar &bar,
                                                     float bottomInset) noexcept {
    if (!std::isfinite(viewport.width) || !std::isfinite(viewport.height) || !std::isfinite(bottomInset))
        return {};
    const auto layout = action_bar_layout(viewport, bar.slot_count(), bottomInset);
    if (layout.w <= 0.F)
        return {};
    const auto count = static_cast<float>(bar.slot_count());
    const auto right = layout.x + layout.w * count + barGap * (count - 1.F) + barBorder;
    constexpr float gap = 8.F;
    const Vec3 beside{right + gap, layout.y + (layout.h - height) * .5F, 0.F};
    if (full_bar_in_view(viewport, {beside.x, beside.y, width, height}))
        return beside;
    // The full hotbar spans compact viewports. Dock above its outside edge
    // instead of covering a slot or shrinking the shortcut into unreadability.
    const Vec3 above{std::clamp(right - width, 2.F, std::max(2.F, viewport.width-width-2.F)),
                     layout.y - barBorder - gap - height, 0.F};
    if (full_bar_in_view(viewport, {above.x, above.y, width, height}))
        return above;
    return {};
}

bool AbilityBadge::contains(Viewport viewport, std::optional<Vec3> origin, Vec3 pointer) noexcept {
    if (!origin || !finite(*origin) || !finite(pointer))
        return false;
    const Rect bounds{origin->x, origin->y, width, height};
    return full_bar_in_view(viewport, bounds) && bounds.contains(pointer);
}

void AbilityBadge::draw(DrawList &draw, Viewport viewport, std::optional<Vec3> origin,
                        const AbilityBadgeView &view, std::optional<Vec3> pointer) const {
    if (!origin || !finite(*origin) || view.name.empty() || view.keyLabel.empty())
        return;
    const Rect bounds{origin->x, origin->y, width, height};
    if (!full_bar_in_view(viewport, bounds))
        return;
    const bool hovered = pointer && contains(viewport, origin, *pointer);
    const auto old = draw.text_style;
    draw.text_style = face;
    if (view.active || hovered)
        hud_rounded_fill(draw, bounds.x - 1.F, bounds.y - 1.F, width + 2.F, height + 2.F, 7.F,
                         view.active ? activeInk : ui_neutral(.77F, .88F));
    hud_card(draw, bounds.x, bounds.y, width, height);
    draw_icon(draw, view.icon, bounds.x + 11.F, bounds.y + 5.F, 24.F);
    if (view.insufficientResource && !view.active)
        draw.rect(bounds.x + 10.F, bounds.y + 4.F, 26.F, 26.F, ui_neutral(.08F, .58F));
    if (view.cooldownRemaining && std::isfinite(*view.cooldownRemaining)) {
        const float progress = std::clamp(*view.cooldownRemaining, 0.F, 1.F);
        if (progress > 0.F) {
            draw.rect(bounds.x + 6.F, bounds.y + 32.F, width - 12.F, 2.F, panelInset);
            draw.rect(bounds.x + 6.F, bounds.y + 32.F, (width - 12.F) * progress, 2.F,
                      view.active ? activeInk : ui_neutral(.69F, .90F));
        }
    }
    const auto keyWidth = std::max(1.F, draw.text_width(view.keyLabel, 1.F));
    const float keyScale = std::min(1.62F, (width - 10.F) / keyWidth);
    fitted(draw, bounds.x + (width - keyWidth * keyScale) * .5F, bounds.y + 36.F,
           width - 10.F, view.keyLabel, keyScale, ui_neutral(.91F, 1.F));

    if (hovered && viewport.width >= 130.F) {
        constexpr float margin = 8.F, pad = 11.F, lineHeight = 18.F, bodyScale = 1.63F;
        const float cardWidth = std::min(258.F, viewport.width - 2.F * margin);
        const float textWidth = cardWidth - 2.F * pad;
        std::array<std::string_view, 4> lines{};
        std::size_t count = 0;
        auto text = view.detail;
        // Descriptions wrap at word boundaries; the card is bounded even
        // when authored text cannot fit. Its title is always drawn first.
        while (!text.empty() && count < lines.size()) {
            const auto first = text.find_first_not_of(" \t\n");
            if (first == std::string_view::npos)
                break;
            text.remove_prefix(first);
            std::size_t end = 0;
            auto next = text.find_first_of(" \n");
            while (next != std::string_view::npos && text[next] != '\n' &&
                   draw.text_width(text.substr(0, next), bodyScale) <= textWidth) {
                end = next;
                next = text.find_first_of(" \n", next + 1);
            }
            if (next == std::string_view::npos && draw.text_width(text, bodyScale) <= textWidth)
                end = text.size();
            if (end == 0)
                end = text.find_first_of(" \n"); // A single long word may be fitted.
            lines[count++] = text.substr(0, end);
            text.remove_prefix(std::min(end, text.size()));
        }
        const float cardHeight = 32.F + lineHeight * static_cast<float>(count);
        const float cardX = std::clamp(bounds.x + width * .5F - cardWidth * .5F,
                                       margin, viewport.width - margin - cardWidth);
        const float above = bounds.y - margin - cardHeight;
        const float below = bounds.y + height + margin;
        const float cardY = above >= margin ? above : below;
        if (cardY + cardHeight <= viewport.height - margin) {
            hud_card(draw, cardX, cardY, cardWidth, cardHeight);
            fitted(draw, cardX + pad, cardY + 7.F, textWidth, view.name, 2.02F, ui_neutral(.97F, 1.F));
            for (std::size_t line = 0; line < count; ++line)
                fitted(draw, cardX + pad, cardY + 29.F + lineHeight * static_cast<float>(line),
                       textWidth, lines[line], bodyScale, ui_neutral(.83F, 1.F));
        }
    }
    draw.text_style = old;
}

void ExperienceBar::draw_below(DrawList &draw, Viewport viewport, const ActionBar &bar,
                               float bottomInset, const ExperienceBarView &experience) const {
    const auto layout = action_bar_layout(viewport, bar.slot_count(), bottomInset);
    const float y = layout.y + layout.h + barBorder + 3.F;
    const auto ratio = EntityBar::fraction(experience.current, experience.minimum, experience.next);
    if (layout.w == 0.F || !ratio || y + 28.F > viewport.height)
        return;
    const auto count = static_cast<float>(bar.slot_count());
    const float width = layout.w * count + barGap * (count - 1.F);
    hud_card(draw, layout.x - barBorder, y, width + 2.F * barBorder, 28.F);
    hud_meter(draw, layout.x, y + 4.F, width, 4.F, *ratio, ui_neutral(.29F, .92F), fill, rounded);
    char label[100]{};
    std::snprintf(label, sizeof(label), "LEVEL %u   |   %.0f / %.0f XP", experience.level,
                  static_cast<double>(experience.current), static_cast<double>(experience.next));
    const auto previous = draw.text_style;
    draw.text_style = DrawList::TextStyle::modern;
    fitted(draw, layout.x+5.F, y+11.F, width-10.F, label, 1.55F);
    draw.text_style = previous;
}

} // namespace birch::ui
