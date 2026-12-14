#pragma once

#include "dungeon_items.hpp"

namespace dangerous_cavern {
// A collision supplies the destination. Never search through the wall for a
// usable spot, or accept a position from the client. The motor is the final
// authority on clearance, including its round shoulders under a ledge.
inline bool blink_to_contact(birch::WorldPlay &play, birch::EntityHandle caster,
                             const birch::PointHit &hit, birch::Vec3 incoming) {
    using namespace birch;
    if ((hit.status != HitStatus::target && hit.status != HitStatus::blocked) ||
        !finite(hit.point) || !finite(incoming) || !play.world_item_request(caster, magicWand.id))
        return false;
    Vec3 origin{};
    if (hit.voxel) {
        const auto n = hit.voxel->normal;
        if (n.y < -.1F || lengthSquared(n) < .9F) return false;
        origin = hit.point + n * (n.y > .70F ? .06F : .44F);
    } else if (hit.entity && lengthSquared(incoming) > .01F) {
        origin = hit.point - normalized(incoming) * .48F;
    } else return false;
    const auto floor = play.terrain().solid_ray(origin, {0,-1,0}, 2.2F);
    if (floor.status != QueryStatus::complete || floor.outsideWorld || !floor.hit ||
        floor.hit->normal.y < .7F)
        return false;
    return play.relocate_actor(caster, floor.hit->point + Vec3{0,.01F,0});
}
} // namespace dangerous_cavern
