#pragma once

#include "birch/ui_components.hpp"
#include "birch/world_play.hpp"

namespace dangerous_cavern {

inline std::span<const birch::ui::TimedStatusView> enemy_statuses(
    const birch::WorldPlay &play,birch::EntityHandle entity,
    std::span<birch::ui::TimedStatusView> output) {
    std::size_t n=0;
    for (const auto &status : play.entities().effects(entity,play.time())) {
        if (!status.active)
            continue;
        const auto color=status.name=="Frozen" ? birch::Color{.47F,.76F,1.F,1.F}
                        :status.name=="Burning" ? birch::Color{1.F,.58F,.29F,1.F}
                                               : birch::Color{.70F,.62F,.85F,1.F};
        if (n==output.size())
            break;
        output[n++]={status.name,status.remaining,status.duration,color};
    }
    return output.first(n);
}

} // namespace dangerous_cavern