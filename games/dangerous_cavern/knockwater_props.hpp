#pragma once

#include "knockwater_layout.hpp"
#include "knockwater_enemy_data.hpp"
#include "world.hpp"

#include <algorithm>

namespace dangerous_cavern::knockwater {
// Read only the committed expedition view, including on a late join. A
// permanent return passage is independent of progress in the current hunt.
struct JournalLine {
    std::string_view next, prior{};
};
inline constexpr JournalLine cave_journal(const ExpeditionView &v, bool hasTorch) {
    if (v.complete)
        return {"Visit the Upfall or take the way home.", "The entrance bell starts a fresh hunt."};
    if (v.openings & 8U)
        return {"Follow the tracks down to the Tarn.", "The Hart split the roots."};
    if (v.openings & 4U)
        return {"Dodge a charge by the split roots.", "The jaw opened into Hanging Wood."};
    if (v.openings & 2U)
        return {"Lift the jaw plate in Whalefall.", "The timber spans the gap."};
    if (v.openings & 1U)
        return {"Follow the foam behind the falls.", "Take the cage or walk down the shelves."};
    return hasTorch ? JournalLine{"Roll the log aside in the Flutes."}
                    : JournalLine{"Take a torch by the cave entrance."};
}
inline constexpr JournalLine fishery_journal(const ExpeditionView &v, bool supperTaken) {
    if (supperTaken)
        return {"You shared a meal with Ned.", "Fisher's Supper lasts one hour."};
    if (v.fishery >= 3)
        return {"Return to Ned for supper.", v.fishery == 3 ? "Both gills are free." : "Old Knock fell silent."};
    if (v.fishery == 2) {
        if (v.snags)
            return {v.snags == 1 ? "Sound the east bank stone." : "Sound the west bank stone.",
                    "One gill free. Dodge, then pull again."};
        return {"Sound a stone, dodge, then free a gill.", "Follow the shoal to Old Knock."};
    }
    return v.fishery == 1 ? JournalLine{"Divert the chute beside the hammer.", "The feed hammer is running."}
                          : JournalLine{"Ask Ned about the answering knocks.", "The Fishery is optional."};
}
inline constexpr JournalLine hart_journal(const ExpeditionView &v, bool hasIce) {
    if (v.complete)
        return {hasIce ? "Leave by the lamp beside the Upfall." : "Check the Hart chest at the Upfall.",
                "The Hollow Hart has fallen."};
    if (v.phase == 3)
        return {"Only the real Hart disturbs the water.", "Watch for hoof spray in the ford."};
    if (v.phase == 2)
        return {"Keep moving when the Hart fires.", "A Night Shade joined the hunt."};
    if (v.phase == 1)
        return {"Sidestep the Hart's charge.", "The hunt is underway."};
    return {"Gather at the Tarn before starting.", "Wet prints lead to a resting Hart."};
}
inline bool gill_exposed(const ExpeditionView &v, unsigned bank) {
    if (v.fishery != 2 || bank >= knockBanks.size() || (v.snags & (1U << bank)))
        return false;
    return std::ranges::any_of(v.enemies, [bank](const Enemy &e) {
        const auto stone = knockBanks[bank];
        return e.species == Species::knock && e.action == recover &&
               lengthSquared(e.locked - stone) < .001F && lengthSquared(e.feet - stone) <= 3.25F * 3.25F;
    });
}

// Every station uses the same position for F, the model and the host's focus ray.
enum class Use {
    leave,
    replay,
    descend,
    ascend,
    log,
    supply,
    hammer,
    feed,
    west,
    east,
    supper,
    torch,
    load,
    board,
    recall,
    releaseTrunk,
    stair,
    plate,
    pass,
    track,
    echo,
    returnHunt,
    ice,
    berry
};
struct Station {
    Use use;
    Vec3 feet;
    std::string_view name;
};
inline constexpr birch::Aabb station_bounds(Station s) {
    const bool plant = s.use == Use::berry;
    const bool trail = s.use == Use::track || s.use == Use::echo;
    const auto center = s.feet + Vec3{0, trail ? .48F : plant ? .36F : .95F, 0};
    const Vec3 half = trail ? Vec3{.52F, .48F, .66F} : Vec3{.38F, plant ? .36F : .48F, .38F};
    return {center - half, center + half};
}
inline constexpr std::array stations{
    Station{Use::leave, exit, "Birch Brook"},
    Station{Use::replay, spawn + Vec3{2, 0, -2}, "Hunt bell"},
    Station{Use::descend, entranceShortcut, "Deep passage"},
    Station{Use::ascend, portalShortcut, "Back to the entrance"},
    Station{Use::log, timber, "Lodged timber"},
    Station{Use::supply, {416, 140, 102}, "Fishery shelf"},
    Station{Use::hammer, {418, 140, 101}, "Feed hammer"},
    Station{Use::feed, {421, 140, 101}, "Fish chute"},
    Station{Use::west, knockBanks[0], "West sounding stone"},
    Station{Use::east, knockBanks[1], "East sounding stone"},
    Station{Use::supper, {418, 140, 98}, "Ned the fisherman"},
    Station{Use::torch, spawn + Vec3{3, 0, 2}, "Torch rack"},
    Station{Use::load, chute, "Ore chute"},
    Station{Use::board, skipTop, "Upper cage"},
    Station{Use::recall, skipBottom, "Lower cage"},
    Station{Use::releaseTrunk, logJam, "Jammed timber"},
    Station{Use::stair, route[28] + Vec3{-1, 0, -1}, "Return stair"},
    Station{Use::plate, plate, "Loose jaw plate"},
    Station{Use::pass, overlook, "Deer path"},
    Station{Use::track, huntStart + Vec3{0, 0, 2.5F}, "Wet hoofprints"},
    Station{Use::echo, huntStart, "Violet tracks"},
    Station{Use::returnHunt, huntLanding + Vec3{0, 0, -2}, "Withdraw to the overlook"},
    Station{Use::ice, Vec3{476,24,249}, "Hart chest"},
};
inline constexpr std::array berrySites{route[1],  route[6],  route[12], route[24],
                                       route[32], route[37], route[43], route[47]};
inline constexpr Vec3 plant_at(unsigned index) {
    return berrySites[index] + Vec3{0, 0, 1.45F};
}
inline constexpr auto cageTop = skipTop + Vec3{0, .68F, 0};
inline constexpr auto cageBottom = skipBottom + Vec3{0, .68F, 0};
inline Vec3 threshold() {
    return cave_waypoints().back() + Vec3{0, 1.23F, 0};
}
inline Vec3 hearth_wand() {
    return starter_item_positions()[0];
}
inline bool is_station(std::string_view name) {
    return name == "Enter Knockwater Cave" || name == "Reclaim Ice Wand" ||
           name == "Knockberries" ||
           std::ranges::any_of(stations, [name](const Station &s) { return s.name == name; });
}
} // namespace dangerous_cavern::knockwater
