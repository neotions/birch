#pragma once

#include "player_panels.hpp"

#include <chrono>
#include <thread>

namespace birch::app {

inline constexpr std::array<std::string_view, 10> laboratoryShots{
    "hall", "leap", "breath", "dive", "overlap", "map", "bag", "jump-lane", "basin", "shovel",
};

struct LaboratoryShot {
    float yaw{}, pitch{};
    PlayerPanel panel{PlayerPanel::closed};
};

inline LaboratoryShot stage_laboratory_shot(WorldPlay &play, std::string_view shot) {
    const auto feet = [](float x, float z) { return Vec3{x, 12.F, z} * kWorldVoxelSize; };
    const auto visit = [&](Vec3 position) {
        play.teleport(position);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (!play.ready()) {
            if (std::chrono::steady_clock::now() >= deadline)
                throw std::runtime_error("Laboratory screenshot terrain did not become ready");
            play.pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    const auto advance = [&](MotorInput input, int limit, const auto &reached) {
        for (int tick = 0; tick < limit; ++tick) {
            play.tick(input);
            if (reached())
                return;
        }
        throw std::runtime_error("Could not stage Laboratory screenshot " + std::string(shot));
    };
    const auto pads = play.definition().laboratory_stations();
    const auto pad = [&](std::string_view effect) {
        const auto result = std::ranges::find(pads, effect, &LabStation::effect);
        if (result == pads.end())
            throw std::runtime_error("Missing Laboratory screenshot station");
        return result->position;
    };

    if (shot == "hall")
        return {-.06F, .08F};
    if (shot == "map")
        return {-.06F, .08F, PlayerPanel::map};
    if (shot == "jump-lane") {
        visit(feet(39.5F, 28.F));
        return {-.04F, .18F};
    }
    if (shot == "basin") {
        visit(feet(88.F, 27.F));
        return {.07F, .21F};
    }
    if (shot == "leap") {
        visit(pad("lab_leap"));
        play.tick({});
        visit(feet(198.F, 35.F));
        const auto actor = play.lab_actor_handle().value();
        advance({}, 720, [&] {
            const auto point = play.entities().get(actor)->position;
            return point.z > 53.F * kWorldVoxelSize && point.y > 6.F;
        });
        play.pump();
        return {.30F, -.05F};
    }
    if (shot == "breath" || shot == "dive") {
        visit(pad("lab_breath"));
        play.tick({});
        if (shot == "dive") {
            advance({{1, 0, 0}}, 720, [&] { return play.position().x > 64.F; });
            advance({{}, false, false, -1.F}, 360, [&] {
                return play.camera_underwater() && play.breath_ticks() < 19 * kWorldTicksPerSecond;
            });
            return {1.45F, .04F};
        }
        visit(feet(163.F, 103.F));
        play.tick({});
        return {1.10F, .19F};
    }
    if (shot == "overlap") {
        const auto start = pad("lab_pace");
        visit(start);
        play.tick({});
        advance({{1, 0, 0}}, 240, [&] { return play.player_effects().size() == 2; });
        visit(feet(158.F, 171.F));
        play.tick({});
        return {.75F, .24F};
    }

    if (shot == "shovel") {
        // Equip the real shovel at a fixed cave approach; the normal frame will
        // draw it through the same foreground layer as during player input.
        visit(Vec3{68.5F, 12.1F, 38.5F} * kWorldVoxelSize);
        const auto spawns = play.definition().item_placements();
        const auto pickup = std::ranges::find(spawns, "shovel", &SceneItemPlacement::itemId);
        if (pickup == spawns.end())
            throw std::runtime_error("No shovel for the Laboratory screenshot");
        const auto aim = pickup->position + Vec3{0, .12F, 0} - play.eye();
        play.tick({}, aim);
        if (!play.equipped_terrain_tool())
            throw std::runtime_error("Could not equip shovel for the Laboratory screenshot");
        return {0.F, .13F};
    }

    // The bag shows the real result of the existing aim/pickup action.
    visit({24.F, 4.F, 8.55F});
    const auto figures = play.figures();
    const auto item = std::ranges::find_if(figures, [](const auto &figure) { return figure.pickup; });
    if (item == figures.end())
        throw std::runtime_error("No visible item for the Laboratory bag screenshot");
    const auto target = (item->bounds.min + item->bounds.max) * .5F;
    const auto aim = target - play.eye();
    play.tick({}, aim);
    if (!play.held_item_definition())
        throw std::runtime_error("Could not pick up item for the Laboratory bag screenshot");
    return {std::atan2(aim.x, aim.z), -.08F, PlayerPanel::bag};
}

} // namespace birch::app
