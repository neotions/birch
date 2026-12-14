#include "birch/world_play.hpp"

#include <algorithm>

namespace birch {
namespace {
constexpr std::array<std::string_view, 2> names{"Warm light switch", "Cool light switch"};
constexpr std::array<Color, 2> lampColors{{{.96F,.60F,.29F,1.F}, {.37F,.76F,.99F,1.F}}};
constexpr Color off{.45F,.49F,.53F,1.F};
}

void WorldPlay::install_laboratory_lighting() {
    const auto *placement = definition_.laboratory_lighting();
    if (!placement)
        return;
    auto &links = lightingSwitches_.emplace();
    for (std::size_t i = 0; i < links.size(); ++i) {
        links[i] = {entities_.spawn({placement->switches[i]}),
                    entities_.spawn({placement->volume.lights[i].position})};
        register_world_lever_rule(gameplayRules_, links[i]);
    }
}

std::optional<LightingVolume> WorldPlay::lighting_volume() const {
    if (!lightingSwitches_)
        return {};
    auto volume = definition_.laboratory_lighting()->volume;
    for (std::size_t i = 0; i < lightingSwitches_->size(); ++i) {
        const auto *lamp = entities_.get((*lightingSwitches_)[i].lamp);
        if (!lamp || !world_device_on(*lamp))
            volume.lights[i].radius = 0.F;
        else
            volume.lights[i].position = lamp->position;
    }
    return volume;
}

bool WorldPlay::is_lighting_switch(EntityHandle handle) const {
    return lightingSwitches_ &&
        std::ranges::any_of(*lightingSwitches_, [=](const auto &link) { return link.lever == handle; });
}

std::string WorldPlay::lighting_switch_detail(EntityHandle handle) const {
    const auto *state = entities_.get(handle);
    if (!state)
        return {};
    return world_device_on(*state) ? "On  |  F / X to switch off" : "Off  |  F / X to switch on";
}

void WorldPlay::append_lighting_fixtures() {
    if (!lightingSwitches_)
        return;
    const auto append = [&](Vec3 center, Vec3 half, Color color, std::string_view name,
                            std::optional<EntityHandle> id) {
        const CellCoord cell{static_cast<std::int64_t>(std::floor(center.x / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(center.y / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(center.z / kWorldVoxelSize))};
        if (terrain_.resident(columnOf(cell)))
            figures_.push_back({{center - half, center + half}, color, name, 0, {}, id, {},
                                Animal::human, {}, 0.F, false, true});
    };
    for (std::size_t i = 0; i < lightingSwitches_->size(); ++i) {
        const auto &link = (*lightingSwitches_)[i];
        const auto *lever = entities_.get(link.lever);
        const auto *lamp = entities_.get(link.lamp);
        if (!lever || !lamp)
            continue;
        const bool on = world_device_on(*lamp);
        append(lever->position - Vec3{0.F,.52F,0.F}, {.13F,.46F,.13F}, off, {}, {});
        append(lever->position, {.23F,.14F,.21F}, on ? lampColors[i] : off, names[i], link.lever);
        append(lamp->position + Vec3{0.F,.17F,0.F}, {.26F,.11F,.26F},
               on ? lampColors[i] : off, {}, link.lamp);
    }
}

} // namespace birch
