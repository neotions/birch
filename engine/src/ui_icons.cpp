#include "birch/ui_icons.hpp"

#include <array>

namespace birch::ui {

namespace icon_detail {
struct IconSegment { float ax, ay, bx, by; };
#include "lucide_paths.inl"

inline constexpr IconSegment target[]{
    {8,2,16,2},{16,2,22,8},{22,8,22,16},{22,16,16,22},
    {16,22,8,22},{8,22,2,16},{2,16,2,8},{2,8,8,2},
    {10,7,14,7},{14,7,17,10},{17,10,17,14},{17,14,14,17},
    {14,17,10,17},{10,17,7,14},{7,14,7,10},{7,10,10,7},
    {11.5F,12,12.5F,12}
};

inline std::span<const IconSegment> strokes(UiIcon icon) {
    switch (icon) {
    case UiIcon::map: return map;
    case UiIcon::bag: return backpack;
    case UiIcon::leap: return arrow_up;
    case UiIcon::breath: return waves;
    case UiIcon::overlap: return layers_2;
    case UiIcon::shield: return shield;
    case UiIcon::flame: return flame;
    case UiIcon::sword: return sword;
    case UiIcon::target: return target;
    case UiIcon::packageOpen: return package_open;
    case UiIcon::chart: return chart_no_axes_column;
    case UiIcon::scroll: return scroll_text;
    }
    return {};
}
} // namespace icon_detail

void draw_icon(DrawList &ui, UiIcon icon, float x, float y, float size) {
    if (size <= 0.F)
        return;
    constexpr Color ink{.95F, .95F, .92F, 1.F};
    constexpr Vec3 normal{0, 0, 1};
    constexpr std::array circle{
        Vec3{1, 0, 0}, Vec3{.7071F, .7071F, 0}, Vec3{0, 1, 0}, Vec3{-.7071F, .7071F, 0},
        Vec3{-1, 0, 0}, Vec3{-.7071F, -.7071F, 0}, Vec3{0, -1, 0}, Vec3{.7071F, -.7071F, 0},
    };
    const float scale = size / 24.F;
    const auto triangle = [&](Vec3 a, Vec3 b, Vec3 c) {
        ui.vertices.push_back({a, normal, ink});
        ui.vertices.push_back({b, normal, ink});
        ui.vertices.push_back({c, normal, ink});
    };
    const auto round = [&](Vec3 center) {
        for (std::size_t i = 0; i < circle.size(); ++i)
            triangle(center, center + circle[i] * scale,
                     center + circle[(i + 1) % circle.size()] * scale);
    };
    for (const auto stroke : icon_detail::strokes(icon)) {
        const Vec3 a{x + stroke.ax * scale, y + stroke.ay * scale, 0};
        const Vec3 b{x + stroke.bx * scale, y + stroke.by * scale, 0};
        const auto direction = normalized(b - a);
        const Vec3 edge{direction.y * scale, -direction.x * scale, 0};
        triangle(a + edge, b + edge, b - edge);
        triangle(a + edge, b - edge, a - edge);
        round(a);
        round(b);
    }
}

} // namespace birch::ui
