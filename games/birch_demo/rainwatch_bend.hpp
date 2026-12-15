#pragma once

#include "birch/world_scene.hpp"

namespace birch_demo {

inline constexpr birch::WeatherProfile rainwatchWeather{
    .periodSeconds = 240,
    .cloudPhases = {12, 40, 146, 205},
    .bankCoverage = {.26F, .60F, .18F},
    .direction = {1, 0, 0},
    .cloudSpeed = 10,
    .frontSpeed = 3,
    .frontOrigin = -48,
    .rise = 8,
    .hold = 36,
    .fade = 12,
    .horizon = {.30F, .38F, .42F},
    .zenith = {.16F, .21F, .27F},
    .keyGain = .2F,
    .ambientGain = .83F,
    .diskGain = .04F,
    // The lookout faces west. Wind aloft crosses the view while the shower
    // still travels east from the far bank to the deck.
    .cloudDirection = birch::Vec3{.28F, 0, -.96F},
    .cloudDistance = 3200.F};

inline constexpr std::array rainwatchTrail{
    birch::Vec3{252, 30, 165}, birch::Vec3{248, 29, 136}, birch::Vec3{232, 25, 124},
    birch::Vec3{222, 21, 108}, birch::Vec3{204, 17, 122}, birch::Vec3{207, 12, 152},
    birch::Vec3{192, 12, 165}, birch::Vec3{209, 12, 178}, birch::Vec3{202, 13, 201},
    birch::Vec3{216, 15, 222}, birch::Vec3{239, 20, 211}, birch::Vec3{257, 25, 192},
    birch::Vec3{264, 30, 165}, birch::Vec3{252, 30, 165}};

std::shared_ptr<const birch::WorldSceneProvider> rainwatch_bend();

} // namespace birch_demo
