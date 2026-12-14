#pragma once

#include "knockwater_state.hpp"

#include <array>
#include <stdexcept>
#include <string_view>

namespace dangerous_cavern::flecks {
using birch::Vec3;
enum class Site : std::uint8_t { wood, upfall, brook };
struct Rail {
    Site site;
    Vec3 feet;
    std::string_view name;
};
// The raised shelf by the inverted birches, the dry bank beside the Upfall
// and the wheelhouse apron. The two rust spots have the same spacing.
inline constexpr std::array rails{
    Rail{Site::wood, {116.F,70.F,296.15F}, "Warm iron"},
    Rail{Site::upfall, {471.5F,24.F,248.F}, "Two flecks of rust"},
    Rail{Site::brook, {432.5F,113.F/3.F,307.5F}, "Wheelhouse rail"}};

inline std::string_view journal(const Rewards &r) {
    if (r.unlocks & Rewards::turnedRail) return "The wheelhouse rail in Birch Brook felt my hand. When?";
    if (r.unlocks & Rewards::strangeMatter) return "Hold Strange Matter to the iron beside the Upfall.";
    if (r.unlocks & Rewards::touchedRail) return "Five lights in the Hart. Find the far end of the iron.";
    return {};
}

inline void touch(Provisions &bag, Site site) {
    auto &flags = bag.saved.unlocks;
    if (site == Site::wood) {
        if (flags & Rewards::touchedRail) {
            bag.tell(flags & Rewards::turnedRail ? "A leaf hangs in the shape of an antler." :
                "Five violet lights turn under the iron. Where do they go when you let go?");
            return;
        }
        flags |= Rewards::touchedRail;
        bag.tell("Between Two Flecks  /  Five lights in the iron. Five lights in the Hart.");
    } else if (site == Site::upfall) {
        if (flags & Rewards::turnedRail) {
            bag.tell("Still only an inch. You can hear the wheel in Birch Brook.");
            return;
        }
        if (!(flags & Rewards::touchedRail)) {
            bag.tell("In the iron you see a ledge under the upside-down birches.");
            return;
        }
        if (!(flags & Rewards::strangeMatter)) {
            bag.tell("The five hollows are empty. You saw those lights between the Hart's ribs.");
            return;
        }
        flags |= Rewards::turnedRail;
        bag.tell("Your hand moved an inch. Somewhere, the Brook wheel has barely turned.");
    } else {
        if (!(flags & Rewards::turnedRail)) {
            bag.tell("Two bright spots in the rust, a thumb's width apart. The iron hums.");
            return;
        }
        bag.tell("A voice from the wood.  \"I'm still holding on. How long have you been gone?\"");
    }
    // Personal, transient cue. The two durable discoveries survive the bell.
    bag.railCue = static_cast<std::uint8_t>(site) + 1;
    ++bag.railSerial;
}

inline birch::Aabb bounds(const Rail &rail) {
    const auto pos = rail.feet + Vec3{0,1,0};
    const Vec3 half{.87F,.28F,.18F};
    return {pos-half, pos+half};
}

inline void install(birch::WorldPlay &world, bool cave, knockwater::ExpeditionState &state,
                    const knockwater::Identify &identify) {
    for (auto rail : rails) {
        if (cave == (rail.site == Site::brook)) continue;
        if (!world.add_interaction_prop(
            {rail.name, bounds(rail), {.32F,.22F,.19F,1},
             [] { return "Touch the iron"; }},
            [rail, &world, &state, identify](birch::EntityHandle actor) {
                const auto id = identify(actor);
                if (!id || world.entity_dead(actor) || world.mounted_on(actor)) return;
                auto &bag = state.supplies.at(id);
                if (bag.work.lockout) bag.tell("The iron is shaking. Wait until the fighting stops.");
                else {
                    touch(bag, rail.site);
                    // Re-reading a rail opens its text without replaying the shot.
                    bag.railCue = static_cast<std::uint8_t>(rail.site) + 1;
                    bag.begin_talk(actor, Talk::rail, Reply::leave);
                    bag.messageUntil = 0;
                }
            })) throw std::logic_error("Could not install the iron rail");
    }
}
} // namespace dangerous_cavern::flecks
