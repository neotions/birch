#pragma once
#include "birch/world_scene.hpp"

namespace brook_cats {
using birch::Color;
using birch::SceneBox;
constexpr auto cat_model(Color eyes) {
    constexpr Color coat{.048F, .055F, .064F, 1.F};
    constexpr Color face{.068F, .072F, .081F, 1.F};
    constexpr Color pupil{.012F, .014F, .018F, 1.F};
    return std::array{
        SceneBox{{0, .228F, -.035F}, {.236F, .180F, .401F}, coat},
        SceneBox{{0, .239F, .144F}, {.177F, .158F, .174F}, coat},
        SceneBox{{0, .328F, .230F}, {.209F, .166F, .194F}, face},
        SceneBox{{0, .279F, .314F}, {.116F, .061F, .070F}, coat},
        SceneBox{{0, .294F, .351F}, {.039F, .025F, .016F}, pupil},
        SceneBox{{-.071F, .433F, .214F}, {.063F, .078F, .060F}, coat},
        SceneBox{{.071F, .433F, .214F}, {.063F, .078F, .060F}, coat},
        SceneBox{{-.080F, .482F, .217F}, {.038F, .035F, .046F}, face},
        SceneBox{{.080F, .482F, .217F}, {.038F, .035F, .046F}, face},
        SceneBox{{-.057F, .346F, .328F}, {.057F, .048F, .018F}, eyes},
        SceneBox{{.057F, .346F, .328F}, {.057F, .048F, .018F}, eyes},
        SceneBox{{-.057F, .347F, .339F}, {.016F, .036F, .010F}, pupil},
        SceneBox{{.057F, .347F, .339F}, {.016F, .036F, .010F}, pupil},
        SceneBox{{-.073F, .077F, .100F}, {.052F, .154F, .072F}, coat, 1},
        SceneBox{{.073F, .077F, .100F}, {.052F, .154F, .072F}, coat, -1},
        SceneBox{{-.073F, .077F, -.149F}, {.061F, .154F, .075F}, coat, -1},
        SceneBox{{.073F, .077F, -.149F}, {.061F, .154F, .075F}, coat, 1},
        SceneBox{{0, .272F, -.255F}, {.066F, .065F, .113F}, coat},
        SceneBox{{0, .323F, -.326F}, {.061F, .111F, .072F}, coat},
        SceneBox{{0, .402F, -.354F}, {.056F, .090F, .058F}, face},
    };
}
inline constexpr auto kEchoModel = cat_model({1.F, .45F, .075F, 1.F});
inline constexpr auto kPixelModel = cat_model({.44F, .88F, .19F, 1.F});
}
