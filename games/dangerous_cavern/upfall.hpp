#pragma once

#include "birch/camera_sequence.hpp"
#include "birch/render.hpp"
#include "knockwater_layout.hpp"

namespace dangerous_cavern::upfall {
enum class Crossing { none, dimension, credits, returnBank };

inline constexpr Crossing route(bool dungeonTest, bool ownsMatter) {
    return dungeonTest || ownsMatter ? Crossing::dimension : Crossing::none;
}

// Sample the simulated motor each fixed tick. The last step below the
// surface is one voxel deep. A swim stroke can't lift feet over the lip.
struct Jump {
    birch::Vec3 previous{};
    bool grounded{}, launched{};

    bool step(birch::Vec3 feet, bool onGround, bool open) {
        const auto from = previous;
        const bool takeoff = grounded && !onGround && feet.y > from.y + .018F;
        previous = feet;
        grounded = onGround;
        if (!open || onGround || birch::lengthSquared(feet - from) > .25F) {
            launched = false;
            return false;
        }
        launched |= takeoff;
        constexpr auto portal = knockwater::portal;
        constexpr float lip = portal.x + 1.64F;
        if (!launched || from.x >= lip || feet.x < lip)
            return false;
        launched = false;
        const auto point = from + (feet - from) * ((lip - from.x) / (feet.x - from.x));
        return std::abs(point.z - portal.z) < 2.1F && point.y >= portal.y - .04F &&
               point.y < portal.y + 5.F;
    }
};

inline birch::CameraPose credits_pose() {
    return {knockwater::portal + birch::Vec3{-6, 1.4F, 1},
            birch::normalized(birch::Vec3{8, 2, -1})};
}

inline void credits(birch::DrawList &ui, float w, float h) {
    ui.text_style = birch::DrawList::TextStyle::modern;
    ui.rect(0, 0, w, h, {.017F, .019F, .055F, .81F});
    const float s = std::min(w / 1024.F, h / 640.F);
    const auto line = [&](float y, std::string_view copy, float scale, birch::Color tint) {
        ui.text((w - ui.text_width(copy, s * scale)) * .5F, h * .5F + y * s, std::string(copy),
                s * scale, tint);
    };
    for (int i = -2; i <= 2; ++i)
        ui.rect(w * .5F + (i * 22 - 3) * s, h * .5F + (-155 + 4 * i * i) * s, 6 * s, 6 * s,
                {.83F, .65F, 1, 1});
    line(-96, "Dangerous Cavern", 4.4F, {1, .93F, .81F, 1});
    line(-13, "A game by Birch Labs", 2.F, {.85F, .86F, .98F, 1});
    line(26, "Built with Birch", 1.6F, {.7F, .73F, .84F, 1});
    line(120, "Thank you for playing", 2.F, {1, .81F, .55F, 1});
    line(174, "Returning to Birch Brook", 1.44F, {.75F, .8F, .88F, 1});
}
} // namespace dangerous_cavern::upfall
